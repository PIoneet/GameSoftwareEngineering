#pragma once

#include <vector>

enum TileType
{
	TILE_GRASS,
	TILE_MEADOW,
	TILE_PATH,
	TILE_SAND,
	TILE_SHALLOW,
	TILE_WATER,
	TILE_FLOOR,     // 폐허 바닥
	TILE_WALL       // 폐허 벽 — 통행 불가
};

enum LevelKind
{
	LEVEL_VILLAGE,   // 튜토리얼 마을
	LEVEL_RUIN       // 1레벨 — 랜덤 생성 폐허
};

enum ObjectType
{
	OBJ_TREE,
	OBJ_PINE,
	OBJ_BUSH,
	OBJ_STUMP,
	OBJ_ROCK,
	OBJ_HOUSE,
	OBJ_INN,
	OBJ_CHAPEL,
	OBJ_FENCE,
	OBJ_WELL,
	OBJ_BOARD,
	OBJ_CAMPFIRE,
	OBJ_LANTERN,
	OBJ_SIGIL,
	OBJ_REED,
	OBJ_CRATE,

	// 폐허
	OBJ_WALL,
	OBJ_PILLAR,
	OBJ_RUBBLE
};

struct WorldObject
{
	ObjectType type;
	float x, y;            // 월드(타일) 좌표 — 밑동 중심
	float halfW, halfH;    // 충돌 반경 (타일 단위)
	float width, height;   // 화면 크기 (픽셀)
	bool  blocking;
	int   variant;         // 색·형태 변주 시드
};

// 맵을 다시 4배(면적)로 키웠다. 112x112 -> 224x224.
//
// 타일 순회는 화면에 보이는 범위만 돌기 때문에(Draw::Tiles) 맵이 커져도
// 프레임 비용은 늘지 않는다. 늘어난 공간에는 외곽 거점을 둔다.
const int MAP_W = 224;
const int MAP_H = 224;

// 충돌 조회용 공간 격자. 오브젝트가 수천 개가 되면 선형 탐색으로는 못 버틴다.
const int GRID_CELL = 4;
const int GRID_W    = MAP_W / GRID_CELL;
const int GRID_H    = MAP_H / GRID_CELL;

// ── 마을 (STORY.md §2-3) ──
//
// 정오각형으로 놓는다. 외접반경 78 이면 이웃 마을 사이가 92 타일이고,
// PLAYER_SPEED(4.6 타일/초)로 걸어서 20 초쯤 걸린다 — 이 숫자가 배치의 근거다.
// 가운데는 호수라 다섯 마을이 물을 둘러싸고 앉은 모양이 된다.
const int VILLAGE_COUNT = 5;

enum VillageStyle
{
	VS_FARM,     // 농촌   — 농부와 주민이 많다
	VS_MINE,     // 광산촌 — 대장장이와 거친 사람들
	VS_SHORE,    // 어촌   — 호숫가
	VS_SHRINE,   // 성지   — 성직자와 신도
	VS_FORT      // 요새   — 침묵의 수도회가 주둔한다
};

struct VillageDef
{
	const wchar_t* name;
	float x, y;
	int   style;
};

extern const VillageDef VILLAGES[VILLAGE_COUNT];

// 마을이 차지하는 반경. 이 안에는 숲도 몬스터도 들이지 않는다.
const float VILLAGE_RADIUS = 17.0f;

// 길 위의 산적 야영지 3곳 — 마을과 마을 사이를 먹고 산다.
const int BANDIT_CAMP_COUNT = 3;

struct BanditCamp
{
	float x, y;
};

extern const BanditCamp BANDIT_CAMPS[BANDIT_CAMP_COUNT];

// 중앙 호수
const float LAKE_X = 112.0f;
const float LAKE_Y = 112.0f;

// 허브 마을 — 퀘스트가 걸려 있어 이름으로도 부를 수 있게 둔다.
const float VILLAGE_CX = 112.0f;
const float VILLAGE_CY = 34.0f;
const float SPAWN_X    = 112.0f;
const float SPAWN_Y    = 24.0f;

// 호숫가 — 비석이 선 자리 (서장 퀘스트의 목적지)
const float SHORE_X = 112.0f;
const float SHORE_Y = 146.0f;
const float SIGIL_X = 112.8f;
const float SIGIL_Y = 146.8f;

// 폐허로 내려가는 입구.
//
// 애쉬게이트와 라벤홀을 잇는 길 중간에서 13 타일 비켜 세웠다 — 그 구간에는
// 원래 아무것도 없었다. 두 마을에서 똑같이 47.7 타일이라 어느 쪽에서 출발해도
// 같은 거리다. 길에서 보이되 길을 막지는 않는 자리다.
//
// 전에는 폐허에 개발용 `0` 키로만 들어갈 수 있었다. 세계에서 걸어갈 수 있는
// 곳이 마을과 야영지뿐이면, 아무리 넓어도 돌아다닐 이유가 없다.
// ── 들판의 보스 소굴 ──
//
// 솔레인과 그레이미어를 잇는 구간에서 13타일 비켜선 자리. 두 마을에서 각
// 47.7타일로, 채석장 입구가 제 두 마을에서 떨어진 거리와 같다.
//
// 고리의 **반대편**에 둔 것은 채석장 입구와 겹치지 않게 하기 위해서다 —
// 둘이 한쪽에 몰리면 나머지 절반이 다시 비어 버린다.
const float BOSS_LAIR_X = 184.4f;
const float BOSS_LAIR_Y = 135.5f;

