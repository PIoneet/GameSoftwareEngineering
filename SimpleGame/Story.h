#pragma once

// 공포도를 마을마다 따로 들기 때문에 마을 수가 필요하다.
#include "World.h"

// docs/STORY.md 의 데이터 정의를 코드로 옮긴 것.
//
// 규칙(STORY.md §0-2): 여기 있는 ID 는 문서와 이름이 같아야 한다.
// 새 ID 가 필요하면 문서를 먼저 고치고 여기로 옮긴다.
//
// 이 파일은 "무엇이 존재하는가" 만 담는다. 판단은 Actors.cpp 가 하고,
// 월드 상태는 HiddenState 가 들고 있다.

// ── 세력 (§2-2) ──
enum FactionId
{
	FC_NONE,
	FC_PARTY,
	FC_CHOIR,      // 심연의 성가대 — 깨워서 기억하라
	FC_SILENCE,    // 침묵의 수도회 — 기억하는 자를 없애라
	FC_BANDIT,     // 까마귀발 산적단 — 교리 없음
	FC_MONSTER
};

// ── 보호 등급 (§2-5) ──
enum ProtectionTier
{
	TIER_T0,   // 불사
	TIER_T1,   // 동료 — 기절만
	TIER_T2,   // 핵심 NPC — 죽으면 역할 대체
	TIER_T3    // 일반 — 자유롭게 죽는다
};

// ── NPC 원형 (§2-5-1) ──
enum NpcArchetype
{
	AT_VILLAGER,
	AT_FARMER,
	AT_MERCHANT,
	AT_SMITH,
	AT_CLERIC,
	AT_SAINT,
	AT_VIGILANTE,
	AT_BANDIT,
	AT_CULTIST,
	AT_SOLDIER,
	AT_HERBWIFE,
	AT_SCHOLAR,

	AT_COUNT
};

// ── 행동 상태 (§14-2) ──
// 일상 → 경계 → 적대 → 공격 → (도주 | 사망)
enum AgentState
{
	AG_CALM,
	AG_ALERT,
	AG_HOSTILE,
	AG_ATTACK,
	AG_FLEE
};

// ── 개인 성향 (§13-2 `HV_TRAIT`) ──
// 각 0~1. 새 게임마다 시드로 뽑는다. 어떤 UI 에도 수치로 보이지 않는다.
struct Traits
{
	float faith;        // 신앙심
	float fear;         // 겁
	float aggression;   // 공격성
	float loyalty;      // 충성
};

// 원형이 정하는 기본값. 개체차는 시드가 만든다.
struct ArchetypeDef
{
	const wchar_t* label;
	int   faction;

	// 성향 중앙값. 실제 값은 여기서 ±0.25 만큼 흩어진다.
	float faith, fear, aggression, loyalty;

	float motive;    // 남을 해칠 동기 기본값 (§14-7). 0 이면 결코 해치지 않는다.
	float wander;    // 배회 반경 (타일)
	float sight;     // 위협을 알아채는 거리 (타일)
	bool  armed;     // 무기를 들고 있는가
	int   hp;
};

// 이름이 NpcActor::Archetype() 멤버와 겹치면 멤버 함수 안에서 전역이 가려진다.
// (클래스 범위에서 조회가 멈춘다.) 그래서 이름을 달리 둔다.
const ArchetypeDef& ArchetypeInfo(int at);

// ── 인식 판정 (§1-1) ──
//
// 지워진 자를 볼 수 있는가. 렌더링은 항상 주인공 시점이므로 그리기에는 쓰지 않는다.
// 대화 대상 / AI 타깃 / 이름 표시 / 사망 파급 네 곳에서만 쓴다.
inline bool CanPerceive(bool observerTuned, bool observerAnchor, bool targetErased)
{
	if (!targetErased)   return true;
	if (!observerTuned)  return true;   // 외지인은 물들지 않았다
	if (observerAnchor)  return true;   // 기억의 끈

	return false;
}

