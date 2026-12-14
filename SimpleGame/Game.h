#pragma once

#include <vector>

#include "World.h"
#include "Model.h"
#include "Stats.h"
#include "Scene.h"
#include "Actors.h"
#include "MeshLib.h"

class Renderer;

// 캐릭터 충돌 반경 (타일)
const float BODY_RADIUS = 0.30f;

// 튜토리얼 의뢰 "호수 보고서" 의 진행 단계
enum QuestStage
{
	QS_NOT_STARTED,
	QS_ASK_VILLAGERS,
	QS_GO_TO_SHORE,
	QS_RETURN,
	QS_DONE
};

// 분위기 입자. 액터로 만들 만큼 무겁지 않아 한 배열로 굴린다.
struct Mote
{
	float x, y, z;
	float vx, vy, vz;
	float life, maxLife;
	int   kind;           // 0 = 반딧불, 1 = 호수 쪽 재, 2 = 모닥불 불티
};

// 바닥을 밝히는 광원. 그리기 전용이라 액터가 아니다.
struct LightSource
{
	float x, y;
	float r, g, b;
	float radius;
	float intensity;
	bool  flicker;
};

// 게임 전체를 묶는다.
//
// 화면에 놓이는 것은 전부 Scene 안의 액터다. Game 에는 그 위에 얹히는 것들만
// 남는다 — 퀘스트 진행, 대화, 능력치, 카메라, UI.
// 데리고 다닐 수 있는 동료 수.
//
// 넷이면 화면에서 서로 가리지 않고, 좁은 폐허 복도에서도 길이 막히지 않는다.
// Level1 의 HUD 도 읽으므로 헤더에 둔다.
const int PARTY_MAX = 4;

class Game
{
public:
	void Init(Renderer* renderer, int windowW, int windowH);
	void Resize(int windowW, int windowH);
	void Update(float dt);
	void Render();

private:
	// ── 씬 구성 ──
	void BuildVillageScene();
	void SpawnPropsFromWorld();
	void SpawnVillagers();
	void SpawnHubVillagers();
	void SpawnVillage(int index, int& nameCursor);
	void SpawnBandits();
	void SpawnVillageMonsters();
	bool SpawnOneMonster(unsigned int& rng, float awayX, float awayY, float awayDist);
	int  MonsterTarget() const;
	void MaintainMonsters(int aliveNow);

	// 세계 유지 — 사냥·습격으로 빈 자리를 채운다.
	//
	// 모니터와 떼어 놓았다. 예전에는 PushMonitorSnapshot 안에서 보충을 불렀는데,
	// 그 함수는 Monitor::Running() 이 아니면 바로 돌아간다. 포트가 막혀 모니터가
	// 서지 못하면 세계가 보충을 멈췄다 — 세계는 보는 사람과 무관해야 한다.
	void MaintainWorld(float dt);

	// 하루의 어디쯤인가 — 0 이 아침, 0.5 가 한낮을 지난 저녁 무렵.
	float DayPhase() const;

	// 밤의 정도. 0 이 낮, 1 이 한밤. 해가 지고 뜨는 동안은 그 사이 값이다.
	//
	// 참/거짓이 아니라 비율로 두는 이유는 화면이 서서히 어두워져야 하기
	// 때문이다. AI 가 보는 ctx.night 는 이 값을 반으로 잘라 쓴다.
	float Nightness() const;

	// 가장 많이 빈 마을에 이주민 한 명을 들인다.
	void SettleOneVillager(const int* aliveByVillage);

	// 지형 스냅샷 — 레벨이 바뀔 때만 만든다. /map.json 으로 나간다.
	void PushMapSnapshot();

	// 지형이 바뀔 때마다 오른다. 브라우저가 이걸 보고 다시 받아 간다.
	int m_MapStamp = 0;

	// 지금 따라다니는 동료 수.
	int PartySize() const;

	// 파티의 n 번째. 파티는 목록이 아니라 씬을 훑어 센다 — PartySize 와 같은 차례다.
	NpcActor* PartyMember(int index) const;

