#include "stdafx.h"
#include "World.h"
#include "Profiler.h"

#include <cmath>

const VillageDef VILLAGES[VILLAGE_COUNT] =
{
	{ L"라벤홀",  112.0f,   34.0f, VS_FARM    },   // 허브 · 농촌
	{ L"솔레인",  186.2f,   87.9f, VS_MINE    },   // 광산촌
	{ L"그레이미어",  157.8f,  175.1f, VS_SHORE   },   // 호숫가 어촌
	{ L"성소 베일",   66.2f,  175.1f, VS_SHRINE  },   // 성지
	{ L"애쉬게이트",   37.8f,   87.9f, VS_FORT    },   // 변경 요새
};

// 길 한복판은 피해 바깥으로 11타일 비켜 세운다 — 길목을 지키되 길을 막지는 않는다.
const BanditCamp BANDIT_CAMPS[BANDIT_CAMP_COUNT] =
{
	{  155.6f,   52.0f },
	{  112.0f,  186.1f },
	{   41.5f,  134.9f },
};

// 호수 — 타원 하나로 잡고 가장자리를 노이즈로 흔들어 원형 티를 없앤다.
// 다섯 마을이 이 물을 둘러싸고 앉는다.
static const float LAKE_CX = LAKE_X;
static const float LAKE_CY = LAKE_Y;
static const float LAKE_RX = 27.0f;
static const float LAKE_RY = 21.0f;

static int ClampInt(int v, int lo, int hi)
{
	return v < lo ? lo : (v > hi ? hi : v);
}