// ── 숨은 변수 (§13) ──
//
// 플레이어는 이 수치의 존재도 모른다. UI 에 절대 내보내지 않는다.
// 신호(§13-3)로만 드러난다 — 문이 닫히고, 순찰이 늘고, 몬스터가 많아진다.
struct HiddenState
{
	// HV_FEAR 는 마을마다 따로 선다.
	//
	// 모르는 일은 무섭지 않다. 건너 마을에서 사람이 죽어도 소문이 닿기 전에는
	// 여기 공포도가 오르지 않는다 — 그래서 소문을 나르는 NPC 가 의미를 갖는다.
	int fear[VILLAGE_COUNT] = { 10, 10, 10, 10, 10 };

	int choir = 20;   // HV_CHOIR 교단 세력  0~100
	int stir  =  5;   // HV_STIR  뒤척임     0~100

	int FearAt(int v) const
	{
		return (v >= 0 && v < VILLAGE_COUNT) ? fear[v] : 0;
	}

	int FearMax() const
	{
		int m = 0;

		for (int i = 0; i < VILLAGE_COUNT; ++i)
			if (fear[i] > m) m = fear[i];

		return m;
	}

	int FearAvg() const
	{
		int sum = 0;

		for (int i = 0; i < VILLAGE_COUNT; ++i)
			sum += fear[i];

		return sum / VILLAGE_COUNT;
	}

	// 임계 효과 (§13-2). 한 마을이라도 넘으면 그 효과가 돈다.
	bool VigilanteActive() const { return FearMax() >= 60; }
	bool ChoirKilling()    const { return choir    >= 70; }
	bool MonstersRising()  const { return stir     >= 30; }
};


// ── 사건 기록 (§14-5 사망의 파급) ──
//
// 죽음은 0.8초 뒤 Scene::Reap 이 시신째 지운다. 아무 기록도 남기지 않으면
// 모니터에서는 인원수가 하나 줄 뿐이라, 누가 왜 죽었는지 알 길이 없다.
//
// 사건에는 **그 시점의 월드 상태를 같이 박아 둔다.** "갈퀴가 호드를 죽였다" 만으로는
// 마을이 어떻게 됐는지 모른다. 공포도가 54 에서 62 로 뛴 걸 같이 봐야 사건이 된다.

enum EventKind
{
	EV_KILL,          // NPC 가 NPC 를 죽였다
	EV_PLAYER_KILL,   // 플레이어가 적을 죽였다
	EV_MURDER,        // 플레이어가 적대하지 않는 자를 죽였다 — 살인
	EV_PLAYER_DOWN,   // 플레이어가 쓰러졌다
	EV_THRESHOLD      // 숨은 변수가 임계를 넘었다 — 마을의 상태가 바뀐 순간
};

struct WorldEvent
{
	// 소문은 이 번호로 오간다. 고리 버퍼라 인덱스는 밀리므로 따로 센다.
	unsigned int id;

	float t;
	int   kind;

	// 이 사건을 알게 된 마을의 공포도가 얼마나 오르는가.
	int   weight;

	wchar_t actor[28];
	wchar_t target[28];

	// 장소는 좌표로만 남긴다. 어느 지역인지 이름 붙이는 건 보여 주는 쪽의 일이다.
	float x, y;

	int fear, choir, stir;
};

namespace EventLog
{
	void Clear();

	void Push(float t, int kind, int weight, const wchar_t* actor, const wchar_t* target,
	          float x, float y, const HiddenState& h);

	// 0 이 가장 최근.
	int               Count();
	const WorldEvent& At(int i);

	// 지금까지 발행된 마지막 번호. 새 사건만 골라 처리할 때 쓴다.
	unsigned int LastId();
}

// 세력 적대 (§14-3). 같은 편끼리는 싸우지 않는다.
bool FactionHostile(int a, int b);
