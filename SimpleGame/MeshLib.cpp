#include "stdafx.h"
#include "MeshLib.h"
#include "Renderer.h"
#include "Gltf.h"
#include "Json.h"

#include <cmath>

#include <cstdio>

namespace
{
	// 셰이더와 같은 방식으로 후보를 훑는다. 실행 위치가 디버거냐 탐색기냐에 따라
	// 작업 디렉터리가 달라서, 한 경로만 믿으면 디버거에서만 돈다.
	const char* ROOTS[] =
	{
		"./Resource/export/",
		"../Resource/export/",
		"../../Resource/export/",
	};

	const int ROOT_COUNT = (int)(sizeof(ROOTS) / sizeof(ROOTS[0]));

	// 게임의 오브젝트 종류와 팩의 메시 이름을 잇는다.
	//
	// 배율은 전부 1 이다. 메시가 이미 미터 단위이고 1 타일 = 1 미터라, 손대면
	// 비율이 깨진다 — 참나무 4.93m 는 화면 158px 이고 플레이어(1.7m)의 2.9배다.
	// 처음에 숲을 빽빽해 보이게 하려고 1.9 배를 줬다가 화면을 뒤덮었다.
	//
	// 건물(HOUSE/INN/CHAPEL)은 모듈 조립이라 여기 없다 — 벽·모서리·지붕을
	// 쌓아 올려야 해서 단순 대응이 안 된다. 그때까지는 2D 모델로 그린다.
	// 모닥불도 없다. 불꽃은 매 프레임 달라져서 메시가 아니라 셰이더의 몫이다.
	struct ObjectMesh
	{
		int         type;
		const char* mesh;
		float       scale;
	};

	const ObjectMesh OBJECT_MESH[] =
	{
		{ OBJ_TREE,    "nat_tree_oak",        1.0f },
		{ OBJ_PINE,    "nat_tree_pine",       1.0f },
		{ OBJ_BUSH,    "nat_bush_round",      1.0f },
		{ OBJ_STUMP,   "nat_tree_stump",      1.0f },
		{ OBJ_ROCK,    "nat_rock_boulder",    1.0f },
		{ OBJ_REED,    "nat_grass_reed",      1.0f },
		{ OBJ_FENCE,   "prop_fence_straight", 1.0f },
		{ OBJ_WELL,    "prop_house_well",     1.0f },
		{ OBJ_BOARD,   "prop_tool_sign_board", 1.0f },
		{ OBJ_LANTERN, "prop_tool_lantern",   1.0f },
		{ OBJ_CRATE,   "prop_furn_crate",     1.0f },
		{ OBJ_SIGIL,   "nat_rock_ruin_block", 1.0f },
		{ OBJ_PILLAR,  "prop_house_pillar",   1.0f },
		{ OBJ_RUBBLE,  "nat_rock_cluster",    1.0f },
	};

	const int OBJECT_MESH_COUNT = (int)(sizeof(OBJECT_MESH) / sizeof(OBJECT_MESH[0]));
}

void MeshLibrary::LoadAll(Renderer& r)
{
	for (int i = 0; i <= OBJ_RUBBLE; ++i)
		m_ByObject[i] = -1;

	LoadFile(r, "nature/flora.gltf");
	LoadFile(r, "props/structure.gltf");
	LoadFile(r, "props/furniture.gltf");
	LoadFile(r, "props/tools.gltf");

	// 캐릭터는 스킨이 걸려 있어 올리는 경로가 다르다.
	LoadHumanoid(r);
	LoadCreatures(r);
	BuildSword(r);
	BuildBow(r);

	m_Ready = !m_Names.empty();

	if (!m_Ready)
	{
		printf("[MESH] Resource/export 를 찾지 못했습니다 — 2D 모델로 그립니다\n");
		return;
	}

	int matched = 0;

	for (int i = 0; i < OBJECT_MESH_COUNT; ++i)
	{
		int id = Id(OBJECT_MESH[i].mesh);

		m_ByObject[OBJECT_MESH[i].type] = id;

		if (id >= 0)
			++matched;
	}

	// ── 건물 조립 ──
	// 칸 수는 기존 충돌 상자가 아니라 건물이 건물처럼 보이는 크기로 정했다.
	// 상자 쪽을 World.cpp 에서 맞춰 준다.
	BuildHouse(m_Pieces[OBJ_HOUSE],  2, 1, true);    // 4 x 2 m — cottage_small 과 같다
	BuildHouse(m_Pieces[OBJ_INN],    3, 2, true);    // 6 x 4 m
	BuildHouse(m_Pieces[OBJ_CHAPEL], 3, 1, true);    // 6 x 2 m — 긴 신랑

	BuildSingle(m_Pieces[OBJ_WALL], "prop_house_wall_straight");

	int built = 0;

	for (int i = 0; i <= OBJ_RUBBLE; ++i)
		if (!m_Pieces[i].empty())
			++built;

	printf("[MESH] 메시 %d 개 로드, 오브젝트 %d/%d 종 연결, 조립물 %d 종\n",
	       (int)m_Names.size(), matched, OBJECT_MESH_COUNT, built);
}

