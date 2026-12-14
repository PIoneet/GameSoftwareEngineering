#pragma once

#include "Actor.h"
#include "World.h"
#include "Story.h"
#include "Skin.h"

// 구체 액터들.
//
// 마을과 폐허의 모든 배치물이 여기서 갈라진다. 공통 뼈대(위치·계층·정렬·컬링)는
// Actor 가 들고, 각자는 "무엇을 그리고 어떻게 움직이는가"만 채운다.

struct PersonLook;

// 외형 팔레트를 꺼낸다. 인덱스 14 가 플레이어다.
const PersonLook& LookAt(int index);


// ─────────────────────────────────────────────────────────────────────────
//  정적 배치물 — 나무, 집, 벽, 기둥, 상자 …
// ─────────────────────────────────────────────────────────────────────────

class PropActor : public Actor
{
public:
	explicit PropActor(const WorldObject& obj);

	int  Kind() const { return ACTOR_PROP; }
	void Render(const RenderContext& ctx) const;

	const WorldObject& Object() const { return m_Obj; }

	// 비석처럼 진행 상태에 따라 연출이 달라지는 프롭을 위한 창구
	bool sigilTaken     = false;
	bool sigilHighlight = false;

private:
	WorldObject m_Obj;
};


// ─────────────────────────────────────────────────────────────────────────
//  걷는 것들의 공통 뼈대
// ─────────────────────────────────────────────────────────────────────────

class CharacterActor : public Actor
{
public:
	// 월드에서 바라보는 방향(라디안). 2D 스프라이트는 좌우만 쓰지만
	// 3D 메시는 실제 각도가 있어야 돌아선다.
	float Heading() const { return m_Heading; }

	float WalkPhase()  const { return m_WalkPhase; }
	float WalkAmount() const { return m_WalkAmount; }
	float Seed()       const { return m_Seed; }

	void SetSeed(float s) { m_Seed = s; }

	// 어느 프리셋/종으로 그려지고 있는가. 베스티어리가 이걸로 본 종을 기록한다.
	int LookIndex() const { return m_LookIndex; }

protected:
	// 축을 나눠 밀어야 벽을 따라 미끄러진다. 실제로 움직였으면 true.
	bool MoveWithCollision(const World& world, float dx, float dy, float radius);

	// 화면 기준 진행 방향으로 좌우를 정한다.
	void FaceByMovement(float dx, float dy);

	void StepAnim(float dt, bool moving, float cycleSpeed = 9.0f);

	float m_WalkPhase  = 0.0f;
	float m_WalkAmount = 0.0f;
	float m_Seed       = 0.0f;
	float m_Heading    = 0.0f;

	// ── 스킨 메시 (Resource 팩) ──
	//
	// 포즈는 **보이는 액터만** 만든다. 그래서 Render 안에서 샘플링하고,
	// Render 가 const 라 mutable 로 둔다. 액터 1 만 개 × 본 29~34 개를 매
	// 프레임 돌리면 비싸지만, 화면에 드는 건 보통 스무 명 안팎이다.
	//
	// 사람도 짐승도 같은 상태를 쓴다 — 어느 모델의 포즈인지는 파생 클래스가
	// 안다(사람은 Humanoid, 짐승은 과별 모델).
	mutable SkinnedPose m_Pose;
	mutable bool        m_PoseReady = false;

	mutable int m_LookIndex = -1;   // 프리셋 번호 — 처음 그릴 때 정해진다

	int   m_Clip     = -1;          // 지금 재생 중인 클립
	float m_AnimTime = 0.0f;

	// 전환 — 클립이 바뀌면 이전 자세를 짧게 겹쳐 녹인다.
	// m_Blend 가 1 이면 전환이 끝난 상태다.
	int   m_PrevClip = -1;
	float m_PrevTime = 0.0f;
	float m_Blend    = 1.0f;
};


// ─────────────────────────────────────────────────────────────────────────
//  플레이어
// ─────────────────────────────────────────────────────────────────────────

class PlayerActor : public CharacterActor
{
public:
	PlayerActor();

