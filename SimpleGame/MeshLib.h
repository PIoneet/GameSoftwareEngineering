#pragma once

#include <string>
#include <vector>

#include "World.h"
#include "Gltf.h"

// 카탈로그의 UTF-8 을 화면에 뿌릴 wide 로 바꾼다.
//
// windows.h 의 MultiByteToWideChar 를 쓰지 않는다 — 헤더로 새면 매크로 사고가
// 난다(CLAUDE.md 4-5). 한글은 전부 BMP 안이라 서로게이트를 만들 일이 없고,
// JSON 파서를 손으로 만든 것과 같은 결이다.
std::wstring Utf8ToWide(const std::string& s);

class Renderer;

// 인물 한 명의 겉모습 — 어떤 파츠를 입고 어떤 색을 쓰는가.
//
// 휴머노이드 메시 31 개를 열다섯 사람이 공유한다. 파츠 조합과 색 슬롯만
// 달라진다 (Resource/data/character_parts.json 의 presets).
struct CharacterLook
{
	std::string id;

	// 업로드된 메시 번호들. Renderer::DrawSkinned 에 하나씩 넘긴다.
	std::vector<int> parts;

	// 피부 · 머리 · 옷. 각 3 floats, **선형**으로 들고 있는다 —
	// 프래그먼트 셰이더가 sRGB 로 올리기 때문이다.
	float slotColors[9];
};

// 4족의 과(科). 파일이 셋으로 갈려 있고 뼈대도 각각이다.
//
// 구조는 셋이 똑같지만(본 34, 클립 11) GltfModel 객체가 다르므로 SkinnedPose
// 도 과별로 초기화해야 한다 — 노드 번호가 파일마다 다르기 때문이다.
enum
{
	CRE_CANINE = 0,   // 늑대 · 개
	CRE_CERVID,       // 사슴
	CRE_FELINE,       // 표범 · 살쾡이

	CRE_FAMILY_COUNT
};

// 짐승 한 종 — creature_catalog.json 의 species 한 줄.
//
// 릭은 어깨높이 1 m 로 구워져 있고(카탈로그 _note) 종별 크기는 scale 로만
// 준다. 사람과 달리 색이 팔레트 번호가 아니라 RGB 로 바로 적혀 있다.
struct CreatureLook
{
	std::string id;

	// 화면에 그대로 뿌릴 것은 **wide 로 들고 있는다.** 카탈로그는 UTF-8 인데
	// DrawString 은 wchar_t 를 받는다. 쓸 때마다 변환하면 매 프레임 도는 일이
	// 되므로 읽을 때 한 번만 바꾼다.
	std::wstring label;        // 종 이름
	std::wstring temperament;  // 기질 — "보면 덤빈다" 처럼 풀어 쓴 말
	std::wstring counter;      // 공략법

	int   family = -1;
	float scale  = 1.0f;

	std::vector<int> parts;

	// 털 · 배털 · 눈. 사람의 slotColors 와 같은 자리를 쓴다 (선형).
	float slotColors[9];
};

// 건물 한 채를 이루는 조각 하나.
//
// 팩의 건축 모듈은 2m 격자로 설계돼 있다(prop_catalog.json 의 grid). 벽·모서리·
// 지붕을 이 간격으로 쌓으면 집이 된다 — blueprint `cottage_small` 이 그 본보기다.
struct MeshPiece
{
	int   mesh;

	float ox, oy, oz;   // 건물 원점 기준 오프셋 (타일 = 미터)
	float yaw;          // 라디안
};

// Resource 팩의 메시를 읽어 GPU 에 올리고, 게임의 오브젝트 종류와 이어 준다.
//
// 아직 전부를 메시로 바꾸지는 않는다. 이름을 못 찾거나 파일이 없으면 Id() 가 -1 을
// 돌려주고, 그리는 쪽은 기존 2D 모델로 떨어진다 — 리소스가 없어도 게임은 돈다.
class MeshLibrary
{
public:
	// GL 컨텍스트가 선 뒤에 부른다. 실패해도 조용히 넘어간다.
	void LoadAll(Renderer& r);

	bool Ready() const { return m_Ready; }

	// 올라간 메시 번호. 없으면 -1.
	int Id(const char* name) const;

	// 오브젝트 종류에 해당하는 메시. 없으면 -1 (2D 로 떨어진다).
	int ForObject(int objType) const;

	// 건물처럼 여러 조각으로 이뤄진 것. 단일 메시면 비어 있다.
	const std::vector<MeshPiece>& Building(int objType) const;

	// 종류별 그리기 크기 배율. 메시는 미터 단위라 대부분 1 이지만,
	// 숲을 빽빽해 보이게 하려고 나무만 조금 키운다.
	float ScaleForObject(int objType) const;