void MeshLibrary::LoadFile(Renderer& r, const char* rel)
{
	GltfModel model;

	for (int i = 0; i < ROOT_COUNT; ++i)
	{
		std::string path = std::string(ROOTS[i]) + rel;

		if (model.Load(path.c_str()))
			break;
	}

	if (!model.Loaded())
		return;

	for (size_t i = 0; i < model.Meshes().size(); ++i)
	{
		int id = r.UploadMesh(model.Meshes()[i], model.Materials());

		if (id < 0)
			continue;

		m_Names.push_back(model.Meshes()[i].name);
		m_Ids.push_back(id);
	}
}

// 휴머노이드 메시와 프리셋을 읽어 올린다.
//
// 메시 31 개를 한 번만 GPU 에 올리고, 열다섯 사람은 그중 자기 파츠만 골라 그린다.
// 사람마다 메시를 복제하면 31 x 15 = 465 벌이 된다 — 같은 뼈대를 공유하는 설계를
// 그대로 살린다.
void MeshLibrary::LoadHumanoid(Renderer& r)
{
	for (int i = 0; i < ROOT_COUNT; ++i)
	{
		std::string path = std::string(ROOTS[i]) + "characters/humanoid.gltf";

		if (m_Humanoid.Load(path.c_str()))
			break;
	}

	if (!m_Humanoid.Loaded())
		return;

	// ── 파츠 업로드 ──
	for (size_t i = 0; i < m_Humanoid.Meshes().size(); ++i)
	{
		int id = r.UploadSkinnedMesh(m_Humanoid.Meshes()[i], m_Humanoid.Materials());

		if (id < 0)
			continue;

		m_PartNames.push_back(m_Humanoid.Meshes()[i].name);
		m_PartIds.push_back(id);
	}

	if (m_PartIds.empty())
		return;

	m_HandSocket = m_Humanoid.FindNode("sk_hand_R");

	// ── 프리셋 ──
	JsonValue cat;
	bool      ok = false;

	for (int i = 0; i < ROOT_COUNT && !ok; ++i)
	{
		// 카탈로그는 export 가 아니라 data 밑에 있다.
		std::string path = std::string(ROOTS[i]);
		size_t      cut  = path.rfind("export/");

		if (cut != std::string::npos)
			path = path.substr(0, cut) + "data/character_parts.json";

		ok = JsonParseFile(path.c_str(), cat);
	}

	if (!ok)
	{
		printf("[MESH] character_parts.json 을 찾지 못했습니다 — 캐릭터 색이 기본값입니다\n");
		return;
	}

	// 색 팔레트. sRGB 로 적혀 있어서 선형으로 내려야 한다 —
	// 프래그먼트 셰이더가 pow(1/2.2) 로 되올리기 때문이다.
	const JsonValue* slots = cat.Find("color_slots");

	const char* SLOT_KEY[3] = { "skin", "hair", "cloth_main" };

	const JsonValue* presets = cat.Arr("presets");

	if (presets == 0)
		return;

	for (size_t i = 0; i < presets->arr.size(); ++i)
	{
		const JsonValue& pr = presets->arr[i];

		CharacterLook look;
		look.id = pr.Str("id");

		const JsonValue* parts = pr.Arr("parts");

		if (parts != 0)
		{
			for (size_t k = 0; k < parts->arr.size(); ++k)
			{
				const std::string& nm = parts->arr[k].s;

				for (size_t m = 0; m < m_PartNames.size(); ++m)
				{
					if (m_PartNames[m] == nm)
					{
						look.parts.push_back(m_PartIds[m]);
						break;
					}
				}
			}
		}

		if (look.parts.empty())
			continue;

		// 기본값 — 팔레트를 못 읽으면 머티리얼 색이 그대로 쓰이도록 1 로 둔다.
		for (int k = 0; k < 9; ++k)
			look.slotColors[k] = 1.0f;

		const JsonValue* color = pr.Find("color");

		for (int sl = 0; sl < 3; ++sl)
		{
			if (slots == 0 || color == 0)
				continue;

			const JsonValue* pal = slots->Arr(SLOT_KEY[sl]);

			if (pal == 0)
				continue;

			int pick = color->Int(SLOT_KEY[sl], 0);

			if (pick < 0 || pick >= (int)pal->arr.size())
				pick = 0;

			const JsonValue& rgb = pal->arr[pick];

			for (int c = 0; c < 3 && c < (int)rgb.arr.size(); ++c)
				look.slotColors[sl * 3 + c] = powf((float)rgb.arr[c].n, 2.2f);
		}

		m_Looks.push_back(look);
	}

	printf("[MESH] 캐릭터 파츠 %d 개, 프리셋 %d 명, 클립 %d 개, 손 소켓 %d\n",
	       (int)m_PartIds.size(), (int)m_Looks.size(),
	       (int)m_Humanoid.Animations().size(), m_HandSocket);
}