	int  Kind() const { return ACTOR_PLAYER; }
	void Update(float dt, const UpdateContext& ctx);
	void Render(const RenderContext& ctx) const;

	// 몬스터와 적대 NPC 가 부른다. 체력이 0 이 되면 입구에서 다시 선다.
	void Hurt(int amount, const UpdateContext& ctx, const wchar_t* attacker);

	float HurtFlash() const { return m_HurtFlash; }

	// 방금 쏜 상대. 동료가 이걸 읽고 같은 적을 노린다.
	//
	// 액터를 가리키므로 ForgetActor 를 재정의한다 (CLAUDE.md 4-5).
	Actor* Target() const { return m_Target; }

	void ForgetActor(const Actor* gone);

	bool combatEnabled = false;   // 폐허에서만 공격이 열린다

	// 적대하지 않는 자를 벤 순간 참이 된다.
	// 마을이 플레이어를 적으로 보기 시작한다 — 자경단이 쫓고 주민은 달아난다.
	bool outlaw = false;
	bool frozen        = false;   // 대화창이 떠 있으면 멈춘다

	// 죽어서 입구로 돌아갔음을 알리는 일회성 신호.
	// 세우는 쪽과 지우는 쪽이 다르다 — Game 이 읽고 직접 내린다.
	// 액터 자신이 매 프레임 초기화하면, 몬스터가 먼저 갱신된 프레임에서
	// 신호가 읽히기 전에 지워진다.
	bool respawned = false;

	// 이 레벨에서 쓰러뜨린 수. 액터가 새로 만들어질 때마다 0 에서 시작한다.
	int kills = 0;

private:
	// 활을 당기기 시작한다. 화살은 다 당긴 뒤(LandHit) 나간다.
	void DoAttack();
	void LandHit(const UpdateContext& ctx);

	// 사거리 안에서 겨눌 상대. anyone 이면 적대를 묻지 않는다(살인).
	Actor* PickTarget(const UpdateContext& ctx, bool anyone) const;

	float m_AttackCd   = 0.0f;
	float m_AttackAnim = -1.0f;   // 0~1 진행. 음수면 공격 중이 아님.
	float m_HurtFlash  = 0.0f;

	// 타격은 날이 닿는 순간에 들어간다. 누른 순간이 아니다.
	//
	// Shift 는 **누를 때** 읽어 둔다. 닿을 때 다시 읽으면 그 사이에 손을
	// 떼었는지에 따라 주민을 베거나 안 베게 되어, 두 손을 쓰게 한 뜻이 깨진다.
	bool m_HitPending = false;
	bool m_Rampage    = false;

	// 당기기 시작할 때 겨눈 자리를 **좌표로** 베껴 둔다. 포인터를 들면
	// 당기는 사이에 상대가 죽을 수 있다 — 화살은 겨눈 곳으로 날아간다.
	float m_AimX = 0.0f;
	float m_AimY = 0.0f;

	// 소유하지 않는다. 동료에게 "이놈을 쳐라" 고 알려 주는 용도뿐이다.
	Actor* m_Target = 0;
};


// ─────────────────────────────────────────────────────────────────────────
//  마을 사람
// ─────────────────────────────────────────────────────────────────────────

class NpcActor : public CharacterActor
{
public:
	NpcActor(const wchar_t* name, int dialogueSet, int witnessId, int look, float wander);

	int  Kind() const { return ACTOR_NPC; }
	void Update(float dt, const UpdateContext& ctx);
	void Render(const RenderContext& ctx) const;
	void ForgetActor(const Actor* gone);

	const wchar_t* Name()        const { return m_Name; }
	int            DialogueSet() const { return m_DialogueSet; }
	int            WitnessId()   const { return m_WitnessId; }

	void SetHome(float hx, float hy);

	// 원형과 시드로 성향·소속·체력을 한 번에 세운다 (STORY.md §2-5-1).
	void SetupFrom(int archetype, unsigned int seed);

