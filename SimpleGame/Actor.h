#pragma once

#include <vector>

class Renderer;
class ModelLibrary;
class MeshLibrary;
class World;
class Scene;
class PlayerActor;

struct PlayerStats;

// 액터를 그릴 때 필요한 주변 정보. 매 프레임 Scene 이 채워 넘긴다.
// 액터가 렌더러나 카메라를 직접 들고 있지 않게 하려는 장치다.
struct RenderContext
{
	Renderer*           r;
	const ModelLibrary* models;

	// Resource 팩. 0 이거나 해당 메시가 없으면 기존 2D 모델로 떨어진다.
	const MeshLibrary*  meshes;

	float originX;      // 월드 → 화면 변환의 기준점 (카메라)
	float originY;
	float time;

	float viewX;        // 조명 기준. 보통 플레이어 위치.
	float viewY;

	int winW;
	int winH;
};

// 액터를 갱신할 때 필요한 주변 정보.
//
// 액터가 게임 전역 상태를 직접 붙들지 않도록, 필요한 것만 여기에 실어 넘긴다.
struct HiddenState;

struct UpdateContext
{
	const World* world;
	Scene*       scene;      // 범위 질의 — 공격 판정, 드롭 생성 등

	PlayerStats* stats;      // 소유는 Game. 액터는 읽고 쓰기만 한다.
	PlayerActor* player;

	// 숨은 월드 상태 (STORY.md §13). AI 가 읽고, 사망 파급이 쓴다.
	// UI 로는 절대 새 나가지 않는다.
	HiddenState* hidden;

	// 애니메이션 클립 번호를 고르는 데만 쓴다. 0 이면 2D 로 움직인다.
	const MeshLibrary* meshes;

	float time;
	float playerX;           // 대부분의 AI 가 이것만 본다
	float playerY;

	bool  paused;            // 대화창이 떠 있으면 true
	bool  night;             // 야간 보정 (§14-7). 밤낮 주기가 생기면 여기로 들어온다
};

enum ActorKind
{
	ACTOR_GENERIC,
	ACTOR_PROP,
	ACTOR_PLAYER,
	ACTOR_NPC,
	ACTOR_BEAST,
	ACTOR_MONSTER,
	ACTOR_PICKUP,
	ACTOR_ARROW
};

// 화면에 놓이는 모든 것의 공통 조상.
//
// 좌표는 부모 기준의 로컬 값이고, 월드 좌표는 Scene 이 부모에서 자식 방향으로
// 한 번에 누적해 캐시한다. 조회할 때마다 부모를 거슬러 올라가지 않기 위해서다.
class Actor
{
public:
	Actor();
	virtual ~Actor();

	virtual int Kind() const { return ACTOR_GENERIC; }

	// 다른 액터가 사라지기 직전에 불린다. 그 액터를 가리키고 있었다면 내려놔야 한다.
	//
	// 액터끼리는 서로를 날포인터로 가리킨다(NPC 가 노리는 상대 등). Scene 이 그냥
	// delete 하면 다음 프레임에 해제된 메모리를 읽는다.
	virtual void ForgetActor(const Actor* gone) { (void)gone; }

	// ── 계층 ──
	void Attach(Actor* parent);
	void Detach();

	Actor*                     Parent()   const { return m_Parent; }
	const std::vector<Actor*>& Children() const { return m_Children; }

	// ── 변환 ──
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;        // 높이. 화면 Y 를 위로 밀 뿐 깊이에는 관여하지 않는다.
	int   facing = 1;

	float WorldX() const { return m_WorldX; }
	float WorldY() const { return m_WorldY; }
	float WorldZ() const { return m_WorldZ; }

	void PropagateTransform(float px, float py, float pz);

	// 깊이는 x + y 만으로 결정한다 — 프로젝트 전체의 규약이다.
	float Depth() const { return m_WorldX + m_WorldY; }

	// ── 상태 ──
	bool visible = true;
	bool alive   = true;

	// 화면 밖 판정에 쓰는 여유 반경(픽셀). 큰 건물은 늘려 잡는다.
	float cullPad = 96.0f;

	// 정적 액터의 서브트리는 Update 순회에서 통째로 건너뛴다.
	bool IsStatic() const { return m_Static; }

	virtual void Update(float dt, const UpdateContext& ctx);

	// 이름이 Draw 가 아닌 이유: 그리기 네임스페이스도 Draw 라서,
	// 멤버 함수 안에서 Draw::Object 를 부를 수 없게 된다.
	virtual void Render(const RenderContext& ctx) const;

protected:
	bool m_Static = false;

private:
	Actor*              m_Parent = 0;
	std::vector<Actor*> m_Children;

	float m_WorldX = 0.0f;
	float m_WorldY = 0.0f;
	float m_WorldZ = 0.0f;
};