const CharacterLook& MeshLibrary::Look(int i) const
{
	static CharacterLook empty;

	if (i < 0 || i >= (int)m_Looks.size())
		return empty;

	return m_Looks[i];
}

float MeshLibrary::ClipDuration(int clip) const
{
	if (clip < 0 || clip >= (int)m_Humanoid.Animations().size())
		return 0.0f;

	return m_Humanoid.Animations()[clip].duration;
}

// 4족 세 과와 종 목록을 읽어 올린다.
//
// 사람과 다른 점 둘. (1) 파일이 과별로 갈려 있어 모델을 셋 든다. (2) 색이
// 팔레트 번호가 아니라 RGB 로 바로 적혀 있어 색인을 거치지 않는다.
// UTF-8 을 wide 로. 한글은 3바이트 한 묶음이고 전부 BMP 안이다.
std::wstring Utf8ToWide(const std::string& s)
{
	std::wstring out;
	out.reserve(s.size());

	for (size_t i = 0; i < s.size(); )
	{
		unsigned char c = (unsigned char)s[i];
		unsigned int  cp = 0;
		int           extra = 0;

		if      (c < 0x80) { cp = c;        extra = 0; }
		else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
		else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
		else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
		else { ++i; continue; }   // 이어지는 바이트가 홀로 왔다 — 버린다

		if (i + extra >= s.size())
			break;

		for (int k = 1; k <= extra; ++k)
			cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);

		i += extra + 1;

		// BMP 밖은 버린다. 이 카탈로그에는 한글과 라틴뿐이다.
		if (cp <= 0xFFFF)
			out += (wchar_t)cp;
	}

	return out;
}

