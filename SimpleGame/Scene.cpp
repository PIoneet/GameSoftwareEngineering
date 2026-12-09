#include "stdafx.h"
#include "Scene.h"
#include "IsoMath.h"
#include "Profiler.h"
#include "Renderer.h"

#include <algorithm>

namespace
{
	bool DepthLess(const DepthEntry& a, const DepthEntry& b)
	{
		return a.depth < b.depth;
	}

	// 부모가 죽으면 서브트리도 함께 죽인다.
	// 그러지 않으면 자식이 트리에서 떨어진 채 목록에만 남아,
	// 갱신도 렌더도 되지 않는 유령이 된다.
	void CascadeDeath(Actor* a, bool parentDead)
	{
		bool dead = parentDead || !a->alive;

		if (dead)
			a->alive = false;

		const std::vector<Actor*>& kids = a->Children();

		for (size_t i = 0; i < kids.size(); ++i)
			CascadeDeath(kids[i], dead);
	}
}

Scene::Scene()
{
	m_Root = new Actor();
	m_All.push_back(m_Root);

	m_Visible.reserve(4096);
}

Scene::~Scene()
{
	Clear();

	delete m_Root;
	m_Root = 0;
}

void Scene::Clear()
{
	// 루트는 남기고 나머지를 지운다. 레벨을 갈아끼울 때 쓴다.
	for (size_t i = 0; i < m_All.size(); ++i)
	{
		if (m_All[i] != m_Root)
			delete m_All[i];
	}

	m_All.clear();
	m_Visible.clear();

	if (m_Root != 0)
		m_All.push_back(m_Root);

	m_DrawnLastFrame = 0;
}

Actor* Scene::Add(Actor* actor, Actor* parent)
{
	if (actor == 0)
		return 0;

	actor->Attach(parent != 0 ? parent : m_Root);
	m_All.push_back(actor);

	return actor;
}

void Scene::UpdateRecursive(Actor* a, float dt, const UpdateContext& ctx)
{
	// 정적 액터는 자신도 자식도 움직이지 않는다. 서브트리째 건너뛴다.
	// 마을 나무와 폐허 벽이 수천 개라 이 가지치기가 실제로 값을 한다.
	if (a->IsStatic())
		return;

	Prof::Add(PROF_ACTOR_UPDATED);

	a->Update(dt, ctx);

	// 자식 목록을 **참조로 들고 있으면 안 된다.**
	//
	// Update 안에서 Scene::Add 가 불린다 — 몬스터가 죽으면 DropLoot 이 동전과
	// 회복약을 씬에 붙인다. Add 는 루트의 자식 벡터에 push_back 하므로, 재할당이
	// 일어나면 여기서 들고 있던 참조가 끊긴다. 그다음 kids.size() 와 kids[i] 는
	// 해제된 메모리를 읽는다 — 액터가 갱신되지 않고 사라지거나, 엉뚱한 포인터를
	// Update 한다.
	//
	// 매번 다시 집고, **들어온 시점의 수까지만** 돈다. 이번 프레임에 새로 붙은
	// 것은 다음 프레임부터 돌기 시작한다.
	//
	// CascadeDeath 와 Collect 는 참조를 그대로 쓴다 — Reap 과 Render 안에서는
	// 아무도 액터를 붙이지 않는다.
	size_t count = a->Children().size();

	for (size_t i = 0; i < count && i < a->Children().size(); ++i)
		UpdateRecursive(a->Children()[i], dt, ctx);
}

void Scene::Update(float dt, const UpdateContext& ctx)
{
	PROF_SCOPE(PROF_UPD_SCENE);

	Prof::Set(PROF_ACTOR_TOTAL, (int)m_All.size());

	UpdateRecursive(m_Root, dt, ctx);

	// 갱신이 끝난 뒤 한 번에 월드 좌표를 내린다.
	m_Root->PropagateTransform(0.0f, 0.0f, 0.0f);
}

void Scene::Collect(Actor* a, const RenderContext& ctx)
{
	Prof::Add(PROF_ACTOR_VISITED);

	// 부모를 숨기면 서브트리가 통째로 숨는다.
	if (!a->visible)
		return;

	// 화면 밖이어도 자식은 보일 수 있으므로, 컬링으로는 가지치기하지 않는다.
	float sx = ctx.originX + IsoScreenX(a->WorldX(), a->WorldY());
	float sy = ctx.originY + IsoScreenY(a->WorldX(), a->WorldY(), a->WorldZ() * TILE_H);

	bool onScreen = sx > -a->cullPad
	             && sx < (float)ctx.winW + a->cullPad
	             && sy > -a->cullPad * 2.0f
	             && sy < (float)ctx.winH + a->cullPad;

	if (onScreen)
	{
		// 여기서 a 는 방금 WorldX/WorldY 를 읽어 캐시에 올라와 있다.
		// 깊이를 따라가는 역참조는 이 한 번으로 끝난다.
		DepthEntry e = { a->Depth(), a };

		m_Visible.push_back(e);
	}

	const std::vector<Actor*>& kids = a->Children();

	for (size_t i = 0; i < kids.size(); ++i)
		Collect(kids[i], ctx);
}