	// 둘레의 짐승을 본 것으로 적는다. 죽이지 않아도 보면 적힌다.
	void NoteNearbyCreatures();
	void RenderBestiary();

	// Toast 는 포인터만 보관하므로, 만들어 넘기는 글은 여기 담아 둔다 —
	// 지역 버퍼를 넘기면 그리는 시점에 이미 사라져 있다.
	wchar_t m_ToastBuf[96];
	void SpawnWildlife();

	// 거점 앞마당인지 — 몬스터 배치에서 걸러 낸다.
	bool NearOutpost(float x, float y, float radius) const;

	// 모니터로 내보낼 상태를 JSON 으로 말아 넘긴다.
	void PushMonitorSnapshot();
	void BuildLights();

	UpdateContext MakeUpdateContext();
	RenderContext MakeRenderContext(float ox, float oy);

	// ── 갱신 ──
	void UpdateInteraction();
	void UpdateMotes(float dt);
	void CollectPickups();

	// ── 대화 / 퀘스트 ──
	void StartDialogue(int setIndex, NpcActor* npc);
	void AdvanceDialogue();
	void OnDialogueFinished(int setIndex);
	int  DialogueSetForNpc(const NpcActor* npc) const;
	int  DialogueSetForSigil() const;
	void Toast(const wchar_t* text);

	// ── 렌더 ──
	void RenderGroundGlow(float ox, float oy);
	void RenderMotes(float ox, float oy);
	void RenderUI();
	void RenderDialogueBox();
	void RenderJournal();
	void RenderTitleCard();
	void RenderEndCard();
	void Panel(float x, float y, float w, float h, float a);

	// 막히지 않은 가까운 자리를 찾는다 (NPC 초기 배치 안전장치)
	bool FindFreeSpot(float& x, float& y, float radius) const;

	// ── 1레벨 (Level1.cpp) ──
	void EnterRuin(unsigned int seed);
	void ReturnToVillage();
	void SpawnRuinMonsters();
	void UpdateRuinInput();
	void RenderRuinUI();

	Renderer*    m_R = 0;
	World        m_World;

	// 숨은 월드 상태 (STORY.md §13). UI 에 수치로 내보내지 않는다 —
	// 플레이어는 몬스터 수와 사람들의 태도로만 눈치챈다.
	HiddenState  m_Hidden;

	// 스냅샷 주기. 매 프레임 1만 액터를 훑으면 재는 쪽이 더 비싸진다.
	float m_MonitorTimer  = 0.0f;
	float m_FearDecay     = 12.0f;
	float m_MaintainTimer = 0.0f;

	// 하루가 흐른 시간(초). DAY_LENGTH 를 넘으면 처음으로 돌아간다.
	float m_DayTime = 0.0f;
	float m_SettleTimer   = 20.0f;

	// 이주민에게 줄 다음 이름. 마을 생성 때 쓴 자리를 이어받는다.
	int m_NameCursor = 0;

	// 리젠용 난수. 프레임마다 이어서 써야 같은 자리만 고르지 않는다.
	unsigned int m_RespawnRng = 0x7E57u;

	// ── 소문 (§14-6) ──
	//
	// 마을이 아는 사건 번호. 사람이 들고 들어와야 여기 쌓인다.
	// 공포도는 "들어온 순간" 한 번만 오른다 — 같은 이야기를 두 번 듣는다고
	// 두 배로 무섭지는 않다.
	static const int KNOWN_CAP = 24;

	unsigned int m_VillageKnown[VILLAGE_COUNT][KNOWN_CAP] = {};
	int          m_VillageKnownHead[VILLAGE_COUNT] = {};

	// 여기까지 퍼뜨렸다. 새 사건만 골라 목격자를 찾는다.
	unsigned int m_LastEventId = 0;

	bool VillageKnows(int v, unsigned int id) const;
	void VillageLearn(int v, unsigned int id, int weight);
	void SpreadRumors();

	// 임계를 넘는 "순간"을 잡으려면 직전 상태를 들고 있어야 한다.
	bool m_WasVigilante      = false;
	bool m_WasChoirKilling   = false;
	bool m_WasMonstersRising = false;