void MeshLibrary::LoadCreatures(Renderer& r)
{
	const char* FAMILY[CRE_FAMILY_COUNT] = { "canine", "cervid", "feline" };

	int loaded = 0;

	for (int f = 0; f < CRE_FAMILY_COUNT; ++f)
	{
		for (int i = 0; i < ROOT_COUNT; ++i)
		{
			std::string path = std::string(ROOTS[i]) + "creatures/" + FAMILY[f] + ".gltf";

			if (m_CreModel[f].Load(path.c_str()))
				break;
		}

		if (!m_CreModel[f].Loaded())
			continue;

		for (size_t m = 0; m < m_CreModel[f].Meshes().size(); ++m)
		{
			int id = r.UploadSkinnedMesh(m_CreModel[f].Meshes()[m], m_CreModel[f].Materials());

			if (id < 0)
				continue;

			m_CrePartNames[f].push_back(m_CreModel[f].Meshes()[m].name);
			m_CrePartIds[f].push_back(id);
		}

		if (!m_CrePartIds[f].empty())
			++loaded;
	}

	if (loaded == 0)
		return;

	// ── 종 목록 ──
	JsonValue cat;
	bool      ok = false;

	for (int i = 0; i < ROOT_COUNT && !ok; ++i)
	{
		// 카탈로그는 export 가 아니라 data 밑에 있다.
		std::string path = std::string(ROOTS[i]);
		size_t      cut  = path.rfind("export/");

		if (cut != std::string::npos)
			path = path.substr(0, cut) + "data/creature_catalog.json";

		ok = JsonParseFile(path.c_str(), cat);
	}

	if (!ok)
	{
		printf("[MESH] creature_catalog.json 을 찾지 못했습니다 — 짐승은 2D 로 그립니다\n");
		return;
	}

	const JsonValue* species = cat.Arr("species");

	if (species == 0)
		return;

	const char* SLOT_KEY[3] = { "fur_main", "fur_belly", "eye" };

	for (size_t s = 0; s < species->arr.size(); ++s)
	{
		const JsonValue& sp = species->arr[s];

		CreatureLook look;
		look.id    = sp.Str("id");
		look.label   = Utf8ToWide(sp.Str("label"));
		look.counter = Utf8ToWide(sp.Str("counter"));

		// 기질은 키로 적혀 있다(dangerous 등). 카탈로그 위쪽의 설명으로 바꾼다.
		{
			const JsonValue* temps = cat.Find("temperaments");
			std::string      key   = sp.Str("temperament");

			if (temps != 0 && !key.empty())
				look.temperament = Utf8ToWide(temps->Str(key.c_str()));
		}
		look.scale   = (float)sp.Num("scale", 1.0);

		std::string fam = sp.Str("family");

		for (int f = 0; f < CRE_FAMILY_COUNT; ++f)
			if (fam == FAMILY[f])
				look.family = f;

		if (look.family < 0 || m_CrePartIds[look.family].empty())
			continue;

		const JsonValue* meshes = sp.Arr("meshes");

		if (meshes != 0)
		{
			for (size_t k = 0; k < meshes->arr.size(); ++k)
			{
				const std::string& nm = meshes->arr[k].s;

				for (size_t m = 0; m < m_CrePartNames[look.family].size(); ++m)
				{
					if (m_CrePartNames[look.family][m] == nm)
					{
						look.parts.push_back(m_CrePartIds[look.family][m]);
						break;
					}
				}
			}
		}

		if (look.parts.empty())
			continue;

		// 색을 못 읽으면 머티리얼 색이 그대로 쓰이도록 1 로 둔다.
		for (int k = 0; k < 9; ++k)
			look.slotColors[k] = 1.0f;

		const JsonValue* color = sp.Find("color");

		for (int sl = 0; sl < 3 && color != 0; ++sl)
		{
			const JsonValue* rgb = color->Arr(SLOT_KEY[sl]);

			if (rgb == 0)
				continue;

			// sRGB 로 적혀 있다. 프래그먼트가 pow(1/2.2) 로 되올리므로 내려 둔다.
			for (int c = 0; c < 3 && c < (int)rgb->arr.size(); ++c)
				look.slotColors[sl * 3 + c] = powf((float)rgb->arr[c].n, 2.2f);
		}

		m_CreLooks.push_back(look);
	}

	printf("[MESH] 짐승 과 %d 개, 종 %d 개\n", loaded, (int)m_CreLooks.size());
}

namespace
{
	// 상자 하나를 프리미티브에 더한다. 면마다 정점을 따로 둬서 법선이 꺾인다.
	void PushBox(GltfPrimitive& p, float cx, float cy, float cz,
	             float hx, float hy, float hz)
	{
		const float N[6][3] =
		{
			{ +1,0,0 }, { -1,0,0 }, { 0,+1,0 }, { 0,-1,0 }, { 0,0,+1 }, { 0,0,-1 },
		};

		// 면마다 네 꼭짓점의 부호. 법선 방향으로 밀어 낸 사각형이다.
		const float C[6][4][3] =
		{
			{ {+1,-1,-1}, {+1,+1,-1}, {+1,+1,+1}, {+1,-1,+1} },
			{ {-1,-1,+1}, {-1,+1,+1}, {-1,+1,-1}, {-1,-1,-1} },
			{ {-1,+1,-1}, {-1,+1,+1}, {+1,+1,+1}, {+1,+1,-1} },
			{ {-1,-1,+1}, {-1,-1,-1}, {+1,-1,-1}, {+1,-1,+1} },
			{ {-1,-1,+1}, {+1,-1,+1}, {+1,+1,+1}, {-1,+1,+1} },
			{ {+1,-1,-1}, {-1,-1,-1}, {-1,+1,-1}, {+1,+1,-1} },
		};

		for (int f = 0; f < 6; ++f)
		{
			unsigned int base = (unsigned int)p.VertexCount();

			for (int v = 0; v < 4; ++v)
			{
				p.position.push_back(cx + C[f][v][0] * hx);
				p.position.push_back(cy + C[f][v][1] * hy);
				p.position.push_back(cz + C[f][v][2] * hz);

				p.normal.push_back(N[f][0]);
				p.normal.push_back(N[f][1]);
				p.normal.push_back(N[f][2]);
			}

			p.indices.push_back(base + 0); p.indices.push_back(base + 1); p.indices.push_back(base + 2);
			p.indices.push_back(base + 0); p.indices.push_back(base + 2); p.indices.push_back(base + 3);
		}
	}

