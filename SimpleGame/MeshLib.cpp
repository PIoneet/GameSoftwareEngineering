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
		look.id      = sp.Str("id");
		look.label   = sp.Str("label");
		look.counter = sp.Str("counter");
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