	int MeshCount() const { return (int)m_Names.size(); }

	// ── 캐릭터 ──
	bool HasHumanoid() const { return m_Humanoid.Loaded() && !m_Looks.empty(); }

	// SkinnedPose 가 계층과 클립을 읽으려면 모델 자체가 필요하다.
	const GltfModel& Humanoid() const { return m_Humanoid; }

	int                  LookCount() const { return (int)m_Looks.size(); }
	const CharacterLook& Look(int i) const;

	// 프리셋 id 로 찾는다 (miren, hodd, player ...). 없으면 -1.
	int FindLook(const char* id) const;

	// 클립 번호 — walk, run, idle, attack_01 ... 없으면 -1.
	int Clip(const char* name) const { return m_Humanoid.FindAnimation(name); }

	// 주무기가 붙는 오른손 소켓의 노드 번호. 없으면 -1.
	int HandSocket() const { return m_HandSocket; }

	// 코드로 만든 검 메시. 소켓 국소 공간에서 날이 +X 를 본다. 없으면 -1.
	int SwordMesh() const { return m_SwordMesh; }

	// 코드로 만든 활 메시. 화살이 +X 로 나가고 활대는 ±Z 로 뻗는다. 없으면 -1.
	int BowMesh() const { return m_BowMesh; }

	// 칼끝이 소켓에서 얼마나 떨어져 있는가(미터). 자취를 그릴 때 쓴다.
	static float SwordTipX() { return 0.80f; }

	// 클립 길이(초). 번호가 틀리면 0.
	float ClipDuration(int clip) const;

	// ── 짐승 ──
	bool HasCreatures() const { return !m_CreLooks.empty(); }

	// 과별 모델. SkinnedPose 가 계층과 클립을 읽는 데 쓴다.
	const GltfModel& CreatureModel(int family) const;

	int                 CreatureCount() const { return (int)m_CreLooks.size(); }
	const CreatureLook& Creature(int i) const;

	// 종 id 로 찾는다 (wolf_winterfang, doe_red ...). 없으면 -1.
	int FindCreature(const char* id) const;

	// 과별 클립 번호와 길이. 과가 갈려 있어 번호를 공유할 수 없다.
	int   CreatureClip(int family, const char* name) const;
	float CreatureClipDuration(int family, int clip) const;

private:
	void LoadFile(Renderer& r, const char* path);

	// 휴머노이드 메시와 프리셋을 읽어 올린다.
	void LoadHumanoid(Renderer& r);

	// 4족 세 과와 종 목록을 읽어 올린다.
	void LoadCreatures(Renderer& r);

	// 검 한 자루를 상자 몇 개로 만들어 올린다. 팩에 무기 메시가 없다.
	void BuildSword(Renderer& r);

	// 활 한 자루. 검과 같은 소켓에 붙는다.
	void BuildBow(Renderer& r);

	// 2m 모듈을 쌓아 건물 한 채를 만든다. modulesX × modulesY 칸.
	void BuildHouse(std::vector<MeshPiece>& out, int modulesX, int modulesY, bool door);

	// 폐허 벽 한 장처럼 조각 하나짜리도 같은 통로로 둔다.
	void BuildSingle(std::vector<MeshPiece>& out, const char* mesh);

	bool m_Ready = false;

	// sk_hand_R 의 노드 번호. 이름으로 찾는 일을 매 프레임 하지 않는다.
	int m_HandSocket = -1;
	int m_SwordMesh  = -1;
	int m_BowMesh    = -1;

	// ── 짐승 ──
	// 과마다 모델과 파츠 표를 따로 둔다. 종은 과를 가리키기만 한다.
	GltfModel                m_CreModel[CRE_FAMILY_COUNT];
	std::vector<std::string> m_CrePartNames[CRE_FAMILY_COUNT];
	std::vector<int>         m_CrePartIds[CRE_FAMILY_COUNT];

	std::vector<CreatureLook> m_CreLooks;

	std::vector<std::string> m_Names;
	std::vector<int>         m_Ids;

	// OBJ_* → 메시 번호. 한 번 찾아 두고 매 프레임 쓰지 않는다.
	int m_ByObject[OBJ_RUBBLE + 1];

	// OBJ_* → 조립 조각들. 건물만 채워진다.
	std::vector<MeshPiece> m_Pieces[OBJ_RUBBLE + 1];

	std::vector<MeshPiece> m_Empty;

	// ── 캐릭터 ──
	GltfModel                  m_Humanoid;
	std::vector<std::string>   m_PartNames;   // 올린 순서대로
	std::vector<int>           m_PartIds;
	std::vector<CharacterLook> m_Looks;
};