	// 칼끝 — 날 끝 사각형에서 한 점으로 모은다. 네 면이라 삼각형 네 장이다.
	void PushTip(GltfPrimitive& p, float x0, float x1, float hy, float hz)
	{
		const float Q[4][2][2] =
		{
			{ {-1,-1}, {-1,+1} },   // -y 쪽
			{ {-1,+1}, {+1,+1} },   // +z 쪽
			{ {+1,+1}, {+1,-1} },   // +y 쪽
			{ {+1,-1}, {-1,-1} },   // -z 쪽
		};

		for (int f = 0; f < 4; ++f)
		{
			float ay = Q[f][0][0] * hy, az = Q[f][0][1] * hz;
			float by = Q[f][1][0] * hy, bz = Q[f][1][1] * hz;

			// 세 점으로 법선을 구한다. 끝점은 x1 축 위다.
			float e1[3] = { 0.0f,    by - ay, bz - az };
			float e2[3] = { x1 - x0, -ay,     -az     };

			float nx = e1[1] * e2[2] - e1[2] * e2[1];
			float ny = e1[2] * e2[0] - e1[0] * e2[2];
			float nz = e1[0] * e2[1] - e1[1] * e2[0];

			float len = sqrtf(nx * nx + ny * ny + nz * nz);

			if (len > 1e-6f) { nx /= len; ny /= len; nz /= len; }

			unsigned int base = (unsigned int)p.VertexCount();

			const float V[3][3] =
			{
				{ x0, ay, az },
				{ x0, by, bz },
				{ x1, 0.0f, 0.0f },
			};

			for (int v = 0; v < 3; ++v)
			{
				for (int k = 0; k < 3; ++k)
					p.position.push_back(V[v][k]);

				p.normal.push_back(nx);
				p.normal.push_back(ny);
				p.normal.push_back(nz);
			}

			p.indices.push_back(base + 0);
			p.indices.push_back(base + 1);
			p.indices.push_back(base + 2);
		}
	}
}

// 검 한 자루를 코드로 만들어 올린다.
//
// 팩에는 무기 메시가 없다 — 소켓만 "주무기 자리" 로 비워 두었다. 2D 검을
// 그 자리에 얹어 봤지만, 사각형은 **투영 길이가 변하지 않는다.** 팔이 3D 로
// 돌면 날은 화면에서 27 ~ 40 px/m 사이를 오가며 짧아져야 하는데(49 % 변화)
// 고정 길이로 그려 칼이 늘었다 줄었다 하는 것처럼 보였다.
//
// 그래서 상자 몇 개로 진짜 메시를 만든다. 셰이더는 그대로 쓴다 — 모든
// 정점을 본 0 에 묶어 올리면, 그릴 때 소켓의 전역 행렬 하나만 팔레트로
// 넘겨 검 전체를 그 자리에 놓을 수 있다.
//
// 좌표는 **소켓 국소**다. 날은 +X 를 본다 — 리그가 바인드 포즈에서 소켓의
// +X 를 게임 +x 에 정렬해 두었고, 그 화면 각도(116.6 도)가 2D 검의 준비
// 자세(118 도)와 사실상 같다.
void MeshLibrary::BuildSword(Renderer& r)
{
	GltfMesh mesh;
	mesh.name = "gen_sword";

	// sRGB 로 적고 선형으로 내린다 — 프래그먼트가 pow(1/2.2) 로 되올린다.
	const float SRGB[3][3] =
	{
		{ 0.72f, 0.76f, 0.82f },   // 0 날 — 강철
		{ 0.52f, 0.42f, 0.20f },   // 1 코등이 · 자루끝 — 황동
		{ 0.21f, 0.14f, 0.10f },   // 2 자루 — 가죽
	};

	const char* NAMES[3] = { "fix.steel", "fix.brass", "fix.leather" };

	std::vector<GltfMaterial> mats;

	for (int i = 0; i < 3; ++i)
	{
		GltfMaterial m;
		m.name = NAMES[i];

		for (int k = 0; k < 3; ++k)
			m.baseColor[k] = powf(SRGB[i][k], 2.2f);

		mats.push_back(m);
	}

	// 날 0.02 ~ 0.72 m, 칼끝 0.80 m 까지. 자루까지 0.92 m — 한손검이다.
	// 사람이 1.7 m 라 화면에서는 날이 28 px, 키가 54 px 다.
	GltfPrimitive blade;
	blade.material = 0;
	PushBox(blade, 0.37f, 0.0f, 0.0f, 0.35f, 0.006f, 0.022f);
	PushTip(blade, 0.72f, 0.80f, 0.006f, 0.022f);

	GltfPrimitive fittings;
	fittings.material = 1;
	PushBox(fittings, 0.010f,  0.0f, 0.0f, 0.016f, 0.012f, 0.072f);   // 코등이
	PushBox(fittings, -0.118f, 0.0f, 0.0f, 0.022f, 0.020f, 0.020f);   // 자루끝

	GltfPrimitive grip;
	grip.material = 2;
	PushBox(grip, -0.050f, 0.0f, 0.0f, 0.052f, 0.015f, 0.013f);

	GltfPrimitive* parts[3] = { &blade, &fittings, &grip };

	// 정점을 전부 본 0 에 묶는다. 스킨 경로로 올리기 위한 것이다.
	for (int i = 0; i < 3; ++i)
	{
		int verts = parts[i]->VertexCount();

		for (int v = 0; v < verts; ++v)
		{
			parts[i]->joints.push_back(0);
			parts[i]->joints.push_back(0);
			parts[i]->joints.push_back(0);
			parts[i]->joints.push_back(0);

			parts[i]->weights.push_back(1.0f);
			parts[i]->weights.push_back(0.0f);
			parts[i]->weights.push_back(0.0f);
			parts[i]->weights.push_back(0.0f);
		}

		mesh.prims.push_back(*parts[i]);
	}

	m_SwordMesh = r.UploadSkinnedMesh(mesh, mats);

	printf("[MESH] 검 메시 %d (정점 %d)\n", m_SwordMesh,
	       blade.VertexCount() + fittings.VertexCount() + grip.VertexCount());
}