static float Hash01(int x, int y)
{
	unsigned int h = (unsigned int)(x * 374761393) + (unsigned int)(y * 668265263);
	h = (h ^ (h >> 13)) * 1274126177u;

	return (float)((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
}

static float SmoothNoise(float x, float y)
{
	int   xi = (int)floorf(x);
	int   yi = (int)floorf(y);
	float xf = x - (float)xi;
	float yf = y - (float)yi;

	float u = xf * xf * (3.0f - 2.0f * xf);
	float v = yf * yf * (3.0f - 2.0f * yf);

	float a = Hash01(xi,     yi);
	float b = Hash01(xi + 1, yi);
	float c = Hash01(xi,     yi + 1);
	float d = Hash01(xi + 1, yi + 1);

	return (a * (1.0f - u) + b * u) * (1.0f - v)
	     + (c * (1.0f - u) + d * u) * v;
}

float World::Rand01()
{
	m_Rng = m_Rng * 1664525u + 1013904223u;

	return (float)((m_Rng >> 8) & 0xFFFFFFu) / 16777216.0f;
}

TileType World::Tile(int x, int y) const
{
	// 맵 밖은 통행 불가로 취급한다.
	if (x < 0 || y < 0 || x >= MAP_W || y >= MAP_H)
		return TILE_WATER;

	return m_Tiles[y][x];
}

float World::Variation(int x, int y) const
{
	if (x < 0 || y < 0 || x >= MAP_W || y >= MAP_H)
		return 0.5f;

	return m_Variation[y][x];
}

void World::Add(ObjectType type, float x, float y,
                float halfW, float halfH, float width, float height, bool blocking)
{
	WorldObject o;

	o.type     = type;
	o.x        = x;
	o.y        = y;
	o.halfW    = halfW;
	o.halfH    = halfH;
	o.width    = width;
	o.height   = height;
	o.blocking = blocking;
	o.variant  = (int)(Rand01() * 1000.0f);

	m_Objects.push_back(o);
}


// ─────────────────────────────────────────────────────────────────────────
//  지형 생성
// ─────────────────────────────────────────────────────────────────────────

void World::CarvePath(float ax, float ay, float bx, float by, float radius)
{
	float dx  = bx - ax;
	float dy  = by - ay;
	float len = sqrtf(dx * dx + dy * dy);

	if (len < 0.001f)
		return;

	int steps = (int)(len * 4.0f);

	for (int s = 0; s <= steps; ++s)
	{
		float t  = (float)s / (float)steps;
		float px = ax + dx * t;
		float py = ay + dy * t;

		// 길 가장자리를 살짝 흔들어 자로 그은 티를 없앤다.
		float wob = (SmoothNoise(px * 0.3f, py * 0.3f) - 0.5f) * 0.6f;
		float r   = radius + wob;

		int x0 = (int)floorf(px - r), x1 = (int)floorf(px + r);
		int y0 = (int)floorf(py - r), y1 = (int)floorf(py + r);

		for (int ty = y0; ty <= y1; ++ty)
		for (int tx = x0; tx <= x1; ++tx)
		{
			if (tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H)
				continue;

			float ddx = ((float)tx + 0.5f) - px;
			float ddy = ((float)ty + 0.5f) - py;
			float d   = sqrtf(ddx * ddx + ddy * ddy);

			// 나무 배제용 여유 폭 — 길보다 넓게 잡는다.
			if (d < r + 1.5f)
				m_NearPath[ty][tx] = true;

			if (d < r && m_Tiles[ty][tx] != TILE_WATER && m_Tiles[ty][tx] != TILE_SHALLOW)
				m_Tiles[ty][tx] = TILE_PATH;
		}
	}
}

void World::ForceSand(float cx, float cy, float radius)
{
	int x0 = (int)floorf(cx - radius), x1 = (int)floorf(cx + radius);
	int y0 = (int)floorf(cy - radius), y1 = (int)floorf(cy + radius);

	for (int ty = y0; ty <= y1; ++ty)
	for (int tx = x0; tx <= x1; ++tx)
	{
		if (tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H)
			continue;

		float ddx = ((float)tx + 0.5f) - cx;
		float ddy = ((float)ty + 0.5f) - cy;

		if (ddx * ddx + ddy * ddy > radius * radius)
			continue;

		m_Tiles[ty][tx] = TILE_SAND;
	}
}

// 타일만 보고 걸을 수 있는지 — 오브젝트는 보지 않는다.
static bool TileWalkable(TileType t)
{
	return t != TILE_WALL && t != TILE_WATER;
}

void World::Generate()
{
	m_Kind   = LEVEL_VILLAGE;
	m_SpawnX = SPAWN_X;
	m_SpawnY = SPAWN_Y;

	m_Rng = 0x5EED1234u;
	m_Objects.clear();
	m_Rooms.clear();

	for (int i = 0; i < GRID_W * GRID_H; ++i)
		m_Grid[i].clear();

	// ── 1) 기본 지면 ────────────────────────────────────────────────
	for (int y = 0; y < MAP_H; ++y)
	for (int x = 0; x < MAP_W; ++x)
	{
		float n = SmoothNoise((float)x * 0.09f, (float)y * 0.09f);

		m_Tiles[y][x]     = (n > 0.57f) ? TILE_MEADOW : TILE_GRASS;
		m_Variation[y][x] = Hash01(x, y);
		m_NearPath[y][x]  = false;
	}

	// ── 2) 호수 ─────────────────────────────────────────────────────
	for (int y = 0; y < MAP_H; ++y)
	for (int x = 0; x < MAP_W; ++x)
	{
		float dx = ((float)x - LAKE_CX) / LAKE_RX;
		float dy = ((float)y - LAKE_CY) / LAKE_RY;
		float d  = dx * dx + dy * dy;

		d += (SmoothNoise((float)x * 0.15f + 7.0f, (float)y * 0.15f + 3.0f) - 0.5f) * 0.32f;

		if      (d < 0.74f) m_Tiles[y][x] = TILE_WATER;
		else if (d < 0.94f) m_Tiles[y][x] = TILE_SHALLOW;
		else if (d < 1.18f) m_Tiles[y][x] = TILE_SAND;
	}

	// ── 2-1) 어촌 옆의 만 ───────────────────────────────────────────
	PlaceShoreBay();

	// ── 2-2) 마을 둘레의 땅 ─────────────────────────────────────────
	// 길보다 **먼저** 칠한다. 길은 그 위에 나야 한다.
	PaintBiomes();

	// ── 3) 길 ───────────────────────────────────────────────────────
	// 이웃한 마을끼리 고리로 잇는다. 어느 마을에서 출발해도 양쪽으로 길이 있고,
	// 소문을 나르는 NPC 와 산적이 같은 길을 쓴다.
	for (int i = 0; i < VILLAGE_COUNT; ++i)
	{
		const VillageDef& a = VILLAGES[i];
		const VillageDef& b = VILLAGES[(i + 1) % VILLAGE_COUNT];

		CarvePath(a.x, a.y, b.x, b.y, 1.5f);
	}

	// 허브에서 호숫가 비석으로 내려가는 샛길 — 서장 퀘스트의 동선.
	CarvePath(VILLAGE_CX, VILLAGE_CY, SHORE_X, SHORE_Y, 1.2f);

	// 비석이 설 자리는 마른 모래로 만들어 둔다.
	ForceSand(SIGIL_X, SIGIL_Y, 3.4f);

	// ── 4) 배치 ─────────────────────────────────────────────────────
	for (int i = 0; i < VILLAGE_COUNT; ++i)
		PlaceVillageAt(VILLAGES[i].x, VILLAGES[i].y, VILLAGES[i].style);

	PlaceOutposts();
	PlaceRuinEntrance();
	PlaceBossLair();
	PlaceWaysides();
	PlaceShore();
	ScatterBiomeObjects();
	PlaceForest();

	BuildGrid();
}


// ─────────────────────────────────────────────────────────────────────────
//  배치
// ─────────────────────────────────────────────────────────────────────────

// 거점이 설 자리를 비운다.
//
// PlaceForest 는 m_NearPath 가 선 칸을 건너뛴다. 마을을 길과 같은 취급으로
// 표시해 두면 광장 한복판에 소나무가 자라지 않는다.
void World::ClearArea(float cx, float cy, float radius)
{
	int x0 = (int)(cx - radius), x1 = (int)(cx + radius);
	int y0 = (int)(cy - radius), y1 = (int)(cy + radius);

	for (int y = y0; y <= y1; ++y)
	for (int x = x0; x <= x1; ++x)
	{
		if (x < 0 || y < 0 || x >= MAP_W || y >= MAP_H)
			continue;

		float dx = (float)x + 0.5f - cx;
		float dy = (float)y + 0.5f - cy;

		if (dx * dx + dy * dy > radius * radius)
			continue;

		// 물가는 건드리지 않는다. 어촌이 호수를 메우면 곤란하다.
		if (m_Tiles[y][x] == TILE_WATER || m_Tiles[y][x] == TILE_SHALLOW)
			continue;

		m_NearPath[y][x] = true;
	}
}

// 마을 하나를 세운다.
//
// 다섯 마을이 같은 코드로 서지만 같아 보이면 안 된다. 집은 광장을 둘러싸고
// 고르게 놓되 각도와 거리를 흔들고, **성격(style)이 랜드마크를 정한다** —
// 그게 멀리서도 "여기가 어디인지" 알아보게 하는 유일한 단서다.
void World::PlaceVillageAt(float cx, float cy, int style)
{
	ClearArea(cx, cy, VILLAGE_RADIUS);

	// ── 광장 ──
	if (style == VS_FORT)
		Add(OBJ_CAMPFIRE, cx, cy, 0.7f, 0.7f, 50.0f, 44.0f, true);
	else
		Add(OBJ_WELL, cx, cy, 0.8f, 0.8f, 54.0f, 50.0f, true);

	// ── 집 ──
	// 광장을 둘러싸는 고리. 각도를 고르게 나눈 뒤 흔들어 격자 티를 없앤다.
	int houses = (style == VS_SHRINE) ? 6 : 8;

	for (int i = 0; i < houses; ++i)
	{
		float a = (float)i / (float)houses * 6.2832f + Rand01() * 0.45f;
		float r = 8.5f + Rand01() * 4.0f;

		float hx = cx + cosf(a) * r;
		float hy = cy + sinf(a) * r;

		float scale = 0.9f + Rand01() * 0.3f;

		// 상자는 조립된 메시의 실제 외곽에 맞춘다 (MeshLib::BuildHouse — 2x1 칸).
		// 벽이 2.1m 라 4m 가 아니라 4.34m 다. 모서리 기둥이 조금 더 튀어나온다.
		// 픽셀 크기는 메시를 못 찾았을 때의 2D 폴백만 쓴다.
		Add(OBJ_HOUSE, hx, hy, 2.17f, 1.17f, 118.0f * scale, 102.0f * scale, true);
	}

	// ── 성격이 드러나는 자리 ──
	switch (style)
	{

	case VS_FARM:
	{
		// 여관과 밭. 울타리에는 길이 들어오는 쪽으로 문을 낸다.
		Add(OBJ_INN, cx - 6.0f, cy - 7.0f, 3.17f, 2.17f, 168.0f, 136.0f, true);   // 3x2 칸

		const float fx0 = cx + 5.0f, fx1 = cx + 14.0f;
		const float fy0 = cy + 5.0f, fy1 = cy + 13.0f;

		for (float x = fx0; x <= fx1; x += 1.0f)
		{
			bool gate = (x > cx + 8.5f && x < cx + 10.5f);

			if (!gate)
				Add(OBJ_FENCE, x, fy0, 0.45f, 0.35f, 30.0f, 26.0f, true);

			Add(OBJ_FENCE, x, fy1, 0.45f, 0.35f, 30.0f, 26.0f, true);
		}

		for (float y = fy0 + 1.0f; y < fy1; y += 1.0f)
		{
			Add(OBJ_FENCE, fx0, y, 0.35f, 0.45f, 30.0f, 26.0f, true);
			Add(OBJ_FENCE, fx1, y, 0.35f, 0.45f, 30.0f, 26.0f, true);
		}

		Add(OBJ_STUMP, cx + 12.0f, cy - 4.0f, 0.4f, 0.4f, 34.0f, 22.0f, true);

		break;
	}

	case VS_MINE:
	{
		// 파낸 돌이 쌓여 있고, 쓰다 버린 궤짝이 널려 있다.
		for (int i = 0; i < 7; ++i)
		{
			float a = Rand01() * 6.2832f;
			float r = 6.0f + Rand01() * 9.0f;

			Add(OBJ_ROCK, cx + cosf(a) * r, cy + sinf(a) * r,
			    0.4f, 0.35f, 34.0f + Rand01() * 14.0f, 22.0f, true);
		}

		for (int i = 0; i < 5; ++i)
		{
			float a = Rand01() * 6.2832f;
			float r = 4.0f + Rand01() * 7.0f;

			Add(OBJ_CRATE, cx + cosf(a) * r, cy + sinf(a) * r,
			    0.4f, 0.4f, 30.0f, 26.0f, true);
		}

		break;
	}

	case VS_SHORE:
	{
		// 호수를 향해 짐이 쌓여 있다. 배는 없지만 있던 자리는 보인다.
		float ax = LAKE_X - cx;
		float ay = LAKE_Y - cy;
		float al = sqrtf(ax * ax + ay * ay);

		if (al > 0.01f) { ax /= al; ay /= al; }

		for (int i = 0; i < 5; ++i)
		{
			float t = 6.0f + (float)i * 2.1f;
			float s = (Rand01() - 0.5f) * 7.0f;

			Add(OBJ_CRATE, cx + ax * t - ay * s, cy + ay * t + ax * s,
			    0.4f, 0.4f, 30.0f, 26.0f, true);
		}

		Add(OBJ_ROCK, cx + ax * 13.0f + ay * 5.0f, cy + ay * 13.0f - ax * 5.0f,
		    0.4f, 0.35f, 38.0f, 24.0f, true);

		break;
	}

	case VS_SHRINE:
	{
		// 예배당과 비석. 등불은 두지 않는다 — 이 마을은 어둡다.
		Add(OBJ_CHAPEL, cx, cy - 8.0f, 3.17f, 1.17f, 140.0f, 158.0f, true);   // 3x1 칸
		Add(OBJ_SIGIL,  cx, cy + 5.5f, 0.5f, 0.5f,  48.0f,  58.0f, true);

		for (int i = 0; i < 5; ++i)
		{
			float a = (float)i / 5.0f * 6.2832f;

			Add(OBJ_PINE, cx + cosf(a) * 14.0f, cy + sinf(a) * 14.0f,
			    0.4f, 0.4f, 50.0f, 110.0f, true);
		}

		break;
	}

	case VS_FORT:
	default:
	{
		// 줄 맞춘 울타리와 게시판. 질서가 배치로 보이게.
		Add(OBJ_BOARD, cx + 3.0f, cy - 3.2f, 0.5f, 0.4f, 48.0f, 56.0f, true);

		for (int i = 0; i < 4; ++i)
		{
			float ox = -3.0f + (float)i * 2.0f;

			Add(OBJ_CRATE, cx + ox, cy + 3.6f, 0.4f, 0.4f, 30.0f, 26.0f, true);
		}

		// 바깥 울타리 — 길이 들어오는 쪽만 비운다.
		for (int i = 0; i < 40; ++i)
		{
			float a = (float)i / 40.0f * 6.2832f;

			// 마을 중심에서 바깥(맵 중심 반대쪽)으로 난 길목은 비운다.
			float toward = atan2f(LAKE_Y - cy, LAKE_X - cx);
			float diff   = fabsf(a - toward);

			if (diff > 3.1416f)
				diff = 6.2832f - diff;

			if (diff < 0.35f)
				continue;

			Add(OBJ_FENCE, cx + cosf(a) * 15.0f, cy + sinf(a) * 15.0f,
			    0.4f, 0.4f, 30.0f, 26.0f, true);
		}

		break;
	}

	}

	// ── 등불과 자잘한 것들 ──
	if (style != VS_SHRINE)
	{
		for (int i = 0; i < 3; ++i)
		{
			float a = Rand01() * 6.2832f;
			float r = 4.0f + Rand01() * 3.0f;

			Add(OBJ_LANTERN, cx + cosf(a) * r, cy + sinf(a) * r,
			    0.35f, 0.35f, 26.0f, 62.0f, true);
		}
	}

	for (int i = 0; i < 4; ++i)
	{
		float a = Rand01() * 6.2832f;
		float r = 10.0f + Rand01() * 6.0f;

		if (Rand01() > 0.45f)
		{
			Add(OBJ_TREE, cx + cosf(a) * r, cy + sinf(a) * r,
			    0.4f, 0.4f, 50.0f, 100.0f, true);
		}
		else
		{
			Add(OBJ_BUSH, cx + cosf(a) * r, cy + sinf(a) * r,
			    0.4f, 0.4f, 36.0f, 28.0f, true);
		}
	}
}

// 길목의 산적 야영지.
//
// 마을 안이 아니라 마을과 마을 **사이**에 둔다. 여행하는 NPC 와 플레이어가
// 지나는 자리라, 가만히 있어도 사건이 난다.
void World::PlaceOutposts()
{
	for (int i = 0; i < BANDIT_CAMP_COUNT; ++i)
	{
		const float cx = BANDIT_CAMPS[i].x;
		const float cy = BANDIT_CAMPS[i].y;

		ClearArea(cx, cy, 9.0f);

		Add(OBJ_CAMPFIRE, cx, cy, 0.7f, 0.7f, 50.0f, 44.0f, true);

		Add(OBJ_CRATE, cx - 3.2f, cy - 2.0f, 0.4f, 0.4f, 34.0f, 30.0f, true);
		Add(OBJ_CRATE, cx + 3.6f, cy + 1.2f, 0.4f, 0.4f, 32.0f, 28.0f, true);
		Add(OBJ_STUMP, cx - 4.6f, cy + 0.4f, 0.4f, 0.4f, 36.0f, 24.0f, true);
		Add(OBJ_STUMP, cx + 4.8f, cy - 1.6f, 0.4f, 0.4f, 34.0f, 22.0f, true);

		// 반쪽짜리 방책 — 한쪽만 막았다
		for (float x = cx - 5.0f; x <= cx + 5.0f; x += 1.0f)
			Add(OBJ_FENCE, x, cy - 6.0f, 0.45f, 0.35f, 30.0f, 26.0f, true);

		Add(OBJ_ROCK, cx - 7.0f, cy + 5.0f, 0.4f, 0.35f, 40.0f, 26.0f, true);
	}
}

// 폐허로 내려가는 입구 — 무너진 채석장.
//
// 길에서 샛길로 들어오면 돌을 캐낸 자리가 나오고, 그 안쪽이 무너져 아래로
// 뚫려 있다. 기둥 둘을 문설주처럼 세워 "여기가 입구다" 가 읽히게 한다.
//
// 입구 자체는 **막지 않는다.** 밟고 설 수 있어야 E 로 내려간다.
// 어느 마을의 땅인가.
//
// 가장 가까운 마을이 BIOME_RADIUS 안이면 그 성격이 땅을 물들인다. 마을 사이가
// 91 타일이라 34 로 잡으면 가운데 23 타일은 어느 쪽도 아닌 들판으로 남는다 —
// 경계가 맞닿으면 땅이 칼로 자른 듯 갈려 보인다.
//
// outBlend 는 0(가장자리)에서 1(마을 한복판)로 간다. 가장자리로 갈수록 옅게
// 섞어야 띠가 보이지 않는다.
int World::BiomeAt(float x, float y, float& outBlend) const
{
	outBlend = 0.0f;

	int   best  = -1;
	float bestD = BIOME_RADIUS;

	for (int i = 0; i < VILLAGE_COUNT; ++i)
	{
		float dx = x - VILLAGES[i].x;
		float dy = y - VILLAGES[i].y;
		float d  = sqrtf(dx * dx + dy * dy);

		if (d < bestD)
		{
			bestD = d;
			best  = VILLAGES[i].style;
		}
	}

	if (best < 0)
		return -1;

	float t = 1.0f - bestD / BIOME_RADIUS;

	outBlend = t * t * (3.0f - 2.0f * t);

	return best;
}

// 어촌 옆의 만.
//
// 그레이미어는 "호숫가 어촌" 인데 물에서 51 타일 떨어져 있었다. 마을을 옮기면
// 오각형이 깨지고 마을 간 이동이 20 초라는 규격도 흐트러지므로, 물을 마을
// 옆으로 가져온다. 물가가 마을 경계에서 2 타일 밖에 닿는다.
void World::PlaceShoreBay()
{
	for (int y = 0; y < MAP_H; ++y)
	for (int x = 0; x < MAP_W; ++x)
	{
		float dx = ((float)x - BAY_CX) / BAY_RX;
		float dy = ((float)y - BAY_CY) / BAY_RY;
		float d  = dx * dx + dy * dy;

		// 호수와 같은 방식으로 가장자리를 흐트러뜨린다 — 타원이 그대로 보이면
		// 사람이 판 저수지처럼 읽힌다.
		d += (SmoothNoise((float)x * 0.15f + 19.0f, (float)y * 0.15f + 11.0f) - 0.5f) * 0.32f;

		if      (d < 0.74f) m_Tiles[y][x] = TILE_WATER;
		else if (d < 0.94f) m_Tiles[y][x] = TILE_SHALLOW;
		else if (d < 1.22f) m_Tiles[y][x] = TILE_SAND;
	}
}

// 마을마다 둘레의 땅을 물들인다.
//
// 타일이 여섯 가지뿐이라(풀·초지·길·모래·여울·물) 크게 칠할 수는 없다.
// 대신 비율을 틀어 "여기는 다른 땅이다" 가 읽히게 한다.
void World::PaintBiomes()
{
	for (int y = 0; y < MAP_H; ++y)
	for (int x = 0; x < MAP_W; ++x)
	{
		TileType t = m_Tiles[y][x];

		// 물과 길은 건드리지 않는다. 물은 지형의 뼈대고 길은 아직 안 났다.
		if (t != TILE_GRASS && t != TILE_MEADOW)
			continue;

		float blend = 0.0f;
		int   b     = BiomeAt((float)x + 0.5f, (float)y + 0.5f, blend);

		if (b < 0)
			continue;

		// 얼룩. 같은 바이오마 안에서도 고르게 칠하지 않는다.
		float n = SmoothNoise((float)x * 0.11f + 53.0f, (float)y * 0.11f + 29.0f);

		switch (b)
		{
		// 광산촌 — 파헤친 자갈 바닥이 드러난다.
		case VS_MINE:
			if (n < 0.34f + blend * 0.30f)
				m_Tiles[y][x] = TILE_SAND;

			break;

		// 농촌 — 갈아 둔 밭이 넓다.
		case VS_FARM:
			if (n > 0.46f - blend * 0.24f)
				m_Tiles[y][x] = TILE_MEADOW;

			break;

		// 변경 요새 — 바람이 들어 풀만 남았다. 나무가 서지 못한다.
		case VS_FORT:
			if (n > 0.40f - blend * 0.26f)
				m_Tiles[y][x] = TILE_MEADOW;

			break;

		// 성지 — 땅이 죽었다. 초지가 사라지고 마른 풀만 남는다.
		case VS_SHRINE:
			if (blend > 0.25f)
				m_Tiles[y][x] = TILE_GRASS;

			break;

		// 어촌 — 물가의 모래가 안쪽까지 들어온다.
		default:
			if (n < 0.22f + blend * 0.22f)
				m_Tiles[y][x] = TILE_SAND;

			break;
		}
	}
}

// 바이오마마다 다른 것이 굴러다닌다.
void World::ScatterBiomeObjects()
{
	for (int y = 0; y < MAP_H; ++y)
	for (int x = 0; x < MAP_W; ++x)
	{
		TileType t = m_Tiles[y][x];

		if (t != TILE_GRASS && t != TILE_MEADOW && t != TILE_SAND)
			continue;

		if (m_NearPath[y][x])
			continue;

		float fx = (float)x + 0.5f;
		float fy = (float)y + 0.5f;

		float blend = 0.0f;
		int   b     = BiomeAt(fx, fy, blend);

		if (b < 0 || blend < 0.12f)
			continue;

		// 마을 안쪽은 비워 둔다 — 집과 겹친다.
		bool inTown = false;

		for (int v = 0; v < VILLAGE_COUNT && !inTown; ++v)
		{
			float vx = fx - VILLAGES[v].x;
			float vy = fy - VILLAGES[v].y;

			inTown = (vx * vx + vy * vy) < (VILLAGE_RADIUS * VILLAGE_RADIUS + 60.0f);
		}

		if (inTown)
			continue;

		switch (b)
		{
		// 광산촌 — 캐다 만 바위가 널렸다.
		case VS_MINE:
			if (Rand01() < 0.018f * blend)
			{
				float s = 0.8f + Rand01() * 0.8f;

				Add(OBJ_ROCK, fx, fy, 0.4f * s, 0.35f * s,
				    38.0f * s, 26.0f * s, true);
			}

			break;

		// 성지 — 죽은 침엽수가 드문드문 선다.
		case VS_SHRINE:
			if (Rand01() < 0.012f * blend)
			{
				float s = 0.9f + Rand01() * 0.5f;

				Add(OBJ_PINE, fx, fy, 0.38f, 0.38f,
				    46.0f * s, 110.0f * s, true);
			}
			else if (Rand01() < 0.004f * blend)
			{
				Add(OBJ_STUMP, fx, fy, 0.38f, 0.38f, 32.0f, 20.0f, true);
			}

			break;

		// 어촌 — 물가의 갈대.
		case VS_SHORE:
			if (t == TILE_SAND && Rand01() < 0.030f * blend)
				Add(OBJ_REED, fx, fy, 0.3f, 0.3f, 26.0f, 34.0f, true);

			break;

		// 농촌 — 밭 가장자리의 덤불과 그루터기.
		case VS_FARM:
			if (Rand01() < 0.010f * blend)
			{
				if (Rand01() > 0.45f)
					Add(OBJ_BUSH, fx, fy, 0.4f, 0.4f, 34.0f, 28.0f, true);
				else
					Add(OBJ_STUMP, fx, fy, 0.38f, 0.38f, 32.0f, 20.0f, true);
			}

			break;

		default:
			break;
		}
	}
}

// 들판의 보스 소굴.
//
// 무언가 살고 있다고 읽혀야 한다. 채석장 입구가 "사람이 있었다가 떠난 자리"
// 라면 여기는 "사람이 오면 안 되는 자리" 다 — 등불을 두지 않는다.
void World::PlaceBossLair()
{
	const float cx = BOSS_LAIR_X;
	const float cy = BOSS_LAIR_Y;

	ClearArea(cx, cy, 11.0f);

	// 길에서 들어오는 샛길. 솔레인-그레이미어 길목으로 잇는다.
	CarvePath(cx, cy,
	          (VILLAGES[1].x + VILLAGES[2].x) * 0.5f,
	          (VILLAGES[1].y + VILLAGES[2].y) * 0.5f,
	          1.1f);

	// 한가운데는 맨땅이다. 풀이 자라지 않는다.
	ForceSand(cx, cy, 6.0f);

	// ── 무너진 선돌 ──
	// 둘레를 둘러 세운다. 가운데는 비워 둔다 — 보스가 설 자리이고,
	// 덩치가 1.8배라 넉넉해야 한다.
	Add(OBJ_PILLAR, cx - 5.2f, cy - 2.2f, 0.5f, 0.5f, 42.0f, 58.0f, true);
	Add(OBJ_PILLAR, cx + 5.4f, cy - 1.8f, 0.5f, 0.5f, 40.0f, 54.0f, true);
	Add(OBJ_PILLAR, cx - 1.4f, cy - 5.6f, 0.5f, 0.5f, 44.0f, 60.0f, true);
	Add(OBJ_PILLAR, cx + 2.6f, cy + 5.2f, 0.5f, 0.5f, 38.0f, 50.0f, true);

	// ── 짓밟힌 돌무더기 ──
	Add(OBJ_RUBBLE, cx - 3.0f, cy + 3.4f, 0.6f, 0.4f, 50.0f, 28.0f, true);
	Add(OBJ_RUBBLE, cx + 3.8f, cy + 2.0f, 0.5f, 0.4f, 44.0f, 26.0f, true);
	Add(OBJ_RUBBLE, cx - 4.4f, cy + 0.6f, 0.5f, 0.4f, 46.0f, 24.0f, true);

	// ── 바위 ──
	Add(OBJ_ROCK, cx + 1.6f, cy - 3.8f, 0.5f, 0.45f, 54.0f, 36.0f, true);
	Add(OBJ_ROCK, cx - 2.2f, cy + 6.0f, 0.45f, 0.4f, 44.0f, 30.0f, true);

	// ── 죽은 나무 ──
	// 살아 있는 나무를 두지 않는다. 여기만 숲이 비어 있어야 눈에 띈다.
	Add(OBJ_STUMP, cx + 4.6f, cy - 4.2f, 0.45f, 0.4f, 40.0f, 26.0f, true);
	Add(OBJ_STUMP, cx - 6.0f, cy + 2.8f, 0.4f, 0.4f, 36.0f, 24.0f, true);
}

void World::PlaceRuinEntrance()
{
	const float cx = RUIN_ENTRY_X;
	const float cy = RUIN_ENTRY_Y;

	ClearArea(cx, cy, 10.0f);

	// 길에서 들어오는 샛길. 가장 가까운 길목(애쉬게이트-라벤홀 중간)으로 잇는다.
	CarvePath(cx, cy,
	          (VILLAGES[0].x + VILLAGES[4].x) * 0.5f,
	          (VILLAGES[0].y + VILLAGES[4].y) * 0.5f,
	          1.1f);

	// 파낸 바닥은 맨땅이다.
	ForceSand(cx, cy, 5.0f);

	// ── 문설주 ──
	// 입구를 사이에 두고 둘. 가운데는 비워 둔다 — 걸어 들어가야 하니까.
	Add(OBJ_PILLAR, cx - 2.6f, cy - 0.4f, 0.5f, 0.5f, 44.0f, 62.0f, true);
	Add(OBJ_PILLAR, cx + 2.6f, cy - 0.4f, 0.5f, 0.5f, 44.0f, 62.0f, true);

	// ── 무너진 돌무더기 ──
	// 입구 뒤를 둘러 "여기서 끊긴다" 는 느낌을 준다.
	Add(OBJ_RUBBLE, cx - 1.6f, cy - 3.0f, 0.5f, 0.4f, 42.0f, 26.0f, true);
	Add(OBJ_RUBBLE, cx + 1.8f, cy - 3.2f, 0.5f, 0.4f, 40.0f, 24.0f, true);
	Add(OBJ_RUBBLE, cx,        cy - 4.2f, 0.6f, 0.4f, 52.0f, 30.0f, true);

	// ── 캐다 만 바위 ──
	Add(OBJ_ROCK, cx - 5.4f, cy + 1.2f, 0.5f, 0.45f, 52.0f, 34.0f, true);
	Add(OBJ_ROCK, cx + 5.0f, cy + 2.4f, 0.45f, 0.4f, 46.0f, 30.0f, true);
	Add(OBJ_ROCK, cx + 4.2f, cy - 3.4f, 0.4f, 0.35f, 38.0f, 26.0f, true);

	// ── 버리고 간 것들 ──
	// 사람이 있었다가 떠난 자리로 읽혀야 한다.
	Add(OBJ_CRATE, cx - 4.0f, cy + 3.6f, 0.4f, 0.4f, 34.0f, 30.0f, true);
	Add(OBJ_STUMP, cx + 2.2f, cy + 4.0f, 0.4f, 0.4f, 36.0f, 24.0f, true);

	// 등불 하나. 밤에 멀리서도 보이게 — 블룸이 이걸 집어 준다.
	Add(OBJ_LANTERN, cx - 3.2f, cy + 0.6f, 0.35f, 0.35f, 26.0f, 44.0f, true);
}

// 길가의 작은 것들.
//
// 마을 사이가 91 타일인데 그 사이에 야영지 셋과 채석장 하나뿐이었다. 20 초를
// 걷는 동안 볼 것이 없으면 세계가 넓은 게 아니라 비어 있는 것이다.
//
// 고리 구간마다 두 곳씩 열 곳. 중간점은 야영지와 채석장이 이미 쓰고 있어
// 0.30 과 0.70 에 놓고, 길에서 7~10 타일 비켜 세운다 — 길에서 보이되 길을
// 막지 않는 거리다. 서로 가장 가까운 둘이 34 타일이라 겹쳐 보이지 않는다.
//
// 모델을 새로 굽지 않는다. 있는 오브젝트의 조합만으로 "여기서 무슨 일이
// 있었다" 가 읽히면 된다.
void World::PlaceWaysides()
{
	for (int i = 0; i < VILLAGE_COUNT; ++i)
	{
		const VillageDef& a = VILLAGES[i];
		const VillageDef& b = VILLAGES[(i + 1) % VILLAGE_COUNT];

		float dx = b.x - a.x;
		float dy = b.y - a.y;
		float len = sqrtf(dx * dx + dy * dy);

		if (len < 1.0f)
			continue;

		// 길과 직각인 방향.
		float px = -dy / len;
		float py =  dx / len;

		for (int j = 0; j < 2; ++j)
		{
			float t    = (j == 0) ? 0.30f : 0.70f;
			float off  = 7.5f + (float)j * 2.5f;
			float side = (((i + j) % 2) == 0) ? 1.0f : -1.0f;

			float cx = a.x + dx * t + px * off * side;
			float cy = a.y + dy * t + py * off * side;

			ClearArea(cx, cy, 6.0f);

			WaysideAt(cx, cy, (i * 2 + j) % WAYSIDE_KIND_COUNT);
		}
	}
}

// 한 곳을 꾸민다. 종류마다 이야기가 다르게 읽혀야 한다.
void World::WaysideAt(float cx, float cy, int kind)
{
	switch (kind)
	{
	// 지붕이 내려앉은 농가. 울타리는 한쪽만 남았다.
	case WAYSIDE_FARMSTEAD:
		Add(OBJ_HOUSE, cx, cy, 0.9f, 0.9f, 96.0f, 104.0f, true);
		Add(OBJ_STUMP, cx - 4.4f, cy + 2.6f, 0.4f, 0.4f, 36.0f, 24.0f, true);
		Add(OBJ_RUBBLE, cx + 3.2f, cy + 1.8f, 0.5f, 0.4f, 44.0f, 26.0f, true);

		for (float x = cx - 4.0f; x <= cx + 1.0f; x += 1.0f)
			Add(OBJ_FENCE, x, cy + 4.4f, 0.45f, 0.35f, 30.0f, 26.0f, true);

		break;

	// 길을 알리는 돌무덤. 지나는 사람이 하나씩 얹었다.
	case WAYSIDE_CAIRN:
		Add(OBJ_ROCK, cx, cy, 0.55f, 0.5f, 56.0f, 40.0f, true);
		Add(OBJ_ROCK, cx - 1.4f, cy + 0.8f, 0.4f, 0.35f, 40.0f, 28.0f, true);
		Add(OBJ_ROCK, cx + 1.5f, cy + 0.6f, 0.35f, 0.3f, 34.0f, 24.0f, true);
		Add(OBJ_BUSH, cx + 2.8f, cy - 1.4f, 0.4f, 0.4f, 34.0f, 28.0f, true);

		break;

	// 바퀴가 빠진 수레. 짐은 그대로다 — 급히 떠났다.
	case WAYSIDE_CART:
		Add(OBJ_CRATE, cx, cy, 0.5f, 0.45f, 42.0f, 36.0f, true);
		Add(OBJ_CRATE, cx + 1.3f, cy + 0.5f, 0.4f, 0.35f, 34.0f, 30.0f, true);
		Add(OBJ_STUMP, cx - 1.6f, cy + 0.9f, 0.35f, 0.3f, 30.0f, 20.0f, true);
		Add(OBJ_ROCK,  cx - 3.0f, cy - 1.2f, 0.35f, 0.3f, 32.0f, 22.0f, true);

		break;

	// 길가 사당. 등불이 아직 켜져 있다 — 누가 돌보고 있다.
	case WAYSIDE_SHRINE:
		Add(OBJ_PILLAR,  cx, cy, 0.45f, 0.45f, 40.0f, 58.0f, true);
		Add(OBJ_LANTERN, cx + 1.6f, cy + 0.6f, 0.35f, 0.35f, 26.0f, 44.0f, true);
		Add(OBJ_ROCK,    cx - 1.8f, cy + 0.8f, 0.35f, 0.3f, 32.0f, 22.0f, true);

		break;

	// 무너진 망루. 변경을 지키던 것이 버려졌다.
	case WAYSIDE_TOWER:
		Add(OBJ_PILLAR, cx, cy, 0.6f, 0.6f, 52.0f, 76.0f, true);
		Add(OBJ_RUBBLE, cx - 2.2f, cy + 1.4f, 0.6f, 0.45f, 50.0f, 30.0f, true);
		Add(OBJ_RUBBLE, cx + 2.4f, cy + 0.8f, 0.5f, 0.4f, 44.0f, 26.0f, true);
		Add(OBJ_ROCK,   cx + 0.6f, cy - 2.6f, 0.4f, 0.35f, 38.0f, 26.0f, true);

		break;

	// 식은 모닥불 자리. 누가 밤을 났다.
	case WAYSIDE_CAMP:
		Add(OBJ_CAMPFIRE, cx, cy, 0.6f, 0.6f, 44.0f, 38.0f, true);
		Add(OBJ_STUMP, cx - 2.2f, cy + 0.6f, 0.4f, 0.4f, 34.0f, 22.0f, true);
		Add(OBJ_STUMP, cx + 2.0f, cy + 1.0f, 0.4f, 0.4f, 32.0f, 22.0f, true);
		Add(OBJ_CRATE, cx + 0.4f, cy + 2.8f, 0.35f, 0.3f, 30.0f, 26.0f, true);

		break;

	// 들판 한가운데의 우물. 농가는 사라지고 우물만 남았다.
	case WAYSIDE_WELL:
		Add(OBJ_WELL, cx, cy, 0.7f, 0.7f, 58.0f, 54.0f, true);
		Add(OBJ_BUSH, cx - 2.6f, cy + 1.2f, 0.45f, 0.4f, 36.0f, 30.0f, true);
		Add(OBJ_BUSH, cx + 2.4f, cy - 0.8f, 0.4f, 0.35f, 32.0f, 28.0f, true);

		break;

	// 작은 무덤 몇. 이름은 지워졌다.
	default:
		for (int k = 0; k < 4; ++k)
		{
			float ox = (float)(k % 2) * 2.2f - 1.1f;
			float oy = (float)(k / 2) * 2.0f - 1.0f;

			Add(OBJ_PILLAR, cx + ox, cy + oy, 0.3f, 0.3f, 22.0f, 32.0f, true);
		}

		Add(OBJ_PINE, cx - 3.6f, cy - 1.8f, 0.7f, 0.7f, 64.0f, 92.0f, true);

		break;
	}
}

void World::PlaceShore()
{
	// 비석 — 이 프로토타입의 목적지
	Add(OBJ_SIGIL, SIGIL_X, SIGIL_Y, 0.5f, 0.5f, 48.0f, 58.0f, true);

	// 어부가 두고 간 것들
	Add(OBJ_CRATE, SHORE_X - 2.4f, SHORE_Y - 2.6f, 0.4f, 0.4f,  32.0f, 28.0f, true);
	Add(OBJ_CRATE, SHORE_X + 3.2f, SHORE_Y + 2.4f, 0.4f, 0.4f,  30.0f, 26.0f, true);
	Add(OBJ_ROCK,  SHORE_X - 3.8f, SHORE_Y + 3.0f, 0.4f, 0.35f, 36.0f, 22.0f, true);
	Add(OBJ_ROCK,  SHORE_X + 4.1f, SHORE_Y - 1.9f, 0.4f, 0.35f, 32.0f, 20.0f, true);

	// 얕은 물 가장자리의 갈대 — 통행은 막지 않는다
	for (int y = 0; y < MAP_H; ++y)
	for (int x = 0; x < MAP_W; ++x)
	{
		if (m_Tiles[y][x] != TILE_SHALLOW)
			continue;

		if (Rand01() > 0.14f)
			continue;

		Add(OBJ_REED, (float)x + 0.5f, (float)y + 0.5f,
		    0.0f, 0.0f, 22.0f, 36.0f, false);
	}
}

void World::PlaceForest()
{
	for (int y = 0; y < MAP_H; ++y)
	for (int x = 0; x < MAP_W; ++x)
	{
		TileType t = m_Tiles[y][x];

		if (t == TILE_WATER || t == TILE_SHALLOW || t == TILE_SAND || t == TILE_PATH)
			continue;

		if (m_NearPath[y][x])
			continue;

		float fx = (float)x + 0.5f;
		float fy = (float)y + 0.5f;

		// 마을 반경 안에는 숲을 들이지 않는다.
		bool inTown = false;

		for (int v = 0; v < VILLAGE_COUNT && !inTown; ++v)
		{
			float vx = fx - VILLAGES[v].x;
			float vy = fy - VILLAGES[v].y;

			inTown = (vx * vx + vy * vy) < (VILLAGE_RADIUS * VILLAGE_RADIUS);
		}

		if (inTown)
			continue;

		// 보스 소굴 둘레도 비운다. 가운데 6타일은 ForceSand 가 이미 맨땅이라
		// 숲이 들어오지 않지만, 그 바깥까지 나무가 차면 멀리서 소굴이 보이지
		// 않는다 — 들판에 뚫린 자리로 읽혀야 찾아갈 마음이 든다.
		{
			float lx = fx - BOSS_LAIR_X;
			float ly = fy - BOSS_LAIR_Y;

			if (lx * lx + ly * ly < 9.0f * 9.0f)
				continue;
		}

		// 가장자리로 갈수록 빽빽해지는 숲 띠
		int edge = x;
		if (y < edge)              edge = y;
		if (MAP_W - 1 - x < edge)  edge = MAP_W - 1 - x;
		if (MAP_H - 1 - y < edge)  edge = MAP_H - 1 - y;

		float density = 0.0f;
		if (edge < 14)
			density = 1.0f - (float)edge / 14.0f;

		// 안쪽에는 뭉친 군락
		float clump = SmoothNoise((float)x * 0.075f + 31.0f, (float)y * 0.075f + 17.0f);

		// 마을 둘레는 그 마을의 성격을 따른다.
		//
		// 요새는 사방이 트여 있어야 변경을 지킬 수 있고, 광산촌은 파헤쳐져
		// 나무가 남지 않았다. 성지는 반대로 죽은 숲이 마을을 둘러싼다.
		{
			float blend = 0.0f;
			int   b     = BiomeAt(fx, fy, blend);

			if (b == VS_FORT || b == VS_MINE)
				density *= 1.0f - blend * 0.92f;
			else if (b == VS_SHRINE)
				density *= 1.0f + blend * 0.75f;
			else if (b == VS_SHORE)
				density *= 1.0f - blend * 0.55f;
		}

		if (clump > 0.60f)
		{
			float c = (clump - 0.60f) * 2.4f;

			if (c > density)
				density = c;
		}

		float roll = Rand01();

		if (roll >= density * 0.80f)
		{
			// 나무가 안 서는 자리에는 가끔 덤불이나 그루터기
			if (density > 0.15f && roll > 0.94f)
			{
				if (Rand01() > 0.35f)
					Add(OBJ_BUSH, fx, fy, 0.4f, 0.4f, 34.0f + Rand01() * 12.0f, 26.0f, true);
				else
					Add(OBJ_STUMP, fx, fy, 0.38f, 0.38f, 32.0f, 20.0f, true);
			}

			continue;
		}

		float scale = 0.82f + Rand01() * 0.55f;

		// 북쪽 숲은 침엽수, 남쪽은 활엽수로 갈라 지역감을 준다.
		ObjectType kind = ((float)y < LAKE_CY - 10.0f && Rand01() > 0.35f) ? OBJ_PINE : OBJ_TREE;

		// 성지 둘레는 침엽수만 선다. 죽은 숲이 보이게.
		{
			float blend = 0.0f;

			if (BiomeAt(fx, fy, blend) == VS_SHRINE && blend > 0.2f)
				kind = OBJ_PINE;
		}

		Add(kind,
		    fx + (Rand01() - 0.5f) * 0.55f,
		    fy + (Rand01() - 0.5f) * 0.55f,
		    0.38f, 0.38f,
		    50.0f * scale, 104.0f * scale, true);
	}

	// 들판에 굴러다니는 바위
	for (int y = 0; y < MAP_H; ++y)
	for (int x = 0; x < MAP_W; ++x)
	{
		TileType t = m_Tiles[y][x];

		if (t != TILE_GRASS && t != TILE_MEADOW && t != TILE_SAND)
			continue;

		if (m_NearPath[y][x] || Rand01() > 0.006f)
			continue;

		Add(OBJ_ROCK, (float)x + 0.5f, (float)y + 0.5f,
		    0.35f, 0.3f, 34.0f, 22.0f, true);
	}
}


// ─────────────────────────────────────────────────────────────────────────
//  충돌
// ─────────────────────────────────────────────────────────────────────────

void World::BuildGrid()
{
	for (size_t i = 0; i < m_Objects.size(); ++i)
	{
		const WorldObject& o = m_Objects[i];

		if (!o.blocking)
			continue;

		// 조회 반경(최대 1타일)을 미리 얹어 셀 경계에서 놓치는 일이 없게 한다.
		const float pad = 1.0f;

		int cx0 = ClampInt((int)floorf((o.x - o.halfW - pad) / (float)GRID_CELL), 0, GRID_W - 1);
		int cx1 = ClampInt((int)floorf((o.x + o.halfW + pad) / (float)GRID_CELL), 0, GRID_W - 1);
		int cy0 = ClampInt((int)floorf((o.y - o.halfH - pad) / (float)GRID_CELL), 0, GRID_H - 1);
		int cy1 = ClampInt((int)floorf((o.y + o.halfH + pad) / (float)GRID_CELL), 0, GRID_H - 1);

		for (int cy = cy0; cy <= cy1; ++cy)
		for (int cx = cx0; cx <= cx1; ++cx)
			m_Grid[cy * GRID_W + cx].push_back((int)i);
	}
}

bool World::Blocked(float x, float y, float radius) const
{
	Prof::Add(PROF_COLLIDE_CALLS);

	if (x < radius || y < radius || x > MAP_W - radius || y > MAP_H - radius)
		return true;

	// 타일 — 깊은 물과 벽이 막는다. 얕은 물은 걸어 들어갈 수 있다.
	int x0 = (int)floorf(x - radius), x1 = (int)floorf(x + radius);
	int y0 = (int)floorf(y - radius), y1 = (int)floorf(y + radius);

	for (int ty = y0; ty <= y1; ++ty)
	for (int tx = x0; tx <= x1; ++tx)
	{
		if (!TileWalkable(Tile(tx, ty)))
			return true;
	}

	// 오브젝트 — 자기가 속한 격자 셀만 본다.
	int cx = ClampInt((int)floorf(x / (float)GRID_CELL), 0, GRID_W - 1);
	int cy = ClampInt((int)floorf(y / (float)GRID_CELL), 0, GRID_H - 1);

	const std::vector<int>& cell = m_Grid[cy * GRID_W + cx];

	Prof::Add(PROF_COLLIDE_CANDIDATES, (int)cell.size());

	for (size_t i = 0; i < cell.size(); ++i)
	{
		const WorldObject& o = m_Objects[cell[i]];

		if (fabsf(x - o.x) < o.halfW + radius &&
		    fabsf(y - o.y) < o.halfH + radius)
			return true;
	}

	return false;
}

bool World::IsOpenGround(float x, float y) const
{
	TileType t = Tile((int)floorf(x), (int)floorf(y));

	if (t != TILE_GRASS && t != TILE_MEADOW && t != TILE_FLOOR)
		return false;

	return !Blocked(x, y, 0.5f);
}


// ─────────────────────────────────────────────────────────────────────────
//  1레벨 — 랜덤 폐허
// ─────────────────────────────────────────────────────────────────────────

// 시작점에서 네 방향으로 퍼지며 닿는 칸을 표시한다.
static void FloodFill(const std::vector<unsigned char>& open, int sx, int sy,
                      std::vector<unsigned char>& out)
{
	out.assign(open.size(), 0);

	if (sx < 0 || sy < 0 || sx >= MAP_W || sy >= MAP_H)
		return;

	int start = sy * MAP_W + sx;

	if (!open[start])
		return;

	std::vector<int> stack;
	stack.reserve(2048);
	stack.push_back(start);
	out[start] = 1;

	const int dx[4] = { 1, -1, 0,  0 };
	const int dy[4] = { 0,  0, 1, -1 };

	while (!stack.empty())
	{
		int i = stack.back();
		stack.pop_back();

		int x = i % MAP_W;
		int y = i / MAP_W;

		for (int k = 0; k < 4; ++k)
		{
			int nx = x + dx[k];
			int ny = y + dy[k];

			if (nx < 0 || ny < 0 || nx >= MAP_W || ny >= MAP_H)
				continue;

			int ni = ny * MAP_W + nx;

			if (out[ni] || !open[ni])
				continue;

			out[ni] = 1;
			stack.push_back(ni);
		}
	}
}

void World::CarveRect(int x0, int y0, int x1, int y1, TileType t)
{
	if (x0 > x1) { int tmp = x0; x0 = x1; x1 = tmp; }
	if (y0 > y1) { int tmp = y0; y0 = y1; y1 = tmp; }

	for (int y = y0; y <= y1; ++y)
	for (int x = x0; x <= x1; ++x)
	{
		if (x < 1 || y < 1 || x >= MAP_W - 1 || y >= MAP_H - 1)
			continue;

		m_Tiles[y][x] = t;
	}
}

void World::CarveCorridor(int ax, int ay, int bx, int by, int half)
{
	// ㄱ자 — 가로로 먼저 가고 세로로 꺾는다.
	CarveRect(ax, ay - half, bx, ay + half, TILE_FLOOR);
	CarveRect(bx - half, ay, bx + half, by, TILE_FLOOR);

	// 복도에는 통행을 막는 물건을 놓지 않는다. m_NearPath 를 그 표식으로 쓴다.
	int lox = (ax < bx ? ax : bx) - 1;
	int hix = (ax > bx ? ax : bx) + 1;
	int loy = (ay < by ? ay : by) - 1;
	int hiy = (ay > by ? ay : by) + 1;

	for (int y = ay - half - 1; y <= ay + half + 1; ++y)
	for (int x = lox; x <= hix; ++x)
	{
		if (x >= 0 && y >= 0 && x < MAP_W && y < MAP_H)
			m_NearPath[y][x] = true;
	}

	for (int y = loy; y <= hiy; ++y)
	for (int x = bx - half - 1; x <= bx + half + 1; ++x)
	{
		if (x >= 0 && y >= 0 && x < MAP_W && y < MAP_H)
			m_NearPath[y][x] = true;
	}
}

void World::PlaceRuinObjects()
{
	for (size_t i = 0; i < m_Rooms.size(); ++i)
	{
		const Room& rm = m_Rooms[i];

		// 기둥 — 네 칸 간격의 열주. 복도로 쓰이는 줄은 비운다.
		for (int y = rm.y0 + 2; y <= rm.y1 - 2; y += 4)
		for (int x = rm.x0 + 2; x <= rm.x1 - 2; x += 4)
		{
			if (m_NearPath[y][x] || m_Tiles[y][x] != TILE_FLOOR)
				continue;

			if (Rand01() > 0.55f)
				continue;

			Add(OBJ_PILLAR, (float)x + 0.5f, (float)y + 0.5f,
			    0.45f, 0.45f, 40.0f, 92.0f, true);
		}

		// 부스러기 — 통행은 막지 않는 장식
		int rubble = 3 + (int)(Rand01() * 6.0f);

		for (int k = 0; k < rubble; ++k)
		{
			int x = rm.x0 + 1 + (int)(Rand01() * (float)(rm.x1 - rm.x0 - 1));
			int y = rm.y0 + 1 + (int)(Rand01() * (float)(rm.y1 - rm.y0 - 1));

			if (m_Tiles[y][x] != TILE_FLOOR)
				continue;

			Add(OBJ_RUBBLE, (float)x + 0.5f, (float)y + 0.5f,
			    0.0f, 0.0f, 36.0f, 18.0f, false);
		}

		// 상자 — 방마다 최대 하나
		if (Rand01() < 0.45f)
		{
			int x = rm.x0 + 1 + (int)(Rand01() * (float)(rm.x1 - rm.x0 - 1));
			int y = rm.y0 + 1 + (int)(Rand01() * (float)(rm.y1 - rm.y0 - 1));

			if (m_Tiles[y][x] == TILE_FLOOR && !m_NearPath[y][x])
			{
				Add(OBJ_CRATE, (float)x + 0.5f, (float)y + 0.5f,
				    0.4f, 0.4f, 32.0f, 28.0f, true);
			}
		}
	}
}

void World::BuildWallShell()
{
	// 바닥에 면한 벽만 실제 덩어리로 세운다. 안쪽 벽은 보이지 않으므로 만들지 않는다.
	// 벽을 오브젝트로 두면 캐릭터와 같은 목록에서 정렬되어 앞뒤가 맞는다.
	const int dx[4] = { 1, -1, 0,  0 };
	const int dy[4] = { 0,  0, 1, -1 };

	for (int y = 1; y < MAP_H - 1; ++y)
	for (int x = 1; x < MAP_W - 1; ++x)
	{
		if (m_Tiles[y][x] != TILE_WALL)
			continue;

		bool facesFloor = false;

		for (int k = 0; k < 4; ++k)
		{
			if (TileWalkable(m_Tiles[y + dy[k]][x + dx[k]]))
			{
				facesFloor = true;
				break;
			}
		}

		if (!facesFloor)
			continue;

		// 통행 판정은 타일이 이미 막고 있으므로 오브젝트는 그리기 전용이다.
		Add(OBJ_WALL, (float)x + 0.5f, (float)y + 0.5f,
		    0.0f, 0.0f, 64.0f, 54.0f, false);
	}
}

void World::RepairConnectivity()
{
	const size_t total = (size_t)MAP_W * MAP_H;

	std::vector<unsigned char> tileOpen(total, 0);

	for (int y = 0; y < MAP_H; ++y)
	for (int x = 0; x < MAP_W; ++x)
		tileOpen[(size_t)y * MAP_W + x] = TileWalkable(m_Tiles[y][x]) ? 1 : 0;

	int sx = (int)m_SpawnX;
	int sy = (int)m_SpawnY;

	// ── 1) 타일만 보고 닿는 범위 ──
	// 구조적으로 끊긴 칸은 벽으로 메운다. 갈 수 없는 방은 없느니만 못하다.
	std::vector<unsigned char> reach;
	FloodFill(tileOpen, sx, sy, reach);

	for (int y = 0; y < MAP_H; ++y)
	for (int x = 0; x < MAP_W; ++x)
	{
		size_t i = (size_t)y * MAP_W + x;

		if (tileOpen[i] && !reach[i])
		{
			m_Tiles[y][x] = TILE_WALL;
			tileOpen[i]   = 0;
		}
	}

	// ── 2) 오브젝트까지 포함해 다시 확인 ──
	for (int pass = 0; pass < 4; ++pass)
	{
		BuildGrid();

		std::vector<unsigned char> open(total, 0);

		for (int y = 0; y < MAP_H; ++y)
		for (int x = 0; x < MAP_W; ++x)
		{
			size_t i = (size_t)y * MAP_W + x;

			if (!tileOpen[i])
				continue;

			open[i] = Blocked((float)x + 0.5f, (float)y + 0.5f, 0.30f) ? 0 : 1;
		}

		std::vector<unsigned char> got;
		FloodFill(open, sx, sy, got);

		// 열려 있는데 닿지 못한 칸 = 오브젝트가 길을 막았다.
		std::vector<unsigned char> orphan(total, 0);
		bool anyOrphan = false;

		for (size_t i = 0; i < total; ++i)
		{
			if (open[i] && !got[i])
			{
				orphan[i] = 1;
				anyOrphan = true;
			}
		}

		if (!anyOrphan)
			break;

		// 고립된 칸과 그 주변을 막고 있는 오브젝트를 걷어낸다.
		std::vector<WorldObject> kept;
		kept.reserve(m_Objects.size());

		for (size_t k = 0; k < m_Objects.size(); ++k)
		{
			const WorldObject& o = m_Objects[k];
			bool drop = false;

			if (o.blocking)
			{
				int x0 = (int)floorf(o.x - o.halfW - 1.0f);
				int x1 = (int)floorf(o.x + o.halfW + 1.0f);
				int y0 = (int)floorf(o.y - o.halfH - 1.0f);
				int y1 = (int)floorf(o.y + o.halfH + 1.0f);

				for (int y = y0; y <= y1 && !drop; ++y)
				for (int x = x0; x <= x1 && !drop; ++x)
				{
					if (x < 0 || y < 0 || x >= MAP_W || y >= MAP_H)
						continue;

					if (orphan[(size_t)y * MAP_W + x])
						drop = true;
				}
			}

			if (!drop)
				kept.push_back(o);
		}

		if (kept.size() == m_Objects.size())
		{
			// 지울 오브젝트가 없는데도 닿지 않는다면 그 구역 자체를 없앤다.
			for (int y = 0; y < MAP_H; ++y)
			for (int x = 0; x < MAP_W; ++x)
			{
				size_t i = (size_t)y * MAP_W + x;

				if (orphan[i])
				{
					m_Tiles[y][x] = TILE_WALL;
					tileOpen[i]   = 0;
				}
			}
		}
		else
		{
			m_Objects.swap(kept);
		}
	}
}

void World::GenerateRuin(unsigned int seed)
{
	m_Kind = LEVEL_RUIN;
	m_Rng  = (seed != 0u) ? seed : 1u;

	m_Objects.clear();
	m_Rooms.clear();

	for (int i = 0; i < GRID_W * GRID_H; ++i)
		m_Grid[i].clear();

	// ── 1) 전부 벽으로 채운다 ──
	for (int y = 0; y < MAP_H; ++y)
	for (int x = 0; x < MAP_W; ++x)
	{
		m_Tiles[y][x]     = TILE_WALL;
		m_Variation[y][x] = Hash01(x, y);
		m_NearPath[y][x]  = false;
	}

	// ── 2) 겹치지 않게 방을 파낸다 ──
	const int ROOM_TARGET = 15;

	for (int attempt = 0; attempt < 900 && (int)m_Rooms.size() < ROOM_TARGET; ++attempt)
	{
		int w = 8 + (int)(Rand01() * 11.0f);
		int h = 8 + (int)(Rand01() * 11.0f);
		int x = 3 + (int)(Rand01() * (float)(MAP_W - w - 7));
		int y = 3 + (int)(Rand01() * (float)(MAP_H - h - 7));

		Room r;
		r.x0 = x;
		r.y0 = y;
		r.x1 = x + w;
		r.y1 = y + h;

		bool clash = false;

		for (size_t i = 0; i < m_Rooms.size(); ++i)
		{
			const Room& o = m_Rooms[i];

			if (r.x0 <= o.x1 + 3 && r.x1 + 3 >= o.x0 &&
			    r.y0 <= o.y1 + 3 && r.y1 + 3 >= o.y0)
			{
				clash = true;
				break;
			}
		}

		if (clash)
			continue;

		CarveRect(r.x0, r.y0, r.x1, r.y1, TILE_FLOOR);
		m_Rooms.push_back(r);
	}

	// ── 3) 방을 차례로 잇는다 ──
	// 연결성은 여기서 구조적으로 보장된다. 뒤의 검증은 오브젝트가
	// 길을 막는 경우를 잡기 위한 안전망이다.
	for (size_t i = 1; i < m_Rooms.size(); ++i)
	{
		CarveCorridor((int)m_Rooms[i - 1].CenterX(), (int)m_Rooms[i - 1].CenterY(),
		              (int)m_Rooms[i].CenterX(),     (int)m_Rooms[i].CenterY(), 1);
	}

	// ── 4) 여분 통로 — 막다른 길만 있으면 답답하다 ──
	if (m_Rooms.size() >= 3)
	{
		for (int k = 0; k < 4; ++k)
		{
			int a = (int)(Rand01() * (float)m_Rooms.size());
			int b = (int)(Rand01() * (float)m_Rooms.size());

			if (a >= (int)m_Rooms.size()) a = 0;
			if (b >= (int)m_Rooms.size()) b = 0;
			if (a == b)                   continue;

			CarveCorridor((int)m_Rooms[a].CenterX(), (int)m_Rooms[a].CenterY(),
			              (int)m_Rooms[b].CenterX(), (int)m_Rooms[b].CenterY(), 1);
		}
	}

	// ── 5) 시작점 — 첫 방 한가운데 ──
	if (!m_Rooms.empty())
	{
		m_SpawnX = m_Rooms[0].CenterX();
		m_SpawnY = m_Rooms[0].CenterY();
	}
	else
	{
		m_SpawnX = (float)(MAP_W / 2);
		m_SpawnY = (float)(MAP_H / 2);
	}

	// ── 5-1) 올라가는 자리 ──
	//
	// 내려온 곳으로 다시 올라간다. 표시가 없으면 넓은 폐허에서 어디로 나가야
	// 할지 알 수 없다 — 전에는 개발용 키 말고 나갈 방법이 아예 없었다.
	//
	// 밟고 설 수 있어야 하므로 시작점 자체는 비워 두고, 둘레만 꾸민다.
	Add(OBJ_RUBBLE, m_SpawnX - 1.8f, m_SpawnY - 1.6f, 0.5f, 0.4f, 42.0f, 26.0f, true);
	Add(OBJ_RUBBLE, m_SpawnX + 1.9f, m_SpawnY - 1.5f, 0.5f, 0.4f, 40.0f, 24.0f, true);
	Add(OBJ_LANTERN, m_SpawnX, m_SpawnY - 2.4f, 0.35f, 0.35f, 26.0f, 44.0f, true);

	// ── 6) 물웅덩이 — 방 구석에만 둔다. 가운데를 막으면 길이 끊긴다. ──
	for (size_t i = 2; i < m_Rooms.size(); ++i)
	{
		if (Rand01() > 0.40f)
			continue;

		const Room& rm = m_Rooms[i];

		int cx = rm.x0 + 3;
		int cy = rm.y0 + 3;
		int rr = 2;

		for (int y = cy - rr; y <= cy + rr; ++y)
		for (int x = cx - rr; x <= cx + rr; ++x)
		{
			if (x <= rm.x0 || y <= rm.y0 || x >= rm.x1 || y >= rm.y1)
				continue;

			if (m_NearPath[y][x])
				continue;

			int ddx = x - cx;
			int ddy = y - cy;
			int d2  = ddx * ddx + ddy * ddy;

			if (d2 <= rr * rr - 2)       m_Tiles[y][x] = TILE_WATER;
			else if (d2 <= rr * rr + 1)  m_Tiles[y][x] = TILE_SHALLOW;
		}
	}

	// ── 7) 배치와 검증 ──
	PlaceRuinObjects();
	RepairConnectivity();

	// 벽 껍데기는 지형이 확정된 뒤에 세운다. 통행은 타일이 막으므로
	// 이 오브젝트들은 그리기 전용이고 연결성에 영향을 주지 않는다.
	BuildWallShell();
	BuildGrid();
}