	// ── 동료 ──
	//
	// 파티에 들면 세력이 FC_PARTY 가 된다. 그래야 양방향이 맞는다 — 산적은
	// 동료를 적으로 보고, 주민은 그대로 이웃으로 보고, 플레이어의 화살은
	// 같은 편이라 지나친다.
	//
	// 원래 세력과 동기는 되돌릴 수 있게 보관한다. 주민은 동기가 0 이라
	// 그대로 두면 적을 만나도 손을 들지 않는다.
	void JoinParty(unsigned int seed);
	void LeaveParty();

	bool InParty() const { return m_InParty; }
	bool Ranged()  const { return m_Ranged; }

	// ── 주머니와 무기 ──
	//
	// 주머니는 **죽을 때 굴리는 수가 아니라 늘 들고 있는 값이다.** 그래야
	// 동료의 돈으로 무기를 벼릴 수 있고, 벼린 만큼 주머니가 실제로 준다.
	int  Purse()       const { return m_Purse; }
	int  WeaponLevel() const { return m_WeaponLevel; }

	// 제 돈으로 무기를 벼린다. 값을 못 치르면 false.
	bool ForgeWeapon(int cost);

	// 교단에 넘어간다 — 겉은 그대로고 속만 바뀐다 (§2-6).
	//
	// covertCultist 만 켜 봐야 아무 일도 없다. 세력이 FC_NONE 이면 수도회도
	// 적으로 보이지 않고, 원형의 동기가 0 이면 누구에게도 손을 들지 않는다.
	// 셋을 같이 바꿔야 잠입이 산다.
	void JoinCovert();

	// 피해를 입힌다. 이 일격으로 죽었으면 true.
	//
	// 죽으면 여기서 사망의 파급(§14-5)까지 처리한다 — 공포도가 오르고 사건이 기록된다.
	// 누가 죽였는지 남겨야 모니터에서 "인원이 하나 줄었다" 이상을 볼 수 있다.
	bool TakeHit(int amount, float fromX, float fromY, const UpdateContext& ctx,
	             const wchar_t* attacker, int eventKind);

	bool IsDying() const { return m_DeathTimer > 0.0f; }

	int           Archetype() const { return m_Archetype; }
	int           Faction()   const { return m_Faction; }
	int           State()     const { return m_State; }
	int           Hp()        const { return m_Hp; }
	int           MaxHp()     const { return m_MaxHp; }
	const Traits& Trait()     const { return m_Traits; }

	bool talked  = false;
	bool talking = false;   // 대화 중이면 멈춰 서서 플레이어를 본다

	// ── 세계 규칙 (STORY.md §1) ──
	// 판정에만 쓴다. 렌더링은 항상 주인공 시점이라 그리기에는 관여하지 않는다.
	bool isTuned   = true;    // R3 축제 노래에 물들었는가
	bool hasAnchor = false;   // R4 기억의 끈
	bool isErased  = false;   // R2 세상의 기억에서 지워졌는가

	// 잠입 신도 (§2-6). 드러나기 전까지는 주민과 구별되지 않는다.
	bool covertCultist = false;
	bool revealed      = false;

	int tier = TIER_T3;       // §2-5 보호 등급

	// 어느 마을 사람인가. -1 이면 돌아갈 마을이 없다 (산적).
	// 소문이 마을에 닿았는지는 "그 소문을 아는 사람이 지금 어느 마을에 있는가" 로 정해진다.
	int homeVillage = -1;

	// ── 소문 (§14-6) ──
	// 사람이 들고 다니는 것이지 공중에 퍼지는 것이 아니다. 들을 수 있는 건 세 개까지 —
	// 더 담으면 "누가 무엇을 아는가" 가 흐려져서 전파 경로가 안 보인다.
	static const int RUMOR_CAP = 3;

	unsigned int rumor[RUMOR_CAP] = { 0, 0, 0 };

	bool KnowsRumor(unsigned int id) const;

	// 휘두른 칼이 닿는 순간의 타격. Update 가 진행도를 보고 부른다.
	void LandSwing(const UpdateContext& ctx);