// 활 한 자루를 코드로 만들어 올린다.
//
// 검과 같은 자리(sk_hand_R)에 붙고, 같은 방식으로 본 하나짜리 팔레트를 받는다.
// 좌표는 소켓 국소다 — **화살이 나가는 쪽이 +X**이고, 활대는 그와 직각인
// ±Z 로 뻗는다. 검의 날이 +X 였던 것과 같은 규약이다.
//
// 활대의 휘어짐은 축에 정렬된 상자 둘로 계단처럼 흉내 낸다. 화면에서 21 px
// 짜리라(사람이 54 px) 그 이상 깎아도 보이지 않는다.
void MeshLibrary::BuildBow(Renderer& r)
{
	GltfMesh mesh;
	mesh.name = "gen_bow";

	const float SRGB[2][3] =
	{
		{ 0.34f, 0.23f, 0.14f },   // 0 활대 — 물푸레나무
		{ 0.78f, 0.74f, 0.64f },   // 1 시위 — 밀랍 먹인 실
	};

	const char* NAMES[2] = { "fix.bow_wood", "fix.bow_string" };

	std::vector<GltfMaterial> mats;

	for (int i = 0; i < 2; ++i)
	{
		GltfMaterial m;
		m.name = NAMES[i];

		for (int k = 0; k < 3; ++k)
			m.baseColor[k] = powf(SRGB[i][k], 2.2f);

		mats.push_back(m);
	}

	GltfPrimitive wood;
	wood.material = 0;

	// 손잡이
	PushBox(wood, 0.0f, 0.0f, 0.0f, 0.022f, 0.018f, 0.075f);

	// 활대 — 위아래 대칭. 바깥으로 갈수록 -X 로 젖힌다.
	for (int s = -1; s <= 1; s += 2)
	{
		float z = (float)s;

		PushBox(wood, -0.015f, 0.0f, z * 0.140f, 0.014f, 0.012f, 0.065f);
		PushBox(wood, -0.050f, 0.0f, z * 0.240f, 0.012f, 0.010f, 0.050f);
	}

	GltfPrimitive string;
	string.material = 1;

	PushBox(string, -0.075f, 0.0f, 0.0f, 0.004f, 0.004f, 0.290f);

	GltfPrimitive* parts[2] = { &wood, &string };

	// 정점을 전부 본 0 에 묶는다 — 스킨 경로로 올리기 위한 것이다.
	for (int i = 0; i < 2; ++i)
	{
		int verts = parts[i]->VertexCount();

		for (int v = 0; v < verts; ++v)
		{
			for (int k = 0; k < 4; ++k)
				parts[i]->joints.push_back(0);

			parts[i]->weights.push_back(1.0f);
			parts[i]->weights.push_back(0.0f);
			parts[i]->weights.push_back(0.0f);
			parts[i]->weights.push_back(0.0f);
		}

		mesh.prims.push_back(*parts[i]);
	}

	m_BowMesh = r.UploadSkinnedMesh(mesh, mats);

	printf("[MESH] 활 메시 %d\n", m_BowMesh);
}