void Scene::Render(const RenderContext& ctx)
{
	m_Visible.clear();

	{
		PROF_SCOPE(PROF_RND_COLLECT);
		Collect(m_Root, ctx);
	}

	{
		// painter's algorithm — 깊이가 작은 것(뒤)부터 그린다.
		PROF_SCOPE(PROF_RND_SORT);
		std::sort(m_Visible.begin(), m_Visible.end(), DepthLess);
	}

	{
		PROF_SCOPE(PROF_RND_ACTORS);

		// 이 구간에서만 깊이를 본다. 메시와 스프라이트가 섞여 있어서,
		// 깊이 없이는 나무 뒤에 선 NPC 가 나무 위에 그려진다.
		ctx.r->BeginMeshPass();

		for (size_t i = 0; i < m_Visible.size(); ++i)
		{
			// 정렬에 쓴 깊이를 그대로 셰이더에 넘긴다 — 두 경로가 같은 값을 써야
			// 2D 와 3D 의 앞뒤가 어긋나지 않는다.
			ctx.r->SetSpriteDepth(m_Visible[i].depth);

			m_Visible[i].actor->Render(ctx);
		}

		ctx.r->EndMeshPass();
	}

	m_DrawnLastFrame = (int)m_Visible.size();
	Prof::Set(PROF_ACTOR_VISIBLE, m_DrawnLastFrame);
}

void Scene::QueryNear(float wx, float wy, float radius, int kind,
                      std::vector<Actor*>& out) const
{
	out.clear();

	Prof::Add(PROF_QUERY_CALLS);
	Prof::Add(PROF_QUERY_SCANNED, (int)m_All.size());

	float r2 = radius * radius;

	for (size_t i = 0; i < m_All.size(); ++i)
	{
		Actor* a = m_All[i];

		if (!a->alive)
			continue;

		if (kind != ACTOR_GENERIC && a->Kind() != kind)
			continue;

		float dx = a->WorldX() - wx;
		float dy = a->WorldY() - wy;

		if (dx * dx + dy * dy <= r2)
			out.push_back(a);
	}
}

Actor* Scene::FindNearest(float wx, float wy, float radius, int kind) const
{
	Prof::Add(PROF_QUERY_CALLS);
	Prof::Add(PROF_QUERY_SCANNED, (int)m_All.size());

	Actor* best  = 0;
	float  bestD = radius * radius;

	for (size_t i = 0; i < m_All.size(); ++i)
	{
		Actor* a = m_All[i];

		if (!a->alive)
			continue;

		if (kind != ACTOR_GENERIC && a->Kind() != kind)
			continue;

		float dx = a->WorldX() - wx;
		float dy = a->WorldY() - wy;
		float d2 = dx * dx + dy * dy;

		if (d2 > bestD)
			continue;

		bestD = d2;
		best  = a;
	}

	return best;
}

void Scene::Reap()
{
	bool any = false;

	for (size_t i = 0; i < m_All.size(); ++i)
	{
		if (!m_All[i]->alive)
		{
			any = true;
			break;
		}
	}

	if (!any)
		return;

	CascadeDeath(m_Root, false);

	// 지울 것과 남길 것을 먼저 가른다.
	std::vector<Actor*> kept;
	std::vector<Actor*> gone;

	kept.reserve(m_All.size());

	for (size_t i = 0; i < m_All.size(); ++i)
	{
		Actor* a = m_All[i];

		// 루트는 죽지 않는다.
		if (a->alive || a == m_Root)
			kept.push_back(a);
		else
			gone.push_back(a);
	}

	// 지우기 전에, 남는 쪽이 들고 있던 참조를 내려놓게 한다.
	//
	// 이 단계가 없으면 NPC 가 노리던 상대가 사라진 뒤에도 그 포인터를 계속 들고 있다가
	// 다음 프레임에 해제된 메모리를 읽는다. 주민이 처음 죽었을 때 여기서 튕겼다.
	for (size_t i = 0; i < kept.size(); ++i)
	{
		for (size_t k = 0; k < gone.size(); ++k)
			kept[i]->ForgetActor(gone[k]);
	}

	for (size_t i = 0; i < gone.size(); ++i)
	{
		// 소멸자가 부모와 자식 관계를 정리한다.
		Prof::Add(PROF_ACTOR_REAPED);
		delete gone[i];
	}

	m_All.swap(kept);
}