	// 쓰러진 자리에 남는 것. eventKind 로 누가 죽였는지 갈린다.
	void DropLoot(const UpdateContext& ctx, int eventKind);
	void LearnRumor(unsigned int id);

private:
	// §14-7 공격 발생 확률. 성인(motive 0)은 항상 0 이 나온다.
	float AttackChance(const UpdateContext& ctx, bool targetAlone, int guards) const;

	// 주변에서 해칠 만한 상대를 고른다. 매 프레임 돌리면 비싸서 간격을 둔다.
	void  Retarget(const UpdateContext& ctx);

	bool  Perceives(const NpcActor* other) const;

	const wchar_t* m_Name;

	int   m_DialogueSet;
	int   m_WitnessId;
	int   m_Look;
	float m_Wander;

	float m_HomeX   = 0.0f, m_HomeY   = 0.0f;   // 지금 머무는 자리 (습격 중엔 옮겨진다)
	float m_CampX   = 0.0f, m_CampY   = 0.0f;   // 원래 자리
	float m_TargetX = 0.0f, m_TargetY = 0.0f;
	float m_WaitTimer = 0.0f;

	// 산적만 쓴다. 야영지와 마을 쪽을 오간다.
	float m_RaidTimer = 0.0f;
	bool  m_Raiding   = false;

	// 상인만 쓴다. 마을 사이를 오가며 소문을 나른다.
	float m_TravelTimer = 0.0f;

	// ── §14 자율 행동 ──
	int    m_Archetype = AT_VILLAGER;
	int    m_Faction   = FC_NONE;
	int    m_State     = AG_CALM;
	Traits m_Traits    = { 0.5f, 0.5f, 0.2f, 0.5f };

	float m_Sight  = 5.0f;
	float m_Motive = 0.0f;
	bool  m_Armed  = false;

	int   m_Hp     = 10;
	int   m_MaxHp  = 10;

	// 소유하지 않는다. 상대가 사라지면 Scene::Reap 이 ForgetActor 로 알려 주고,
	// 그때 여기서 내려놓는다. "죽었으면 다음 판단에서 알아서 떨어진다" 고 믿으면
	// 해제된 메모리를 읽게 된다 — 실제로 그렇게 터졌다.
	Actor* m_Threat = 0;

	float m_ThinkTimer  = 0.0f;   // 다음 표적 재탐색까지
	float m_StateTimer  = 0.0f;   // 현재 상태를 유지한 시간
	float m_SwingCd     = 0.0f;
	float m_SwingAnim   = -1.0f;
	float m_HurtFlash   = 0.0f;
	float m_DeathTimer  = 0.0f;

	bool  m_HitPending  = false;   // 날이 닿을 때 들어간다

	// 무장한 쪽의 절반은 활을 든다. 활을 들면 다가가지 않고 사거리에서 쏜다.
	bool  m_InParty     = false;
	int   m_WasFaction  = 0;      // 파티에 들기 전의 세력
	float m_WasMotive   = 0.0f;
	bool  m_WasArmed    = false;

	bool  m_Ranged      = false;

	int   m_Purse       = 0;   // 들고 다니는 돈
	int   m_WeaponLevel = 0;   // 벼린 횟수. 피해에 그대로 더한다.
	float m_ShotCd      = 0.0f;
};


// ─────────────────────────────────────────────────────────────────────────
//  야생 짐승
// ─────────────────────────────────────────────────────────────────────────

class BeastActor : public CharacterActor
{
public:
	explicit BeastActor(int beastKind);

	int  Kind() const { return ACTOR_BEAST; }
	void Update(float dt, const UpdateContext& ctx);
	void Render(const RenderContext& ctx) const;

	void SetHome(float hx, float hy);

	// 사냥 — 짐승도 때릴 수 있다. 쓰러뜨렸으면 true.
	//
	// 사건 기록을 남기지 않는다. 짐승을 잡는 것은 살인도 처치도 아니라
	// 사냥이므로 마을의 공포도와 무법자 판정에 걸리지 않는다.
	bool TakeDamage(int amount, float fromX, float fromY, const UpdateContext& ctx);