const GltfModel& MeshLibrary::CreatureModel(int family) const
{
	static GltfModel empty;

	if (family < 0 || family >= CRE_FAMILY_COUNT)
		return empty;

	return m_CreModel[family];
}

const CreatureLook& MeshLibrary::Creature(int i) const
{
	static CreatureLook empty;

	if (i < 0 || i >= (int)m_CreLooks.size())
		return empty;

	return m_CreLooks[i];
}

int MeshLibrary::FindCreature(const char* id) const
{
	if (id == 0)
		return -1;

	for (size_t i = 0; i < m_CreLooks.size(); ++i)
		if (m_CreLooks[i].id == id)
			return (int)i;

	return -1;
}

int MeshLibrary::CreatureClip(int family, const char* name) const
{
	if (family < 0 || family >= CRE_FAMILY_COUNT)
		return -1;

	return m_CreModel[family].FindAnimation(name);
}

float MeshLibrary::CreatureClipDuration(int family, int clip) const
{
	if (family < 0 || family >= CRE_FAMILY_COUNT)
		return 0.0f;

	if (clip < 0 || clip >= (int)m_CreModel[family].Animations().size())
		return 0.0f;

	return m_CreModel[family].Animations()[clip].duration;
}

int MeshLibrary::FindLook(const char* id) const
{
	if (id == 0)
		return -1;

	for (size_t i = 0; i < m_Looks.size(); ++i)
		if (m_Looks[i].id == id)
			return (int)i;

	return -1;
}

int MeshLibrary::Id(const char* name) const
{
	if (name == 0)
		return -1;

	for (size_t i = 0; i < m_Names.size(); ++i)
		if (m_Names[i] == name)
			return m_Ids[i];

	return -1;
}