const float RUIN_ENTRY_X = 67.3f;
const float RUIN_ENTRY_Y = 50.4f;

// 이 거리 안에 서면 내려갈 수 있다.
const float RUIN_ENTRY_RANGE = 2.6f;

// 마을 둘레의 땅이 그 마을의 성격을 띠는 거리.
//
// 마을 사이가 91 타일이다. 34 면 가운데 23 타일이 어느 쪽도 아닌 들판으로
// 남는다 — 경계가 맞닿으면 땅이 칼로 자른 듯 갈려 보인다.
const float BIOME_RADIUS = 34.0f;

// 어촌 옆의 만.
//
// 그레이미어는 "호숫가 어촌" 인데 물에서 51 타일 떨어져 있었다. 마을을 옮기면
// 오각형과 마을 간 20 초 규격이 깨지므로 물을 마을 옆으로 가져왔다.
const float BAY_CX = 195.4f;
const float BAY_CY = 188.8f;
const float BAY_RX = 21.0f;
const float BAY_RY = 17.0f;

// 길가에 놓는 것들. 고리 구간마다 둘씩 열 곳이다.
enum WaysideKind
{
	WAYSIDE_FARMSTEAD,   // 지붕이 내려앉은 농가
	WAYSIDE_CAIRN,       // 길을 알리는 돌무덤
	WAYSIDE_CART,        // 바퀴가 빠진 수레
	WAYSIDE_SHRINE,      // 등불이 켜진 길가 사당
	WAYSIDE_TOWER,       // 무너진 망루
	WAYSIDE_CAMP,        // 식은 모닥불 자리
	WAYSIDE_WELL,        // 들판 한가운데의 우물
	WAYSIDE_GRAVES,      // 이름이 지워진 무덤 몇

	WAYSIDE_KIND_COUNT
};

const int WAYSIDE_COUNT = VILLAGE_COUNT * 2;

// 한 방의 범위 (양 끝 포함)
struct Room
{
	int x0, y0, x1, y1;

	float CenterX() const { return (float)(x0 + x1) * 0.5f + 0.5f; }
	float CenterY() const { return (float)(y0 + y1) * 0.5f + 0.5f; }
};

class World
{
public:
	void Generate();                          // 마을 (튜토리얼)
	void GenerateRuin(unsigned int seed);     // 1레벨 — 랜덤 폐허

	LevelKind Kind()   const { return m_Kind; }
	float     SpawnX() const { return m_SpawnX; }
	float     SpawnY() const { return m_SpawnY; }

	const std::vector<Room>& Rooms() const { return m_Rooms; }

	TileType Tile(int x, int y) const;
	float    Variation(int x, int y) const;   // 0..1, 타일 밝기·디테일 변주

	// 반지름 radius 인 원이 (x, y) 에 놓일 수 있는지.
	bool Blocked(float x, float y, float radius) const;

	// 걸어다닐 수 있는 빈 땅인지 (짐승 스폰용)
	bool IsOpenGround(float x, float y) const;

	const std::vector<WorldObject>& Objects() const { return m_Objects; }

private:
	void CarvePath(float ax, float ay, float bx, float by, float radius);
	void ForceSand(float cx, float cy, float radius);
	// 마을 하나. 성격(VillageStyle)이 랜드마크를 정한다.
	void PlaceVillageAt(float cx, float cy, int style);

	// 길목의 산적 야영지
	void PlaceOutposts();

	// 폐허로 내려가는 입구. 채석장이 무너진 자리다.
	void PlaceRuinEntrance();
	void PlaceBossLair();

	// 마을마다 둘레의 땅이 다르다. outBlend 는 0(가장자리)~1(한복판).
	int  BiomeAt(float x, float y, float& outBlend) const;

	void PlaceShoreBay();        // 어촌 옆의 만
	void PaintBiomes();          // 마을 둘레의 땅을 물들인다
	void ScatterBiomeObjects();  // 바이오마마다 다른 것이 굴러다닌다

	// 길가의 작은 것들. 마을 사이가 비어 있지 않게.
	void PlaceWaysides();
	void WaysideAt(float cx, float cy, int kind);

	// 거점 주변을 비운다 — 숲이 야영지 위에 자라지 않게.
	void ClearArea(float cx, float cy, float radius);
	void PlaceForest();
	void PlaceShore();
	void BuildGrid();

	// ── 폐허 생성 ──
	void CarveRect(int x0, int y0, int x1, int y1, TileType t);
	void CarveCorridor(int ax, int ay, int bx, int by, int half);
	void PlaceRuinObjects();
	void BuildWallShell();

	// 걸을 수 있는 칸이 모두 시작점에서 닿는지 확인하고, 아니면 고친다.
	// 막힌 오브젝트를 먼저 걷어내고, 그래도 닿지 않는 구역은 벽으로 메운다.
	void RepairConnectivity();

	void Add(ObjectType type, float x, float y,
	         float halfW, float halfH, float width, float height, bool blocking);

	float Rand01();

	TileType m_Tiles[MAP_H][MAP_W];
	float    m_Variation[MAP_H][MAP_W];
	bool     m_NearPath[MAP_H][MAP_W];

	std::vector<WorldObject> m_Objects;
	std::vector<int>         m_Grid[GRID_W * GRID_H];
	std::vector<Room>        m_Rooms;

	LevelKind m_Kind   = LEVEL_VILLAGE;
	float     m_SpawnX = SPAWN_X;
	float     m_SpawnY = SPAWN_Y;

	unsigned int m_Rng = 0x5EED1234u;
};