	bool IsDying()   const { return m_DeathTimer > 0.0f; }

	// 지금 플레이어를 쫓고 있는가. 자동 공격이 이걸 보고 겨눈다 —
	// 지나가는 사슴까지 저절로 쏘면 들판이 비어 버린다.
	bool Hunting()   const { return m_OnPlayer; }
	int  BeastKind() const { return m_BeastKind; }
	int  Hp()        const { return m_Hp; }
	int  MaxHp()     const { return m_MaxHp; }

private:
	// 늑대는 사슴을 쫓고 사슴은 늑대를 피한다. 좌표만 베껴 둔다.
	void ScanBeasts(const UpdateContext& ctx);

	// 이빨·뿔·부리가 닿았다.
	void Strike(const UpdateContext& ctx);

	// 고기와 가죽을 떨군다.
	void DropLoot(const UpdateContext& ctx);

	int   m_BeastKind;
	float m_Speed;
	float m_Alert = 0.0f;

	// ── 전투 ──
	//
	// 표적은 플레이어뿐이라 포인터를 들지 않는다 — ctx 가 매 프레임 좌표를
	// 준다. 그래서 ForgetActor 도 필요 없다.
	int   m_Hp     = 10;
	int   m_MaxHp  = 10;
	int   m_Attack = 2;

	float m_AggroRange = 0.0f;   // 이 거리 안이면 먼저 덤빈다
	bool  m_Provoked   = false;  // 한 번 맞으면 도망가지 않고 맞선다
	bool  m_OnPlayer   = false;  // 이번 프레임에 플레이어를 노리고 있는가

	float m_AttackCd   = 0.0f;
	float m_SwingAnim  = -1.0f;
	bool  m_HitPending = false;
	float m_HurtFlash  = 0.0f;
	float m_DeathTimer = 0.0f;
	float m_KnockX     = 0.0f;
	float m_KnockY     = 0.0f;

	float m_HomeX   = 0.0f, m_HomeY   = 0.0f;
	float m_TargetX = 0.0f, m_TargetY = 0.0f;
	float m_WaitTimer = 0.0f;

	// ── 짐승끼리 ──
	//
	// 상대의 **좌표만 베껴** 둔다. 포인터를 들면 ForgetActor 를 재정의해야
	// 하고 매달린 포인터를 걱정해야 하는데, 쫓고 달아나는 데 필요한 것은
	// 그 순간의 위치뿐이다. 0.4 초마다 다시 훑는다.
	float m_OtherX = 0.0f, m_OtherY = 0.0f;
	bool  m_OtherSeen  = false;   // 늑대에게는 먹잇감, 사슴에게는 위협
	float m_ScanTimer  = 0.0f;
};


// ─────────────────────────────────────────────────────────────────────────
//  1레벨 몬스터
// ─────────────────────────────────────────────────────────────────────────

class MonsterActor : public CharacterActor
{
public:
	// boss 면 중간 보스가 된다 — 같은 종인데 덩치와 맷집이 다르다.
	// 메시를 새로 굽지 않는다. 크기와 수치만 올린다.
	explicit MonsterActor(int monsterKind, bool boss = false);

	int  Kind() const { return ACTOR_MONSTER; }
	void Update(float dt, const UpdateContext& ctx);
	void Render(const RenderContext& ctx) const;

	// 액터를 가리키는 멤버가 생겼으므로 반드시 같이 재정의한다 (CLAUDE.md 4-5).
	void ForgetActor(const Actor* gone);

	// 피해를 입힌다. 이 일격으로 죽었으면 true.
	bool TakeDamage(int amount, float fromX, float fromY, const UpdateContext& ctx);

	bool IsDying() const { return m_DeathTimer > 0.0f; }

	int MonsterKind() const { return m_MonsterKind; }

	bool           IsBoss() const { return m_Boss; }
	const wchar_t* BossName() const { return m_BossName; }