// 2m 모듈을 쌓아 건물 한 채를 만든다.
//
// 팩의 blueprint `cottage_small` (2×1 칸) 이 본보기다. 거기서 읽은 규칙:
//
//   바닥   (2i, 2j, 0)
//   긴 벽  y = -1 과 y = 2(D-1)+1 에, 칸마다 하나씩. 먼 쪽은 yaw 180
//   모서리 네 귀퉁이 기둥
//   지붕   벽 위(z = 2.4)에 경사 둘이 마주보고, 마루(z = 3.239)가 가운데
//   박공   양 끝 (x = -1, x = 2(W-1)+1)
//
// blueprint 에 없는 것을 하나 더한다 — **짧은 쪽 벽**. 원본은 양 끝이 기둥과
// 박공뿐이라 뻥 뚫려 있다(헛간이라면 맞겠지만 집으로는 어색하다).
// 벽 모듈이 2.1m 라 끝의 2m 틈에 90도로 돌려 꽂으면 정확히 맞는다.
void MeshLibrary::BuildHouse(std::vector<MeshPiece>& out, int modulesX, int modulesY, bool door)
{
	const float MODULE   = 2.0f;
	const float WALL_TOP = 2.4f;     // grid.wall_height_m
	const float RIDGE    = 3.239f;   // blueprint 가 쓴 값 — 경사 끝이 만나는 높이

	const float HALF = 1.5707963f;

	int   floorM  = Id("prop_house_floor");
	int   wallM   = Id("prop_house_wall_straight");
	int   windowM = Id("prop_house_wall_window");
	int   doorM   = Id("prop_house_wall_door");
	int   cornerM = Id("prop_house_corner");
	int   slopeM  = Id("prop_house_roof_slope");
	int   ridgeM  = Id("prop_house_roof_ridge");
	int   gableM  = Id("prop_house_roof_gable");

	// 하나라도 없으면 조립을 포기한다. 반쯤 지어진 집보다 2D 가 낫다.
	if (floorM < 0 || wallM < 0 || cornerM < 0 || slopeM < 0 || ridgeM < 0 || gableM < 0)
		return;

	if (windowM < 0) windowM = wallM;
	if (doorM   < 0) doorM   = wallM;

	// 조각 좌표를 건물 중심 기준으로 옮긴다.
	//
	// blueprint 는 첫 칸을 원점으로 쓰지만, 게임의 충돌 상자는 (x, y) 를 **중심**
	// 으로 잡는다. 그대로 두면 보이는 벽과 막히는 자리가 반 칸씩 어긋난다.
	const float shiftX = (float)(modulesX - 1);
	const float shiftY = (float)(modulesY - 1);

	const float x0 = -1.0f - shiftX;
	const float x1 =  1.0f + shiftX;
	const float y0 = -1.0f - shiftY;
	const float y1 =  1.0f + shiftY;

	MeshPiece p;

	// ── 바닥 ──
	for (int j = 0; j < modulesY; ++j)
	for (int i = 0; i < modulesX; ++i)
	{
		p.mesh = floorM;
		p.ox   = (float)i * MODULE - shiftX;
		p.oy   = (float)j * MODULE - shiftY;
		p.oz   = 0.0f;
		p.yaw  = 0.0f;

		out.push_back(p);
	}

	// ── 긴 벽 ──
	// 앞쪽 첫 칸만 문이고, 뒤쪽 첫 칸은 창이다. 나머지는 민벽.
	for (int i = 0; i < modulesX; ++i)
	{
		p.mesh = (door && i == 0) ? doorM : wallM;
		p.ox   = (float)i * MODULE - shiftX;
		p.oy   = y0;
		p.oz   = 0.0f;
		p.yaw  = 0.0f;

		out.push_back(p);

		p.mesh = (i == 0) ? windowM : wallM;
		p.oy   = y1;
		p.yaw  = 3.1415927f;

		out.push_back(p);
	}

	// ── 짧은 벽 ──
	for (int j = 0; j < modulesY; ++j)
	{
		p.mesh = wallM;
		p.ox   = x0;
		p.oy   = (float)j * MODULE - shiftY;
		p.oz   = 0.0f;
		p.yaw  = HALF;

		out.push_back(p);

		p.ox  = x1;
		p.yaw = -HALF;

		out.push_back(p);
	}

	// ── 모서리 기둥 ──
	const float cx[4] = { x0, x1, x0, x1 };
	const float cy[4] = { y0, y0, y1, y1 };

	for (int k = 0; k < 4; ++k)
	{
		p.mesh = cornerM;
		p.ox   = cx[k];
		p.oy   = cy[k];
		p.oz   = 0.0f;
		p.yaw  = 0.0f;

		out.push_back(p);
	}

	// ── 지붕 ──
	// 깊이가 한 칸을 넘으면 맞배지붕을 그 수만큼 나란히 얹는다. 경사 모듈이
	// 1m 밖에 안 뻗어서, 한 지붕으로 넓은 집을 덮을 방법이 없다.
	for (int j = 0; j < modulesY; ++j)
	{
		float cy0 = (float)j * MODULE - shiftY;

		for (int i = 0; i < modulesX; ++i)
		{
			float ox = (float)i * MODULE - shiftX;

			p.mesh = slopeM;
			p.ox   = ox;
			p.oy   = cy0 - 1.0f;
			p.oz   = WALL_TOP;
			p.yaw  = 0.0f;

			out.push_back(p);

			p.oy  = cy0 + 1.0f;
			p.yaw = 3.1415927f;

			out.push_back(p);

			p.mesh = ridgeM;
			p.oy   = cy0;
			p.oz   = RIDGE;
			p.yaw  = 0.0f;

			out.push_back(p);
		}

		// 박공 — 지붕 양 끝을 막는다
		p.mesh = gableM;
		p.oy   = cy0;
		p.oz   = WALL_TOP;
		p.yaw  = 0.0f;

		p.ox = x0;  out.push_back(p);
		p.ox = x1;  out.push_back(p);
	}
}

void MeshLibrary::BuildSingle(std::vector<MeshPiece>& out, const char* mesh)
{
	int id = Id(mesh);

	if (id < 0)
		return;

	MeshPiece p;

	p.mesh = id;
	p.ox   = 0.0f;
	p.oy   = 0.0f;
	p.oz   = 0.0f;
	p.yaw  = 0.0f;

	out.push_back(p);
}

const std::vector<MeshPiece>& MeshLibrary::Building(int objType) const
{
	if (objType < 0 || objType > OBJ_RUBBLE)
		return m_Empty;

	return m_Pieces[objType];
}

int MeshLibrary::ForObject(int objType) const
{
	if (objType < 0 || objType > OBJ_RUBBLE)
		return -1;

	return m_ByObject[objType];
}

float MeshLibrary::ScaleForObject(int objType) const
{
	for (int i = 0; i < OBJECT_MESH_COUNT; ++i)
		if (OBJECT_MESH[i].type == objType)
			return OBJECT_MESH[i].scale;

	return 1.0f;
}