	// 추이 — 사건 하나하나보다 "마을이 어느 쪽으로 가고 있는가"가 더 중요하다.
	struct Sample
	{
		float t;
		int   fear, choir, stir;
		int   npcAlive, monsterAlive;
	};

	std::vector<Sample> m_History;
	ModelLibrary m_Models;
	MeshLibrary  m_Meshes;
	Scene        m_Scene;

	// 자주 들여다봐야 하는 액터는 따로 붙들어 둔다.
	// 소유는 어디까지나 Scene 이다.
	PlayerActor* m_Player = 0;
	PropActor*   m_Sigil  = 0;

	int   m_WinW = 1280;
	int   m_WinH = 720;
	float m_Time = 0.0f;

	std::vector<Mote>        m_Motes;
	std::vector<LightSource> m_Lights;
	std::vector<Actor*>      m_Query;   // 질의 결과 재사용 버퍼

	float m_CamX = 0.0f;
	float m_CamY = 0.0f;
	bool  m_CamReady = false;

	// ── 퀘스트 ──
	QuestStage m_Stage = QS_NOT_STARTED;
	int   m_WitnessCount = 0;
	bool  m_HasCoin = false;

	// ── 대화 ──
	bool      m_DialogueOpen = false;
	int       m_DialogueSet  = -1;
	int       m_DialogueLine = 0;
	NpcActor* m_TalkingNpc   = 0;

	NpcActor* m_FocusNpc   = 0;
	bool      m_FocusSigil = false;

	// 폐허 입구 앞에 서 있는가. 그러면 E 가 내려가는 데 쓰인다.
	bool      m_FocusEntry = false;

	// ── 베스티어리 ──
	//
	// 본 종을 적어 둔다. 몬스터를 스탯 덩어리가 아니라 생태와 공략법을 가진
	// 것으로 다룬다는 설계(CLAUDE.md 3절)를 화면에 내놓는 자리다.
	bool              m_BestiaryOpen = false;

	// ── 상점 ──
	//
	// 대장장이 앞에서 G. 멀어지면 닫힌다.
	bool      m_ShopOpen  = false;
	NpcActor* m_ShopSmith = 0;   // 소유하지 않는다

	// 가까이 있는 중간 보스를 찾는다. 화면 위 체력바에 쓴다.
	MonsterActor* NearbyBoss() const;

	// 들판의 보스를 소굴에 앉힌다. 잡히면 한참 뒤에 다시 선다 —
	// 오픈월드에서 한 번 잡으면 영영 비는 자리가 되면 안 된다.
	void SpawnLairBoss();
	void MaintainLairBoss(float dt);

	// 소굴의 보스가 살아 있는가. **씬을 보고 추론하지 않고 따로 들고 있는다** —
	// 마을 씬은 폐허를 드나들 때마다 통째로 다시 서므로, 씬에 없다는 것이
	// "죽었다" 를 뜻하지 않는다.
	bool  m_LairBossAlive = true;
	float m_LairRespawn   = 0.0f;

	void UpdateShopInput();
	void RenderShop();
	std::vector<char> m_SeenCreature;

	// 폐허에서 올라올 때 입구 앞에 선다. 마을 광장으로 되돌리면 걸어온 길이
	// 없던 일이 된다.
	bool      m_ReturnToEntry = false;

	// ── 연출 ──
	bool  m_JournalOpen = false;
	float m_TitleTimer  = 5.5f;
	float m_EndTimer    = -1.0f;
	float m_ToastTimer  = 0.0f;
	const wchar_t* m_ToastText = 0;
	float m_Dread = 0.0f;

	// ── 1레벨 ──
	LevelKind   m_Level = LEVEL_VILLAGE;
	PlayerStats m_Stats;

	bool  m_StatsOpen    = false;
	float m_LevelUpTimer = 0.0f;
	int   m_Killed       = 0;
	float m_RuinIntro    = 0.0f;
	unsigned int m_RuinSeed = 0;
};