	// 등장을 한 번만 알리기 위한 표시. 종 기록과 따로 둔다 — 같은 종을 먼저
	// 봤다는 이유로 보스 등장이 조용히 지나가면 안 된다.
	bool Announced() const { return m_Announced; }
	void MarkAnnounced()   { m_Announced = true; }
	int Hp()          const { return m_Hp; }
	int MaxHp()       const { return m_MaxHp; }

private:
	void DropLoot(const UpdateContext& ctx);

	// 사거리 안에서 가장 가까운 사람을 고른다. 몬스터는 전원과 적대한다.
	void Retarget(const UpdateContext& ctx);

	// 이빨이 닿았다. 표적을 **지금 다시 읽는다.**
	void Bite(const UpdateContext& ctx);

	int m_MonsterKind;

	// 중간 보스. 이름이 붙고, 덩치가 커지고, 죽으면 주머니가 쏟아진다.
	bool           m_Boss      = false;
	bool           m_Announced = false;
	const wchar_t* m_BossName  = 0;
	int m_Hp;
	int m_MaxHp;
	int m_Attack;
	int m_XpReward;

	float m_Speed;
	float m_AggroRange;
	// 소유하지 않는다. 상대가 사라지면 Scene::Reap 이 ForgetActor 로 알려 준다.
	Actor* m_Target = 0;

	float m_ThinkTimer = 0.0f;    // 다음 표적 재탐색까지

	float m_AttackCd   = 0.0f;
	float m_SwingAnim  = -1.0f;   // 0~1 진행. 음수면 공격 중이 아님.
	bool  m_HitPending = false;   // 이빨이 닿을 때 들어간다
	float m_HurtFlash  = 0.0f;
	float m_KnockX     = 0.0f;
	float m_KnockY     = 0.0f;
	float m_DeathTimer = 0.0f;
};


// ─────────────────────────────────────────────────────────────────────────
//  바닥에 떨어진 습득물
// ─────────────────────────────────────────────────────────────────────────

// ─────────────────────────────────────────────────────────────────────────
//  화살
// ─────────────────────────────────────────────────────────────────────────

// 날아가는 화살 하나.
//
// 즉시 판정으로 끝내지 않고 실제로 날린다 — 자동 공격은 눌러서 쏘는 것이
// 아니라서, 화살이 보이지 않으면 작동하는지조차 알 수 없다.
//
// **쏜 자를 포인터로 들지 않는다.** 날아가는 0.5 초 사이에 쏜 자가 죽을 수
// 있고, 그러면 ForgetActor 를 재정의해야 한다. 필요한 것은 "누구 편인지"와
// "플레이어가 쐈는지" 뿐이라 값으로 베껴 둔다.
class ArrowActor : public Actor
{
public:
	// anyTarget 이면 적대 판정을 건너뛴다 — 이웃을 쏘는 발(Shift + Space)이다.
	ArrowActor(float fromX, float fromY, float toX, float toY,
	           int damage, int shooterFaction, bool fromPlayer,
	           bool anyTarget = false);

	int  Kind() const { return ACTOR_ARROW; }
	void Update(float dt, const UpdateContext& ctx);
	void Render(const RenderContext& ctx) const;

private:
	// 맞을 상대를 찾아 피해를 준다. 맞혔으면 true.
	bool HitSomething(const UpdateContext& ctx);

	float m_VelX, m_VelY;
	float m_Life;

	int  m_Damage;
	int  m_Faction;      // 쏜 자의 세력. 같은 편은 지나친다
	bool m_FromPlayer;   // 경험치와 사건 기록의 주인을 가른다
	bool m_AnyTarget;    // 적대를 묻지 않는다 — 살인에 쓰인다
};


class PickupActor : public Actor
{
public:
	PickupActor(int kind, int value, float bobSeed);

	int  Kind() const { return ACTOR_PICKUP; }
	void Update(float dt, const UpdateContext& ctx);
	void Render(const RenderContext& ctx) const;

	int PickupKind() const { return m_Kind; }
	int Value()      const { return m_Value; }

private:
	int   m_Kind;       // PickupKindId
	int   m_Value;
	float m_BobSeed;
	float m_Life;
};
