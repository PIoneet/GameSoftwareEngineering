#include "stdafx.h"
#include "Actors.h"
#include "Scene.h"
#include "Draw.h"
#include "MeshLib.h"
#include "Renderer.h"
#include "Stats.h"
#include "Input.h"
#include "IsoMath.h"

#include <cmath>

namespace
{
	const float BODY_R        = 0.30f;
	const float PLAYER_SPEED  = 4.6f;
	const float NPC_SPEED     = 1.1f;

	const float ATTACK_COOLDOWN = 0.45f;
	const float MAGNET_RANGE    = 3.2f;

	// 산적이 야영지에서 마을 쪽으로 내려오는 비율. 0 이면 야영지, 1 이면 마을 중심.
	//
	// **하한이 0.35 였을 때 세계가 스스로 조용해졌다.** 야영지에서 마을까지가
	// 47 타일인데 0.35 로는 거점이 중심에서 30 타일에 서고, 배회 2.8 을 더해도
	// 가장 가까워야 27.9 다. 마을 반경이 17 이고 산적 시야가 8 이라 주민이
	// **0.5 타일 차로** 안 보였다. 사건이 없으면 공포가 오르지 않고(공포는
	// 사람이 죽을 때만 오른다), 공포는 12 초마다 1 씩 깎인다 — 0 이 되면
	// 습격이 더 얕아져 영원히 아무 일도 일어나지 않는다. 교착이었다.
	//
	// 0.62 면 거점이 중심에서 17.9, 최근접 15.1 로 **마을 안**이다. 주민이
	// 보이고, 사건이 나고, 목격자가 마을 안에 있으니 소문이 고인다.
	// 상한을 두는 이유는 1 을 넘기면 마을을 지나쳐 반대편에 서기 때문이다.
	const float BANDIT_RAID_MIN = 0.62f;   // 공포 0 — 마을 외곽
	const float BANDIT_RAID_MAX = 0.92f;   // 공포 60 이상 — 마을 한복판

	float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

	// 여기서 가장 가까운 마을. 산적은 그리로 내려가고 상인은 그걸 피해 다른 곳으로 간다.
	int NearestVillage(float x, float y)
	{
		int   best  = 0;
		float bestD = 1e9f;

		for (int i = 0; i < VILLAGE_COUNT; ++i)
		{
			float dx = x - VILLAGES[i].x;
			float dy = y - VILLAGES[i].y;
			float d2 = dx * dx + dy * dy;

			if (d2 < bestD)
			{
				bestD = d2;
				best  = i;
			}
		}

		return best;
	}

	// 움직임에 맞는 클립과 재생 속도를 고른다.
	//
	// 클립에 적힌 속도(walk 1.35 m/s · run 4.2 m/s)에 실제 이동 속도를 맞춰
	// 재생 배속을 정한다. 안 맞추면 발이 땅에서 미끄러진다.
	void PickLocomotion(const MeshLibrary* meshes, float speed, bool attacking,
	                    int& outClip, float& outRate)
	{
		outRate = 1.0f;

		if (meshes == 0)
		{
			outClip = -1;
			return;
		}

		if (attacking)
		{
			outClip = meshes->Clip("attack_01");
			return;
		}

		if (speed < 0.15f)
		{
			outClip = meshes->Clip("idle");
			return;
		}

		if (speed > 2.6f)
		{
			outClip = meshes->Clip("run");
			outRate = speed / 4.2f;
		}
		else
		{
			outClip = meshes->Clip("walk");
			outRate = speed / 1.35f;
		}

		// 너무 느리거나 빠르게 돌리면 걷기가 기괴해진다.
		if (outRate < 0.45f) outRate = 0.45f;
		if (outRate > 2.2f)  outRate = 2.2f;
	}

	// 소켓 검의 크기. 메시 캐릭터는 1.7 m — 2D 몸통과 같은 키라 배율도 같다.
	const float SWORD_SCALE = 1.0f;

	// 손 소켓에 쥔 활.
	//
	// 검과 달리 호를 덧입히지 않는다. 활은 휘두르는 물건이 아니라 당기는
	// 물건이고, 당기는 동작은 attack_01 이 팔로 보여 준다.
	void RenderSocketBow(const RenderContext& ctx, SkinnedPose& pose,
	                     float wx, float wy, float yaw, float lit)
	{
		int socket = ctx.meshes->HandSocket();
		int bow    = ctx.meshes->BowMesh();

		if (socket < 0 || bow < 0)
			return;

		const float* socketM = pose.NodeGlobal(socket);

		if (socketM == 0)
			return;

		ctx.r->DrawSkinned(&bow, 1, ctx.originX, ctx.originY,
		                   wx, wy, 0.0f, yaw, SWORD_SCALE,
		                   socketM, 1, 0, lit);
	}

	// 손 소켓에 쥔 검.
	//
	// 팩에는 무기 메시가 없고 소켓만 "주무기 자리" 로 비워 두었다
	// (FORMAT.md 5절). 그 자리에 코드로 만든 검 메시를 놓는다.
	//
	// 소켓의 전역 행렬을 **본 하나짜리 팔레트**로 넘긴다. 스킨 셰이더가 그대로
	// 받아 주므로 전용 경로를 새로 만들지 않아도 된다 — 검 메시는 모든 정점이
	// 본 0 에 묶여 있어서, 그 행렬 하나가 검 전체를 소켓 자리에 옮긴다.
	//
	// 휘두르는 각도를 **계산하지 않는다.** attack_01 이 팔을 돌리므로 소켓이
	// 그 동작을 그대로 들고 있다. 덕분에 칼이 3D 로 짧아지고(foreshorten)
	// 메시와 같은 빛을 받고 깊이도 같이 쓴다 — 2D 사각형으로는 셋 다 안 됐다.
	// ── 무기 자신의 호 ──
	//
	// 팩의 attack_01 은 **찌르기**다. 손 본의 회전이 43 도뿐이라 칼을 그대로
	// 붙이면 베는 것이 아니라 밀어 내는 것처럼 보인다 — 2D 검이 손으로 그려
	// 두었던 호는 180 도였다.
	//
	// 그래서 팔의 동작 위에 칼의 회전을 덧입힌다. 소켓의 +Z 를 축으로 돈다:
	// 날(+X)과 +Y 가 이루는 평면이 바인드 포즈에서 게임의 **수직** 평면이라
	// (각각 게임 +x 와 -z), 이 축으로 돌리면 내려베는 호가 된다.
	const float SWORD_SPIN_RAISE = -1.75f;   // 치켜든 자세 (라디안, 수평 위 100도)
	const float SWORD_SPIN_CUT   =  0.70f;   // 베고 내려온 자세 (수평 아래 40도)
	const float SPIN_RAISE_END   =  0.25f;
	const float SPIN_CUT_END     =  0.55f;

	float SwordSpin(float swing)
	{
		if (swing < 0.0f)
			return 0.0f;

		// 치켜들 때 한 번, 벨 때 한 번 가속한다. 등속으로 돌리면 "도는" 것으로만
		// 보이고 "베는" 것으로 보이지 않는다 — 2D 검에서 얻은 교훈이다.
		if (swing < SPIN_RAISE_END)
		{
			float t = swing / SPIN_RAISE_END;

			return SWORD_SPIN_RAISE * (1.0f - (1.0f - t) * (1.0f - t));
		}

		if (swing < SPIN_CUT_END)
		{
			float t = (swing - SPIN_RAISE_END) / (SPIN_CUT_END - SPIN_RAISE_END);
			float e = (t < 0.5f) ? 2.0f * t * t : 1.0f - 2.0f * (1.0f - t) * (1.0f - t);

			return SWORD_SPIN_RAISE + (SWORD_SPIN_CUT - SWORD_SPIN_RAISE) * e;
		}

		float t = (swing - SPIN_CUT_END) / (1.0f - SPIN_CUT_END);

		return SWORD_SPIN_CUT * (1.0f - t) * (1.0f - t);
	}

	void RenderSocketSword(const RenderContext& ctx, SkinnedPose& pose,
	                       float wx, float wy, float yaw,
	                       int clip, float swing, float animTime, float lit)
	{
		int socket = ctx.meshes->HandSocket();

		if (socket < 0)
			return;

		int sword = ctx.meshes->SwordMesh();

		const float* socketM = pose.NodeGlobal(socket);

		float spin = SwordSpin(swing);

		if (sword >= 0 && socketM != 0)
		{
			// 소켓 행렬에 칼의 호를 덧붙여 본 하나짜리 팔레트로 넘긴다.
			float held[16];
			SocketSpin(socketM, 2, spin, held);

			ctx.r->DrawSkinned(&sword, 1, ctx.originX, ctx.originY,
			                   wx, wy, 0.0f, yaw, SWORD_SCALE,
			                   held, 1, 0, lit);
		}
		else
		{
			// 메시를 못 올렸으면 2D 검으로 떨어진다.
			SocketPlace place;

			if (!SocketPlaceOf(pose, socket, ctx.originX, ctx.originY,
			                   wx, wy, 0.0f, yaw, SWORD_SCALE, place))
				return;

			ctx.r->SetSpriteDepth(place.depth);

			// 2D 는 화면 각도로만 돌 수 있다. 호를 그대로 더해 둔다 — 투영을
			// 거치지 않아 정확하지는 않지만, 메시가 없을 때의 대체 경로다.
			Draw::SwordAt(*ctx.r, place.sx, place.sy, SWORD_SCALE,
			              place.angle + spin, lit);
		}

		// ── 베고 지나간 자리 ──
		//
		// 칼끝이 훑은 호를 빛나는 구슬로 남긴다. 이것만 2D 다 — 반투명이라
		// 메시 경로로는 못 그리고, 솔리드 잔상을 겹치면 칼이 여러 자루로 보인다.
		float dur = ctx.meshes->ClipDuration(clip);

		if (swing < 0.18f || swing >= 0.72f || dur <= 1e-4f)
			return;

		float fade = 1.0f - (swing - 0.18f) / (0.72f - 0.18f);
		float tip  = MeshLibrary::SwordTipX();

		for (int i = 0; i < 9; ++i)
		{
			float k    = (float)i / 8.0f;
			float back = 0.18f + (swing - 0.18f) * k;

			pose.Sample(ctx.meshes->Humanoid(), clip, back * dur);

			// 칼끝은 호를 따라 돈 자리에 있다. +Z 회전이 (t,0,0) 을
			// (t cos, t sin, 0) 으로 옮기므로 국소 좌표로 바로 넘긴다.
			float a  = SwordSpin(back);
			float lx = tip * cosf(a);
			float ly = tip * sinf(a);

			SocketPlace p;

			if (SocketPlaceOf(pose, socket, ctx.originX, ctx.originY,
			                  wx, wy, 0.0f, yaw, SWORD_SCALE, p, lx, ly, 0.0f))
			{
				ctx.r->SetSpriteDepth(p.depth);

				ctx.r->DrawEllipse(p.sx, p.sy, 5.5f, 5.5f,
				                   1.00f, 0.95f, 0.78f, 0.24f * k * fade);
			}
		}

		// 포즈를 제자리로 되돌린다. 샘플링한 채로 두면 다음에 이 포즈를
		// 읽는 쪽이 과거를 본다.
		pose.Sample(ctx.meshes->Humanoid(), clip, animTime);
	}

	// 맞은 직후의 붉은 섬광.
	//
	// 틴트는 셰이더에서 곱셈이라 1 보다 크면 밝아진다. 밝기(u_Lit)만 올리면
	// 하얗게 들뜨기만 해서 "맞았다" 로 읽히지 않는다 — 붉게 물들어야 한다.
	void HurtTint(float hurt, float* rgb)
	{
		float h = Clamp01(hurt);

		rgb[0] = 1.0f + h * 0.80f;
		rgb[1] = 1.0f - h * 0.45f;
		rgb[2] = 1.0f - h * 0.50f;
	}

	// 활의 사거리와 간격.
	//
	// 시야(5~8타일)보다 길면 보이지도 않는 적을 쏘게 된다. 8 이면 무장한
	// 원형의 시야와 비슷해 "보이면 쏜다" 가 성립한다.
	const float BOW_RANGE    = 8.0f;
	const float BOW_COOLDOWN = 1.6f;

	// 동료가 플레이어를 따라붙는 거리.
	//
	// 걷기(1.1)로는 플레이어(4.6)를 절대 못 따라온다. 멀어지면 달리게 하되,
	// 가까워지면 평소 걸음으로 돌아와야 뒤에 딱 붙어 미끄러지지 않는다.
	const float FOLLOW_NEAR = 2.4f;    // 이보다 가까우면 서성인다
	const float FOLLOW_FAR  = 7.0f;    // 이보다 멀면 전력으로 달린다

	// 활 한 발. 쏜 자리에서 표적 쪽으로 날린다.
	//
	// 몸 안에서 터지지 않게 조금 앞에서 출발시킨다. 세력이 같으면 화살이
	// 지나치므로 자기 화살에 맞는 일은 없지만, 발이 아니라 손에서 나가는
	// 것으로 보여야 한다.
	void ShootArrow(const UpdateContext& ctx, float fromX, float fromY,
	                float toX, float toY, int damage, int faction, bool fromPlayer,
	                bool anyTarget = false)
	{
		if (ctx.scene == 0)
			return;

		float dx = toX - fromX;
		float dy = toY - fromY;
		float d  = sqrtf(dx * dx + dy * dy);

		if (d < 0.01f)
			return;

		ctx.scene->Add(new ArrowActor(fromX + dx / d * 0.7f, fromY + dy / d * 0.7f,
		                              toX, toY, damage, faction, fromPlayer, anyTarget));
	}

	// ── 4족 ──

	// 짐승 종류 → 카탈로그의 종.
	//
	// 까마귀는 팩에 새 릭이 없어 2D 로 남는다 — 0 을 두면 그리로 떨어진다.
	const char* BEAST_SPECIES[3] =
	{
		"wolf_winterfang",   // BEAST_WOLF  — 겨울이빨늑대
		"doe_red",           // BEAST_DEER  — 붉은사슴. 기질 gentle, 도망치는 AI 와 맞다
		0,                   // BEAST_CROW  — 새 릭이 없다
	};


	// ── 휘두르는 동작의 길이(초) ──
	//
	// attack_01 의 길이는 **사람 0.70 초 · 짐승 0.80 초**다 (카탈로그의 0.8 은
	// 짐승 쪽 값이다 — 실제 glTF 를 재서 확인했다). 진행도(0~1)를 그 길이에
	// 맞춰 돌려야 클립이 제 속도로 움직인다.
	//
	// 플레이어만 짧다. 쿨다운이 0.45 초라 0.80 초를 다 쓰면 다음 공격과 겹친다.
	// 0.40 초면 2 배속으로, 빠르지만 읽히는 속도다 — 앞서 진행도를 0.2 초에
	// 끝내던 때는 4 배속이 되어 칼이 떨리는 것처럼 보였다.
	const float PLAYER_SWING_TIME  = 0.40f;   // 쿨다운 0.45 안에 들어간다
	const float NPC_SWING_TIME     = 0.70f;   // 쿨다운 1.1 — 원래 길이로 돈다
	const float MONSTER_SWING_TIME = 0.80f;   // 쿨다운 1.2 — 원래 길이로 돈다

	// 날이 목표에 닿는 진행도.
	//
	// 칼의 호(SwordSpin)가 수평을 지나는 자리다. 서 있는 상대에게 날이 닿는
	// 순간이 거기다. 누르는 순간에 피해를 주면 칼이 움직이기도 전에 적이 날아간다.
	const float SWING_CONTACT = 0.45f;

	// 클립을 갈아탈 때 녹이는 시간(초).
	//
	// 길면 공격이 뭉개지고 짧으면 튀는 게 보인다. 0.12 초는 7 프레임쯤이다.
	const float ANIM_BLEND_TIME = 0.12f;

	// 진행도가 이번 프레임에 접촉 지점을 **넘었는가.**
	//
	// `>= SWING_CONTACT` 로만 보면 매 프레임 참이 되어 피해가 반복된다.
	// 그래서 호출하는 쪽이 pending 플래그를 같이 내린다.
	bool SwingLanded(float swing, bool pending)
	{
		return pending && swing >= 0.0f && swing >= SWING_CONTACT;
	}

	// 클립과 재생 시각을 한 프레임 진행한다.
	//
	// syncTime 이 0 이상이면 **진행도가 애니메이션을 끌고 간다** (공격).
	// 음수면 클립이 스스로 돈다 (걷기·달리기·대기).
	void AdvanceAnim(float dt, int newClip, float rate, float syncTime,
	                 int& clip, float& animTime,
	                 int& prevClip, float& prevTime, float& blend)
	{
		if (newClip != clip)
		{
			prevClip = clip;
			prevTime = animTime;

			// 첫 클립은 녹일 이전 자세가 없다.
			blend = (prevClip >= 0) ? 0.0f : 1.0f;

			clip     = newClip;
			animTime = 0.0f;
		}

		if (syncTime >= 0.0f)
			animTime = syncTime;
		else
			animTime += dt * rate;

		if (blend < 1.0f)
		{
			// 이전 클립도 계속 돌려야 한다. 멈춰 두면 녹는 동안 한쪽이
			// 얼어 있어 전환이 끊겨 보인다.
			prevTime += dt;
			blend    += dt / ANIM_BLEND_TIME;

			if (blend > 1.0f)
				blend = 1.0f;
		}
	}

	// 전환 중이면 섞어서, 아니면 그대로 샘플링한다.
	void SamplePose(SkinnedPose& pose, const GltfModel& model,
	                int clip, float animTime,
	                int prevClip, float prevTime, float blend)
	{
		if (blend < 1.0f && prevClip >= 0)
			pose.SampleBlended(model, prevClip, prevTime, clip, animTime, blend);
		else
			pose.Sample(model, clip, animTime);
	}

	// 몬스터 → 카탈로그의 종.
	//
	// 팩에 슬라임·촉수 메시가 없다. 대신 폐허·오염 쪽 포식자가 있어서 세 마리의
	// **역할**(약함 · 맷집 · 공격적)을 크기와 기질로 옮겼다. 이름도 같이 바꿨다 —
	// 사건 기록에 "슬라임" 이라 적히면서 살쾡이가 걸어다니면 거짓말이 된다.
	//
	// 되돌리려면 이 표를 0 으로 비우면 2D 슬라임으로 떨어진다.
	const char* MONSTER_SPECIES[3] =
	{
		"lynx_forest",    // 가장 약하고 작다 (scale 0.50)
		"panther_ruin",   // 맷집. 폐허가 본디 자리다
		"wolf_tainted",   // 가장 공격적. emit.eldritch 가 붙어 있다
	};

	// 종을 한 번만 집는다.
	//
	// -2 는 "찾아봤지만 없다" 는 뜻이다. 그냥 -1 로 두면 매 프레임 종 목록을
	// 다시 훑는다.
	void ResolveCreature(const MeshLibrary* meshes, const char* species, int& lookIndex)
	{
		if (lookIndex != -1 || meshes == 0 || species == 0)
			return;

		if (!meshes->HasCreatures())
			return;

		int found = meshes->FindCreature(species);

		lookIndex = (found >= 0) ? found : -2;
	}

	int CreatureFamilyOf(const MeshLibrary* meshes, int lookIndex)
	{
		if (meshes == 0 || lookIndex < 0)
			return -1;

		return meshes->Creature(lookIndex).family;
	}

	// 짐승 걸음에 맞는 클립과 배속.
	//
	// 카탈로그가 클립마다 speed_mps 를 적어 둔다 (walk 1.1 · trot 2.6 · run 6.0).
	// 네발은 속도에 따라 **걸음 패턴 자체가 바뀐다** — walk 는 네 발을 차례로
	// 딛고(4박), trot 는 대각선 쌍으로(2박), run 은 모아뛴다. 그래서 사람처럼
	// 배속만 올리면 안 되고 클립을 갈아야 한다.
	void PickGait(const MeshLibrary* meshes, int family, float speed, bool attacking,
	              int& outClip, float& outRate)
	{
		outRate = 1.0f;

		if (meshes == 0 || family < 0)
		{
			outClip = -1;
			return;
		}

		if (attacking)
		{
			outClip = meshes->CreatureClip(family, "attack_01");
			return;
		}

		if (speed < 0.12f)
		{
			outClip = meshes->CreatureClip(family, "idle");
			return;
		}

		const char* name;
		float       ref;

		if (speed > 4.0f)      { name = "run";  ref = 6.0f; }
		else if (speed > 1.8f) { name = "trot"; ref = 2.6f; }
		else                   { name = "walk"; ref = 1.1f; }

		outClip = meshes->CreatureClip(family, name);
		outRate = speed / ref;

		// 너무 느리거나 빠르게 돌리면 걸음이 기괴해진다.
		if (outRate < 0.45f) outRate = 0.45f;
		if (outRate > 2.2f)  outRate = 2.2f;
	}

	// 짐승 한 마리를 그린다. 그렸으면 true — 아니면 호출한 쪽이 2D 로 떨어진다.
	bool RenderCreature(const RenderContext& ctx, SkinnedPose& pose, bool& poseReady,
	                    int lookIndex, float wx, float wy, float yaw,
	                    int clip, float animTime,
	                    int prevClip, float prevTime, float blend,
	                    float lit, float h = 0.0f, float hurt = 0.0f,
	                    float sizeMul = 1.0f)
	{
		if (ctx.meshes == 0 || !ctx.meshes->HasCreatures() || lookIndex < 0)
			return false;

		const CreatureLook& look = ctx.meshes->Creature(lookIndex);

		if (look.parts.empty() || look.family < 0)
			return false;

		const GltfModel& model = ctx.meshes->CreatureModel(look.family);

		if (!poseReady)
			poseReady = pose.Init(model, 0);

		if (!poseReady)
			return false;

		SamplePose(pose, model, clip, animTime, prevClip, prevTime, blend);

		// 릭은 어깨높이 1 m 로 구워져 있다 (카탈로그 _note). 종별 크기는
		// scale 로만 준다 — 메시를 다시 굽지 않아도 늑대와 큰뿔사슴이 나온다.
		float tint[3];
		HurtTint(hurt, tint);

		ctx.r->DrawSkinned(&look.parts[0], (int)look.parts.size(),
		                   ctx.originX, ctx.originY,
		                   wx, wy, h, yaw, look.scale * sizeMul,
		                   pose.Matrices(), pose.JointCount(),
		                   look.slotColors, lit, tint);

		return true;
	}

	// 사건 기록용 이름. 몬스터는 개체 이름이 없으니 종류로 적는다.
	//
	// MONSTER_SPECIES 와 짝을 맞춰 둔다 — 화면에 표범이 걸어다니는데 기록에
	// "초커" 라 적히면 로그가 거짓이 된다.
	const wchar_t* MonsterLabel(int kind)
	{
		switch (kind)
		{
		case 1:  return L"폐허표범";
		case 2:  return L"오염된 늑대";

		default: return L"숲살쾡이";
		}
	}

	// 액터의 월드 좌표를 화면 좌표로 옮긴다. 구체 액터마다 반복되는 계산이라 묶어 둔다.
	void ToScreen(const Actor& a, const RenderContext& ctx, float& sx, float& sy)
	{
		sx = ctx.originX + IsoScreenX(a.WorldX(), a.WorldY());
		sy = ctx.originY + IsoScreenY(a.WorldX(), a.WorldY(), a.WorldZ() * TILE_H);
	}

	// 액터마다 다른 값을 주되 프레임 사이에는 튀지 않는 잡값.
	float Wobble(float seed, float time, int salt)
	{
		return (float)(((int)(seed * 131.0f) + salt * 37 + (int)(time * 10.0f)) % 628) * 0.01f;
	}

	// 0~1. 확률 판정용 — Wobble 은 0~6.28 이라 그대로 쓰면 항상 참이 된다.
	float Wobble01(float seed, float time, int salt)
	{
		return Wobble(seed, time, salt) * 0.159155f;
	}

	// 시드에서 -0.25 ~ +0.25 를 뽑는다. 원형의 성향 중앙값을 개체별로 흩을 때 쓴다.
	float Spread(unsigned int seed, unsigned int salt)
	{
		unsigned int h = seed * 1664525u + salt * 1013904223u;

		h ^= h >> 15;
		h *= 2246822519u;
		h ^= h >> 13;

		return (float)(h % 1000u) * 0.0005f - 0.25f;
	}

	// 외형 팔레트 — 망토 / 피부 / 머리
	const PersonLook LOOKS[] =
	{
		{ { 0.30f, 0.29f, 0.40f }, { 0.76f, 0.62f, 0.49f }, { 0.20f, 0.16f, 0.13f }, 1.00f }, //  0 미렌
		{ { 0.34f, 0.29f, 0.19f }, { 0.70f, 0.55f, 0.41f }, { 0.36f, 0.33f, 0.28f }, 1.00f }, //  1 호드
		{ { 0.20f, 0.31f, 0.34f }, { 0.72f, 0.57f, 0.44f }, { 0.24f, 0.21f, 0.17f }, 1.00f }, //  2 펠
		{ { 0.46f, 0.31f, 0.34f }, { 0.80f, 0.66f, 0.52f }, { 0.30f, 0.19f, 0.11f }, 0.94f }, //  3 타마
		{ { 0.26f, 0.23f, 0.23f }, { 0.66f, 0.50f, 0.37f }, { 0.15f, 0.13f, 0.11f }, 1.06f }, //  4 고렌
		{ { 0.36f, 0.37f, 0.26f }, { 0.79f, 0.66f, 0.53f }, { 0.27f, 0.20f, 0.13f }, 0.74f }, //  5 닙
		{ { 0.33f, 0.26f, 0.31f }, { 0.74f, 0.54f, 0.44f }, { 0.31f, 0.28f, 0.25f }, 0.98f }, //  6 보스크
		{ { 0.22f, 0.21f, 0.26f }, { 0.73f, 0.60f, 0.48f }, { 0.55f, 0.53f, 0.50f }, 1.00f }, //  7 에드라
		{ { 0.40f, 0.28f, 0.22f }, { 0.77f, 0.62f, 0.48f }, { 0.28f, 0.22f, 0.16f }, 0.97f }, //  8 마르타
		{ { 0.24f, 0.28f, 0.32f }, { 0.71f, 0.57f, 0.44f }, { 0.18f, 0.16f, 0.14f }, 1.05f }, //  9 콜름
		{ { 0.28f, 0.34f, 0.25f }, { 0.78f, 0.64f, 0.50f }, { 0.34f, 0.26f, 0.15f }, 0.95f }, // 10 위나
		{ { 0.32f, 0.27f, 0.20f }, { 0.69f, 0.54f, 0.40f }, { 0.22f, 0.18f, 0.14f }, 1.02f }, // 11 도른
		{ { 0.42f, 0.36f, 0.24f }, { 0.80f, 0.67f, 0.54f }, { 0.24f, 0.17f, 0.11f }, 0.72f }, // 12 셀비
		{ { 0.27f, 0.26f, 0.28f }, { 0.74f, 0.63f, 0.53f }, { 0.62f, 0.61f, 0.58f }, 0.90f }, // 13 하르윈
		{ { 0.50f, 0.25f, 0.18f }, { 0.82f, 0.68f, 0.52f }, { 0.26f, 0.18f, 0.12f }, 1.02f }, // 14 플레이어
	};

	struct MonsterDef
	{
		int   hp;
		int   attack;
		int   xp;
		float speed;
		float aggro;
	};

	// 슬라임 / 초퍼 / 스피터
	const MonsterDef MONSTER_DEFS[3] =
	{
		{ 22,  5,  8, 1.5f,  7.0f },
		{ 38,  9, 16, 2.4f, 10.0f },
		{ 30, 12, 22, 1.8f, 12.0f },
	};
}

const PersonLook& LookAt(int index)
{
	if (index < 0 || index >= 15)
		index = 14;

	return LOOKS[index];
}


// ─────────────────────────────────────────────────────────────────────────
//  정적 배치물
// ─────────────────────────────────────────────────────────────────────────

PropActor::PropActor(const WorldObject& obj)
	: m_Obj(obj)
{
	x = obj.x;
	y = obj.y;
	z = 0.0f;

	m_Static = true;

	// 집처럼 큰 것은 밑동이 화면 밖이어도 지붕이 보인다. 여유를 크게 잡는다.
	cullPad = obj.height + 96.0f;
}

void PropActor::Render(const RenderContext& ctx) const
{
	float lit = Draw::LightAt(WorldX(), WorldY(), ctx.viewX, ctx.viewY);

	// ── 조립물 (건물) ──
	// 여러 조각을 쌓아 만든다. 건물은 돌리지 않는다 — 충돌 상자가 축 정렬이라
	// 돌리면 눈에 보이는 벽과 실제로 막히는 자리가 어긋난다.
	if (ctx.meshes != 0)
	{
		const std::vector<MeshPiece>& pieces = ctx.meshes->Building(m_Obj.type);

		for (size_t i = 0; i < pieces.size(); ++i)
		{
			const MeshPiece& pc = pieces[i];

			ctx.r->DrawMesh(pc.mesh, ctx.originX, ctx.originY,
			                WorldX() + pc.ox, WorldY() + pc.oy, pc.oz, pc.yaw,
			                1.0f, 1.0f, 1.0f, 1.0f, lit);
		}

		if (!pieces.empty())
			return;
	}

	// 메시가 있으면 그걸 세운다. 없으면 — 모닥불, 또는 Resource 를 찾지
	// 못했을 때 — 기존 2D 모델로 떨어진다. 리소스가 없어도 게임은 돈다.
	int mesh = (ctx.meshes != 0) ? ctx.meshes->ForObject(m_Obj.type) : -1;

	if (mesh >= 0)
	{
		// 같은 메시가 줄줄이 서면 격자처럼 보인다. variant 로 돌려 둔다.
		float yaw = (float)(m_Obj.variant % 628) * 0.01f;

		ctx.r->DrawMesh(mesh, ctx.originX, ctx.originY,
		                WorldX(), WorldY(), 0.0f, yaw,
		                ctx.meshes->ScaleForObject(m_Obj.type),
		                1.0f, 1.0f, 1.0f, lit);

		return;
	}

	float sx, sy;
	ToScreen(*this, ctx, sx, sy);

	Draw::Object(*ctx.r, *ctx.models, m_Obj, sx, sy, lit, ctx.time,
	             sigilTaken, sigilHighlight);
}


// ─────────────────────────────────────────────────────────────────────────
//  걷는 것들의 공통 뼈대
// ─────────────────────────────────────────────────────────────────────────

// 주의: 충돌은 월드 좌표로 판정한다. 이동하는 액터는 루트 바로 아래에 두어
// 로컬 좌표와 월드 좌표가 같게 유지한다. 부모에 매달면 이 판정이 어긋난다.
bool CharacterActor::MoveWithCollision(const World& world, float dx, float dy, float radius)
{
	float beforeX = x;
	float beforeY = y;

	// 축을 나눠 처리해야 벽을 따라 미끄러진다.
	if (dx != 0.0f && !world.Blocked(x + dx, y, radius))
		x += dx;

	if (dy != 0.0f && !world.Blocked(x, y + dy, radius))
		y += dy;

	return (fabsf(x - beforeX) + fabsf(y - beforeY)) > 0.0001f;
}

void CharacterActor::FaceByMovement(float dx, float dy)
{
	float screenDir = IsoScreenX(dx, dy);

	if (screenDir >  0.001f) facing =  1;
	if (screenDir < -0.001f) facing = -1;

	// 3D 메시용 실제 방향. 캐릭터 메시는 기본으로 게임 -Y 쪽을 본다
	// (glTF 전방 +Z → (x, -z, y) 변환의 결과), 그래서 그만큼 돌려 둔다.
	if (dx * dx + dy * dy > 1e-6f)
		m_Heading = atan2f(dx, -dy);
}

void CharacterActor::StepAnim(float dt, bool moving, float cycleSpeed)
{
	float target = moving ? 1.0f : 0.0f;

	m_WalkAmount += (target - m_WalkAmount) * Clamp01(dt * 9.0f);

	if (moving)
		m_WalkPhase += dt * cycleSpeed;
}


// ─────────────────────────────────────────────────────────────────────────
//  플레이어
// ─────────────────────────────────────────────────────────────────────────

PlayerActor::PlayerActor()
{
	cullPad = 128.0f;
}

void PlayerActor::Update(float dt, const UpdateContext& ctx)
{
	if (m_AttackCd  > 0.0f) m_AttackCd  -= dt;
	if (m_HurtFlash > 0.0f) m_HurtFlash -= dt * 2.5f;

	if (m_AttackAnim >= 0.0f)
	{
		m_AttackAnim += dt / PLAYER_SWING_TIME;

		// 날이 닿는 순간에 피해를 준다. 누른 순간이 아니다.
		if (SwingLanded(m_AttackAnim, m_HitPending))
		{
			m_HitPending = false;
			LandHit(ctx);
		}

		if (m_AttackAnim > 1.0f)
			m_AttackAnim = -1.0f;
	}

	if (frozen || ctx.paused)
	{
		StepAnim(dt, false);
		return;
	}

	// ── 이동 ──
	// 쿼터뷰에서는 화면 기준으로 걷는 느낌이 자연스럽다.
	// W = 화면 위쪽 = 월드 (-x, -y)
	float ix = 0.0f;
	float iy = 0.0f;

	if (Input::Held('w')) { ix -= 1.0f; iy -= 1.0f; }
	if (Input::Held('s')) { ix += 1.0f; iy += 1.0f; }
	if (Input::Held('a')) { ix -= 1.0f; iy += 1.0f; }
	if (Input::Held('d')) { ix += 1.0f; iy -= 1.0f; }

	float len    = sqrtf(ix * ix + iy * iy);
	bool  moving = false;

	if (len > 0.0001f && ctx.world != 0)
	{
		ix /= len;
		iy /= len;

		moving = MoveWithCollision(*ctx.world,
		                           ix * PLAYER_SPEED * dt,
		                           iy * PLAYER_SPEED * dt, BODY_R);

		FaceByMovement(ix, iy);
	}

	StepAnim(dt, moving);

	// ── 스킨 애니메이션 ──
	{
		float rate = 1.0f;

		int clip = -1;
		PickLocomotion(ctx.meshes, moving ? PLAYER_SPEED : 0.0f,
		               m_AttackAnim >= 0.0f, clip, rate);

		// 공격은 **진행도가 애니메이션을 끌고 간다.** m_AnimTime 을 그냥
		// 이어 쓰면 클립이 바뀌는 순간의 누적값이 그대로 남아 attack_01 이
		// 아무 위상에서 시작한다 — 칼이 닿는 그림과 피해 판정이 어긋난다.
		float sync = -1.0f;

		if (m_AttackAnim >= 0.0f && ctx.meshes != 0)
			sync = m_AttackAnim * ctx.meshes->ClipDuration(clip);

		AdvanceAnim(dt, clip, rate, sync,
		            m_Clip, m_AnimTime, m_PrevClip, m_PrevTime, m_Blend);
	}

	// ── 활 ──
	//
	// 저절로 쏜다. 적대하는 상대가 사거리에 들어오면 당기기 시작한다 —
	// 주민은 겨누지 않으므로 마을을 걸어다녀도 화살이 나가지 않는다.
	//
	// Shift 를 쥐고 Space 를 누르면 적대 판정을 끈다. 주민도 겨눈다 —
	// 살인이다. 실수로 쏘지 않도록 일부러 두 손을 쓰게 해 두었다.
	if (combatEnabled && m_AttackCd <= 0.0f)
	{
		bool murder = Input::Pressed(' ') && Input::Shift();

		Actor* target = PickTarget(ctx, murder);

		if (target != 0)
		{
			m_AimX    = target->WorldX();
			m_AimY    = target->WorldY();
			m_Rampage = murder;

			// 동료가 읽는다 — 같은 적을 노리게 하려고 남겨 둔다.
			m_Target = target;

			FaceByMovement(m_AimX - x, m_AimY - y);

			DoAttack();
		}
	}
}

// 사거리 안에서 겨눌 상대.
//
// 적대 판정을 거치므로 주민은 겨누지 않는다 — 이웃을 쏘려면 Shift 를 쥐어야
// 한다. 짐승은 **지금 나를 쫓는 것만** 자동으로 겨눈다. 지나가는 사슴까지
// 저절로 쏘면 들판이 비어 버린다.
Actor* PlayerActor::PickTarget(const UpdateContext& ctx, bool anyone) const
{
	if (ctx.scene == 0)
		return 0;

	std::vector<Actor*> around;
	ctx.scene->QueryNear(WorldX(), WorldY(), BOW_RANGE, ACTOR_GENERIC, around);

	Actor* best  = 0;
	float  bestD = BOW_RANGE * BOW_RANGE;

	for (size_t i = 0; i < around.size(); ++i)
	{
		Actor* a    = around[i];
		int    kind = a->Kind();
		bool   ok   = false;

		if (kind == ACTOR_MONSTER)
		{
			ok = !((MonsterActor*)a)->IsDying();
		}
		else if (kind == ACTOR_BEAST)
		{
			BeastActor* b = (BeastActor*)a;

			ok = !b->IsDying() && (anyone || b->Hunting());
		}
		else if (kind == ACTOR_NPC)
		{
			NpcActor* n = (NpcActor*)a;

			if (n->IsDying())
				continue;

			// 동료는 겨누지 않는다. Shift 를 쥐었어도 그렇다 — 가장 가까운
			// 사람이 제 동료라서 실수로 쏘게 되면 파티를 데리고 다닐 수 없다.
			if (n->InParty())
				continue;

			int theirs = (n->covertCultist && !n->revealed) ? (int)FC_NONE : n->Faction();

			ok = anyone || FactionHostile((int)FC_PARTY, theirs);
		}

		if (!ok)
			continue;

		float dx = a->WorldX() - WorldX();
		float dy = a->WorldY() - WorldY();
		float d2 = dx * dx + dy * dy;

		if (d2 >= bestD)
			continue;

		bestD = d2;
		best  = a;
	}

	return best;
}

// 활을 당기기 시작한다. 화살은 다 당긴 뒤에 나간다 (LandHit).
void PlayerActor::ForgetActor(const Actor* gone)
{
	if (m_Target == gone)
		m_Target = 0;
}

void PlayerActor::DoAttack()
{
	m_AttackCd   = ATTACK_COOLDOWN;
	m_AttackAnim = 0.0f;
	m_HitPending = true;
}

// 다 당겼다 — 화살이 나간다.
//
// 겨눈 자리는 당기기 시작할 때 베껴 두었다. 그사이 상대가 움직였으면 빗나간다.
// 활은 그런 무기다.
void PlayerActor::LandHit(const UpdateContext& ctx)
{
	if (ctx.scene == 0 || ctx.stats == 0)
		return;

	int damage = ctx.stats->attack + (int)(ctx.time * 13.0f) % 4;

	// Shift 를 쥐고 쏘면 적대 판정을 끈다. 주민도 맞는다 — 살인이다.
	// 실수로 쏘지 않도록 일부러 두 손을 쓰게 해 두었다.
	ShootArrow(ctx, WorldX(), WorldY(), m_AimX, m_AimY,
	           damage, (int)FC_PARTY, true, m_Rampage);
}

void PlayerActor::Hurt(int amount, const UpdateContext& ctx, const wchar_t* attacker)
{
	if (ctx.stats == 0)
		return;

	int taken = amount - ctx.stats->defense;

	if (taken < 1)
		taken = 1;

	ctx.stats->hp -= taken;
	m_HurtFlash = 1.0f;

	if (ctx.stats->hp > 0)
		return;

	// 쓰러지면 입구에서 절반만 회복한 채로 다시 선다.
	ctx.stats->hp = ctx.stats->maxHp / 2;

	// 플레이어가 쓰러진 것은 마을의 공포와 무관하다 — 아무도 보지 못했다.
	if (ctx.hidden != 0)
		EventLog::Push(ctx.time, EV_PLAYER_DOWN, 0, attacker, L"플레이어", x, y, *ctx.hidden);

	if (ctx.world != 0)
	{
		x = ctx.world->SpawnX();
		y = ctx.world->SpawnY();
	}

	respawned = true;
}

void PlayerActor::Render(const RenderContext& ctx) const
{
	float sx, sy;
	ToScreen(*this, ctx, sx, sy);

	const float lit = 1.0f;

	// ── 스킨 메시 ──
	//
	// 포즈를 여기서 만든다 — Render 는 보이는 액터만 불리므로, NPC 115 명이
	// 아니라 화면에 든 스무 명 남짓만 본을 돌린다.
	if (ctx.meshes != 0 && ctx.meshes->HasHumanoid())
	{
		// 처음 그릴 때 한 번 정한다. 플레이어는 전용 프리셋이 따로 있다.
		if (m_LookIndex < 0)
		{
			m_LookIndex = ctx.meshes->FindLook("player");

			if (m_LookIndex < 0)
				m_LookIndex = ctx.meshes->LookCount() - 1;
		}

		const CharacterLook& look = ctx.meshes->Look(m_LookIndex);

		if (!look.parts.empty())
		{
			if (!m_PoseReady)
				m_PoseReady = m_Pose.Init(ctx.meshes->Humanoid(), 0);

			if (m_PoseReady)
			{
				SamplePose(m_Pose, ctx.meshes->Humanoid(), m_Clip, m_AnimTime,
				           m_PrevClip, m_PrevTime, m_Blend);

				// 플레이어도 맞으면 붉게 물든다. 전에는 아무 표시가 없어서
				// 체력 막대를 보지 않으면 맞은 줄도 몰랐다.
				float tint[3];
				HurtTint(m_HurtFlash, tint);

				ctx.r->DrawSkinned(&look.parts[0], (int)look.parts.size(),
				                   ctx.originX, ctx.originY,
				                   WorldX(), WorldY(), 0.0f, Heading(), 1.0f,
				                   m_Pose.Matrices(), m_Pose.JointCount(),
				                   look.slotColors, lit, tint);

				// 플레이어는 활을 든다. 전투가 열린 곳에서만 꺼낸다.
				if (combatEnabled)
					RenderSocketBow(ctx, m_Pose, WorldX(), WorldY(), Heading(), lit);

				return;
			}
		}
	}

	const PersonLook& look = LookAt(14);

	Draw::Person(*ctx.r, *ctx.models, sx, sy, 1.0f, ctx.time, look,
	             facing, WalkPhase(), WalkAmount(), Seed(), true);

	// 플레이어는 검을 들지 않는다 — 활로 바뀌었다. 2D 대체 경로에는 활
	// 그림이 없으므로 아무것도 그리지 않는다. 메시가 없을 때만 타는 길이다.
}


// ─────────────────────────────────────────────────────────────────────────
//  마을 사람
// ─────────────────────────────────────────────────────────────────────────

NpcActor::NpcActor(const wchar_t* name, int dialogueSet, int witnessId, int look, float wander)
	: m_Name(name)
	, m_DialogueSet(dialogueSet)
	, m_WitnessId(witnessId)
	, m_Look(look)
	, m_Wander(wander)
{
	cullPad = 120.0f;
}

// 휘두른 칼이 닿았다.
//
// 표적은 **지금 다시 읽는다.** 휘두르기를 시작한 뒤 상대가 죽었으면
// Scene::Reap 이 ForgetActor 로 m_Threat 를 비워 두었으므로 그냥 빗나간다 —
// 시작할 때 포인터를 복사해 두면 그 정리를 피해 가 버린다.
void NpcActor::LandSwing(const UpdateContext& ctx)
{
	if (m_Threat == 0)
		return;

	int damage = 2 + (int)(m_Traits.aggression * 4.0f) + m_WeaponLevel;

	if (m_Threat->Kind() == ACTOR_PLAYER && ctx.player != 0)
	{
		ctx.player->Hurt(damage, ctx, m_Name);
	}
	else if (m_Threat->Kind() == ACTOR_NPC)
	{
		NpcActor* victim = (NpcActor*)m_Threat;

		if (victim->TakeHit(damage, x, y, ctx, m_Name, EV_KILL))
			m_Threat = 0;
	}
}

bool NpcActor::KnowsRumor(unsigned int id) const
{
	for (int i = 0; i < RUMOR_CAP; ++i)
		if (rumor[i] == id)
			return true;

	return false;
}

// 가장 오래된 것을 밀어내고 새것을 앞에 넣는다.
// 사람은 들은 지 오래된 이야기부터 잊는다.
void NpcActor::LearnRumor(unsigned int id)
{
	if (id == 0 || KnowsRumor(id))
		return;

	for (int i = RUMOR_CAP - 1; i > 0; --i)
		rumor[i] = rumor[i - 1];

	rumor[0] = id;
}

void NpcActor::SetHome(float hx, float hy)
{
	x = m_HomeX = m_TargetX = m_CampX = hx;
	y = m_HomeY = m_TargetY = m_CampY = hy;
}

// 원형이 중앙값을 주고 시드가 개체차를 만든다 (STORY.md §2-5-1).
// 같은 산적이라도 겁 많은 놈과 없는 놈이 섞여야 무리가 살아 보인다.
void NpcActor::SetupFrom(int archetype, unsigned int seed)
{
	const ArchetypeDef& def = ArchetypeInfo(archetype);

	m_Archetype = archetype;
	m_Faction   = def.faction;
	m_Motive    = def.motive;
	m_Sight     = def.sight;
	m_Armed     = def.armed;
	m_Wander    = def.wander;

	m_MaxHp = def.hp;
	m_Hp    = def.hp;

	// 무장한 쪽의 절반이 활을 든다. 시드로 갈라서 회차마다 구성이 달라진다 —
	// 비무장(주민·농부·성직자)은 애초에 싸우지 않으므로 해당 없다.
	m_Ranged = m_Armed && (((seed >> 7) & 1u) != 0u);

	// 주머니를 처음부터 채워 둔다. 무기를 든 쪽이 두껍다 — 산적·자경단·병사다.
	// 죽을 때 굴리지 않고 **들고 있는 값을 그대로 떨어뜨린다.**
	m_Purse = m_Armed ? (4 + (int)((seed >> 11) % 9u))
	                  : (int)((seed >> 11) % 4u);

	m_Traits.faith      = Clamp01(def.faith      + Spread(seed, 1));
	m_Traits.fear       = Clamp01(def.fear       + Spread(seed, 2));
	m_Traits.aggression = Clamp01(def.aggression + Spread(seed, 3));
	m_Traits.loyalty    = Clamp01(def.loyalty    + Spread(seed, 4));

	// 첫 판단 시점을 개체마다 흩어 둔다. 안 그러면 서른 명이 같은 프레임에
	// 한꺼번에 주변을 훑는다.
	m_ThinkTimer = (float)(seed % 100) * 0.006f;
}

// R3 / R4 — 물든 자는 지워진 자를 보지 못한다 (§1-1, §14-4).
bool NpcActor::Perceives(const NpcActor* other) const
{
	if (other == 0)
		return false;

	return CanPerceive(isTuned, hasAnchor, other->isErased);
}

// §14-7 공격 발생 확률. 성인은 동기가 0 이라 어떤 상황에서도 0 이 나온다.
float NpcActor::AttackChance(const UpdateContext& ctx, bool targetAlone, int guards) const
{
	if (m_Motive <= 0.0f)
		return 0.0f;

	float opportunity = (ctx.night ? 1.5f : 1.0f) * (targetAlone ? 1.5f : 0.5f);
	float deterrence  = (float)guards * 0.2f;

	float p = m_Motive * (0.5f + m_Traits.aggression) * opportunity - deterrence;

	if (p < 0.0f) p = 0.0f;
	if (p > 0.9f) p = 0.9f;

	return p;
}

// 주변에서 적대 대상을 고른다.
//
// 매 프레임 돌리면 NPC 수 × 전체 액터 수만큼 훑게 된다. 개체마다 간격을 두고
// 드문드문 본다 — 사람도 사방을 매 순간 살피지는 않는다.
// 따라나선다.
//
// 세력을 FC_PARTY 로 바꾸는 것이 핵심이다. 그래야 산적이 동료를 적으로 보고,
// 플레이어의 화살이 같은 편이라 지나친다.
//
// 동기도 같이 올린다 — 주민은 동기가 0 이라 그대로 두면 적 앞에서도 손을
// 들지 않는다. 그리고 맨손으로 따라나서지 않게 무기를 들린다. 절반은 활이다.
void NpcActor::JoinParty(unsigned int seed)
{
	if (m_InParty)
		return;

	m_InParty    = true;
	m_WasFaction = m_Faction;
	m_WasMotive  = m_Motive;
	m_WasArmed   = m_Armed;

	m_Faction = FC_PARTY;

	// 동료가 겁을 덜 먹는다. 혼자일 때와 일행이 있을 때는 다르다.
	if (m_Motive < 0.5f)
		m_Motive = 0.5f;

	if (!m_Armed)
	{
		m_Armed  = true;
		m_Ranged = ((seed >> 5) & 1u) != 0u;
	}

	m_Threat = 0;
	m_State  = AG_CALM;
}

// 제 돈으로 무기를 벼린다.
//
// 플레이어의 지갑이 아니라 **동료 제 주머니에서 나간다.** 동료마다 가진 돈이
// 다르므로 누구를 먼저 벼려 줄지가 선택이 된다.
bool NpcActor::ForgeWeapon(int cost)
{
	if (cost <= 0 || m_Purse < cost)
		return false;

	m_Purse -= cost;
	++m_WeaponLevel;

	// 맨손이면 벼릴 것이 없다 — 무기부터 쥐여 준다.
	if (!m_Armed)
		m_Armed = true;

	return true;
}

void NpcActor::LeaveParty()
{
	if (!m_InParty)
		return;

	m_InParty = false;
	m_Faction = m_WasFaction;
	m_Motive  = m_WasMotive;

	// 빌려 준 무기는 거둔다. 원래 무장이었다면 그대로 둔다.
	if (!m_WasArmed)
		m_Armed = false;

	m_Threat = 0;
	m_State  = AG_CALM;
}

void NpcActor::JoinCovert()
{
	covertCultist = true;
	revealed      = false;

	m_Faction = ArchetypeInfo(AT_CULTIST).faction;
	m_Motive  = ArchetypeInfo(AT_CULTIST).motive;
}

void NpcActor::Retarget(const UpdateContext& ctx)
{
	m_Threat = 0;

	if (ctx.scene == 0)
		return;

	std::vector<Actor*> around;
	ctx.scene->QueryNear(WorldX(), WorldY(), m_Sight, ACTOR_GENERIC, around);

	// 자기 세력은 **숨기지 않는다.** 잠입 신도가 남들에게 주민으로 보이는 것과,
	// 자기가 누구를 적으로 아는 것은 다른 문제다. 여기를 FC_NONE 으로 두었더니
	// 숨은 신도가 수도회 병사도 적으로 보지 못해 영원히 아무것도 하지 않았다 —
	// 정체를 드러낼 일이 없으니 revealed 도 영원히 거짓이었다.
	//
	// 변장은 **상대 쪽을 읽을 때** 적용된다 (아래 theirFaction, 그리고 플레이어의 LandHit).
	int myFaction = m_Faction;

	Actor* best  = 0;
	float  bestD = m_Sight * m_Sight;

	for (size_t i = 0; i < around.size(); ++i)
	{
		Actor* a = around[i];

		if (a == this || !a->alive)
			continue;

		int kind = a->Kind();
		int theirFaction;

		if (kind == ACTOR_PLAYER)
		{
			// 사람을 벤 플레이어는 더 이상 이웃이 아니다. 자경단은 쫓고
			// 겁 많은 주민은 달아난다 — 그 판단은 아래 공식이 한다.
			theirFaction = (ctx.player != 0 && ctx.player->outlaw) ? (int)FC_BANDIT
			                                                       : (int)FC_PARTY;
		}
		else if (kind == ACTOR_MONSTER)
		{
			theirFaction = FC_MONSTER;
		}
		else if (kind == ACTOR_NPC)
		{
			NpcActor* n = (NpcActor*)a;

			if (n->IsDying() || !Perceives(n))
				continue;

			theirFaction = (n->covertCultist && !n->revealed) ? (int)FC_NONE : n->m_Faction;
		}
		else
		{
			continue;
		}

		if (!FactionHostile(myFaction, theirFaction))
			continue;

		float dx = a->WorldX() - WorldX();
		float dy = a->WorldY() - WorldY();
		float d2 = dx * dx + dy * dy;

		if (d2 > bestD)
			continue;

		bestD = d2;
		best  = a;
	}

	// 동료는 플레이어가 겨눈 적을 먼저 노린다.
	//
	// 가까운 쪽을 고르는 평소 규칙보다 이쪽이 앞선다 — "플레이어가 공격하면
	// 같이 공격한다" 는 것이 파티의 요점이다. 사거리 안에 있고 적대하는
	// 상대일 때만 따른다.
	if (m_InParty && ctx.player != 0)
	{
		Actor* lead = ctx.player->Target();

		if (lead != 0 && lead->alive)
		{
			float dx = lead->WorldX() - WorldX();
			float dy = lead->WorldY() - WorldY();

			if (dx * dx + dy * dy < m_Sight * m_Sight * 2.25f)
				best = lead;
		}
	}

	if (best == 0)
		return;

	m_Threat = best;

	// 대상이 혼자인가 — 곁에 일행이 있으면 기회 점수가 절반이 된다.
	// 그리고 그 곁에 **무장한 보호자**가 있는가.
	int companions = 0;
	int guards     = 0;

	for (size_t i = 0; i < around.size(); ++i)
	{
		Actor* a = around[i];

		if (a == best || a == this || !a->alive || a->Kind() != ACTOR_NPC)
			continue;

		float dx = a->WorldX() - best->WorldX();
		float dy = a->WorldY() - best->WorldY();

		if (dx * dx + dy * dy >= 9.0f)
			continue;

		++companions;

		// 억지력은 **상대 편**의 무장한 이웃이다.
		//
		// 전에는 내 사거리 안에서 "나와 적대하지 않는" 무장 액터를 셌다 —
		// 그러면 제 편이 많을수록 손을 멈췄다. 뒤집힌 부호였다. 성소에 신도
		// 넷과 병사 둘을 세워 보고 알았다: 신도는 서로를 억지력으로 세어
		// AttackChance 가 음수가 되고, 아무도 싸우지 않았다.
		//
		// 이제 마을 자경단이 주민을 지키고(산적이 멈칫한다), 병사가 병사를
		// 지킨다 — §14-7 의 주석이 비로소 맞는 말이 된다.
		NpcActor* n = (NpcActor*)a;

		int theirs = (n->covertCultist && !n->revealed) ? (int)FC_NONE : n->m_Faction;

		if (n->m_Armed && FactionHostile(myFaction, theirs))
			++guards;
	}

	// 해칠 마음이 있으면 덤비고, 없으면 겁에 따라 달아나거나 지켜보기만 한다.
	float chance = AttackChance(ctx, companions < 2, guards);

	if (chance > 0.0f && Wobble01(m_Seed, ctx.time, 23) < chance)
	{
		// 손을 드는 순간 가면이 벗겨진다.
		if (covertCultist)
			revealed = true;

		m_State = AG_HOSTILE;
	}
	else if (m_Motive <= 0.0f && m_Traits.fear > 0.45f)
		m_State = AG_FLEE;
	else
		m_State = AG_ALERT;

	m_StateTimer = 0.0f;
}

void NpcActor::ForgetActor(const Actor* gone)
{
	if (m_Threat != gone)
		return;

	m_Threat = 0;
	m_State  = AG_CALM;
}

// 쓰러진 자리에 남는 것.
//
// 전에는 아무것도 남지 않았다 — 산적을 베도 동전도 경험치도 없었다. 사람형
// 적이 주된 상대인데 보상이 통째로 빠져 있었다.
//
// 경험치 구슬은 **플레이어가 죽인 경우에만** 떨어진다. 아무나 죽어도 구슬이
// 나오면 산적의 습격을 구경하며 레벨을 올릴 수 있다. 주머니는 누가 죽였든
// 남는다 — 시체를 뒤지는 것은 전장에서 할 수 있는 일이다.
//
// 살인(EV_MURDER)에는 아무것도 주지 않는다. 이웃을 벤 대가는 이미 공포도와
// 무법자 낙인으로 치르고 있고, 거기에 보상까지 얹을 이유가 없다.
void NpcActor::DropLoot(const UpdateContext& ctx, int eventKind)
{
	if (ctx.scene == 0 || eventKind == EV_MURDER)
		return;

	// 들고 있던 것을 떨어뜨린다. 주머니가 비었으면 아무것도 안 나온다 —
	// 동료로 데려가 무기를 벼려 줬다면 그만큼 덜 나오는 게 맞다.
	int coins = m_Purse;

	if (coins > 0)
	{
		PickupActor* purse = new PickupActor(PICKUP_COIN, coins, m_Seed + 1.0f);
		purse->x = x + 0.35f;
		purse->y = y - 0.25f;
		ctx.scene->Add(purse);
	}

	if (eventKind != EV_PLAYER_KILL)
		return;

	// 질긴 상대일수록, 해칠 마음이 컸던 상대일수록 많이 준다.
	int xp = ArchetypeInfo(m_Archetype).hp / 2 + (int)(m_Motive * 12.0f);

	PickupActor* orb = new PickupActor(PICKUP_XP, xp, m_Seed);
	orb->x = x;
	orb->y = y;
	ctx.scene->Add(orb);
}

bool NpcActor::TakeHit(int amount, float fromX, float fromY, const UpdateContext& ctx,
                       const wchar_t* attacker, int eventKind)
{
	if (m_DeathTimer > 0.0f || !alive)
		return false;

	// T0/T1 은 스토리의 기둥이라 쓰러지지 않는다 (§2-5).
	if (tier == TIER_T0 || tier == TIER_T1)
	{
		m_HurtFlash = 1.0f;
		return false;
	}

	m_Hp -= amount;
	m_HurtFlash = 1.0f;

	// 맞으면 때린 쪽을 본다.
	FaceByMovement(fromX - x, fromY - y);

	if (m_Hp > 0)
	{
		// 싸울 줄 모르고 겁까지 많으면 그대로 달아난다.
		m_State      = (m_Motive <= 0.0f && m_Traits.fear > 0.35f) ? AG_FLEE : AG_HOSTILE;

		if (covertCultist && m_State == AG_HOSTILE)
			revealed = true;
		m_StateTimer = 0.0f;

		return false;
	}

	m_DeathTimer = 0.8f;
	m_State      = AG_CALM;

	DropLoot(ctx, eventKind);

	// ── 사망의 파급 (§14-5) ──
	// 지워진 자의 죽음은 아무 파문도 남기지 않는다 (R6). 기억되지 않으니까.
	if (ctx.hidden != 0 && !isErased)
	{
		// 신도가 줄면 교단 세력도 준다 (§13-2). 세력은 소문과 무관하게 즉시 반영된다 —
		// 머릿수가 줄어든 것은 아무도 몰라도 사실이기 때문이다.
		if (m_Faction == FC_CHOIR)
		{
			ctx.hidden->choir -= 3;

			if (ctx.hidden->choir < 0)
				ctx.hidden->choir = 0;
		}

		// 공포도는 여기서 올리지 않는다. 사건은 소문이 되어 사람을 타고 퍼지고,
		// 닿은 마을에서만 오른다 (§14-6). 마을 한복판의 살인은 산적의 습격보다
		// 깊게 남는다 — "누가 죽었다" 가 아니라 "누구든 죽을 수 있다" 가 되기 때문이다.
		int weight = (eventKind == EV_MURDER) ? 16 : 8;

		EventLog::Push(ctx.time, eventKind, weight, attacker, m_Name, x, y, *ctx.hidden);
	}

	return true;
}

void NpcActor::Update(float dt, const UpdateContext& ctx)
{
	if (m_HurtFlash > 0.0f) m_HurtFlash -= dt * 3.0f;
	if (m_SwingCd   > 0.0f) m_SwingCd   -= dt;
	if (m_ShotCd    > 0.0f) m_ShotCd    -= dt;

	if (m_SwingAnim >= 0.0f)
	{
		m_SwingAnim += dt / NPC_SWING_TIME;

		if (SwingLanded(m_SwingAnim, m_HitPending))
		{
			m_HitPending = false;
			LandSwing(ctx);
		}

		if (m_SwingAnim > 1.0f)
			m_SwingAnim = -1.0f;
	}

	// 쓰러지는 중이면 가라앉다가 사라진다.
	if (m_DeathTimer > 0.0f)
	{
		m_DeathTimer -= dt;

		if (m_DeathTimer <= 0.0f)
			alive = false;

		return;
	}

	// 말을 거는 중이면 가만히 서서 플레이어 쪽을 본다.
	if (talking)
	{
		StepAnim(dt, false);
		FaceByMovement(ctx.playerX - x, ctx.playerY - y);

		return;
	}

	if (ctx.paused || ctx.world == 0)
	{
		StepAnim(dt, false);
		return;
	}

	m_StateTimer += dt;
	m_ThinkTimer -= dt;

	if (m_ThinkTimer <= 0.0f)
	{
		Retarget(ctx);

		// 겁이 많을수록 자주 두리번거린다.
		m_ThinkTimer = 0.45f + (1.0f - m_Traits.fear) * 0.5f;
	}

	// 표적이 사라졌으면 일상으로 돌아온다.
	if (m_Threat != 0 && !m_Threat->alive)
	{
		m_Threat = 0;
		m_State  = AG_CALM;
	}

	if (m_Threat == 0 && m_State != AG_CALM && m_StateTimer > 2.0f)
		m_State = AG_CALM;

	bool moving = false;

	switch (m_State)
	{

	// ── 일상 — 집 주변을 배회한다 ──
	case AG_CALM:
	{
		// ── 동료 ──
		//
		// 플레이어를 따라간다. 습격 주기도 마을 순회도 하지 않는다 —
		// 따라나선 사람은 제 일을 접은 것이다.
		if (m_InParty)
		{
			float dx = ctx.playerX - x;
			float dy = ctx.playerY - y;
			float d  = sqrtf(dx * dx + dy * dy);

			if (d > FOLLOW_NEAR)
			{
				float rush  = (d > FOLLOW_FAR) ? 4.4f : 2.2f;
				float step  = NPC_SPEED * rush * dt;

				moving = MoveWithCollision(*ctx.world, dx / d * step, dy / d * step,
				                           BODY_R * 0.8f);

				if (moving)
					FaceByMovement(dx, dy);
			}
			else
			{
				// 붙었으면 그 자리에서 서성인다. 플레이어를 중심으로 둔다.
				m_WaitTimer -= dt;

				if (m_WaitTimer <= 0.0f)
				{
					float a = Wobble(m_Seed, ctx.time, 3);

					m_TargetX = ctx.playerX + cosf(a) * 1.6f;
					m_TargetY = ctx.playerY + sinf(a) * 1.6f;

					m_WaitTimer = 1.6f + Wobble(m_Seed, ctx.time, 11) * 0.5f;
				}

				float tx = m_TargetX - x;
				float ty = m_TargetY - y;
				float td = sqrtf(tx * tx + ty * ty);

				if (td > 0.2f)
				{
					float step = NPC_SPEED * dt;

					moving = MoveWithCollision(*ctx.world, tx / td * step, ty / td * step,
					                           BODY_R * 0.8f);

					if (moving)
						FaceByMovement(tx, ty);
				}
			}

			break;
		}

		// 산적은 한곳에 머물지 않는다. 야영지와 사람 사는 쪽을 오간다.
		// 공포도가 높을수록 더 깊이 내려온다 — 마을이 움츠러든 만큼 대담해진다.
		if (m_Archetype == AT_BANDIT)
		{
			m_RaidTimer -= dt;

			if (m_RaidTimer <= 0.0f)
			{
				m_Raiding = !m_Raiding;

				if (m_Raiding)
				{
					float boldness = BANDIT_RAID_MIN;

					if (ctx.hidden != 0)
						boldness += (float)ctx.hidden->FearMax() * 0.005f;

					if (boldness > BANDIT_RAID_MAX)
						boldness = BANDIT_RAID_MAX;

					// 야영지에서 가장 가까운 마을 쪽으로 내려간다.
					const VillageDef& v = VILLAGES[NearestVillage(m_CampX, m_CampY)];

					m_HomeX = m_CampX + (v.x - m_CampX) * boldness;
					m_HomeY = m_CampY + (v.y - m_CampY) * boldness;

					m_RaidTimer = 45.0f + Wobble(m_Seed, ctx.time, 5) * 5.0f;
				}
				else
				{
					m_HomeX = m_CampX;
					m_HomeY = m_CampY;

					m_RaidTimer = 25.0f + Wobble(m_Seed, ctx.time, 9) * 5.0f;
				}

				// 새 목적지를 바로 뽑게 한다.
				m_WaitTimer = 0.0f;
			}
		}

		// 상인은 마을 사이를 오간다. 소문이 건너 마을로 넘어가는 유일한 길이다 (§14-6).
		//
		// 걸어서 옮긴다 — 도착할 때까지 저쪽 마을은 아무것도 모른다.
		// 이웃 마을까지 90타일 남짓이라 한 번 건너는 데 20초쯤 걸린다.
		if (m_Archetype == AT_MERCHANT && homeVillage >= 0)
		{
			m_TravelTimer -= dt;

			if (m_TravelTimer <= 0.0f)
			{
				int step = 1 + (int)(Wobble(m_Seed, ctx.time, 17) * 0.6f) % (VILLAGE_COUNT - 1);
				int dest = (homeVillage + step) % VILLAGE_COUNT;

				m_HomeX = VILLAGES[dest].x + Wobble(m_Seed, ctx.time, 19) - 3.0f;
				m_HomeY = VILLAGES[dest].y + Wobble(m_Seed, ctx.time, 23) - 3.0f;

				homeVillage = dest;

				// 도착해서 한참 머물다가 다시 떠난다.
				m_TravelTimer = 45.0f + Wobble(m_Seed, ctx.time, 29) * 6.0f;
				m_WaitTimer   = 0.0f;
			}
		}

		m_WaitTimer -= dt;

		if (m_WaitTimer <= 0.0f)
		{
			float a = Wobble(m_Seed, ctx.time, 3);
			float r = m_Wander * (0.35f + 0.65f * Clamp01(Wobble(m_Seed, ctx.time, 7) * 0.16f));

			m_TargetX = m_HomeX + cosf(a) * r;
			m_TargetY = m_HomeY + sinf(a) * r;

			m_WaitTimer = 2.4f + Wobble(m_Seed, ctx.time, 11);
		}

		float dx = m_TargetX - x;
		float dy = m_TargetY - y;
		float d  = sqrtf(dx * dx + dy * dy);

		if (d > 0.12f)
		{
			float step = NPC_SPEED * dt;

			moving = MoveWithCollision(*ctx.world, dx / d * step, dy / d * step, BODY_R * 0.8f);

			// 벽에 막혀 제자리면 다음 목적지를 새로 뽑는다.
			if (!moving)
				m_WaitTimer = 0.0f;
			else
				FaceByMovement(dx, dy);
		}

		break;
	}

	// ── 경계 — 멈춰 서서 지켜본다 ──
	case AG_ALERT:
	{
		if (m_Threat != 0)
			FaceByMovement(m_Threat->WorldX() - x, m_Threat->WorldY() - y);

		break;
	}

	// ── 적대 — 다가간다 ──
	case AG_HOSTILE:
	{
		if (m_Threat == 0)
		{
			m_State = AG_CALM;
			break;
		}

		float dx = m_Threat->WorldX() - x;
		float dy = m_Threat->WorldY() - y;
		float d  = sqrtf(dx * dx + dy * dy);

		// 활을 들었으면 다가가지 않는다. 사거리 안에 들어오면 멈춰 서서 쏜다.
		if (m_Ranged && d < BOW_RANGE && d > 1.2f)
		{
			FaceByMovement(dx, dy);

			if (m_ShotCd <= 0.0f)
			{
				m_ShotCd = BOW_COOLDOWN;

				int damage = 2 + (int)(m_Traits.aggression * 3.0f) + m_WeaponLevel;

				ShootArrow(ctx, x, y, m_Threat->WorldX(), m_Threat->WorldY(),
				           damage, m_Faction, false);
			}

			break;
		}

		if (d < 1.05f)
		{
			m_State      = AG_ATTACK;
			m_StateTimer = 0.0f;

			FaceByMovement(dx, dy);
		}
		else if (d > m_Sight * 1.6f)
		{
			// 놓쳤다.
			m_Threat = 0;
			m_State  = AG_CALM;
		}
		else
		{
			float step = NPC_SPEED * 1.7f * dt;

			moving = MoveWithCollision(*ctx.world, dx / d * step, dy / d * step, BODY_R * 0.8f);

			if (moving)
				FaceByMovement(dx, dy);
		}

		break;
	}

	// ── 공격 ──
	case AG_ATTACK:
	{
		if (m_Threat == 0)
		{
			m_State = AG_CALM;
			break;
		}

		float dx = m_Threat->WorldX() - x;
		float dy = m_Threat->WorldY() - y;
		float d  = sqrtf(dx * dx + dy * dy);

		if (d > 1.35f)
		{
			m_State = AG_HOSTILE;
			break;
		}

		FaceByMovement(dx, dy);

		// 휘두르기만 시작한다. 피해는 날이 닿을 때(LandSwing) 들어간다.
		if (m_SwingCd <= 0.0f)
		{
			m_SwingCd    = 1.1f;
			m_SwingAnim  = 0.0f;
			m_HitPending = true;
		}

		break;
	}

	// ── 도주 ──
	case AG_FLEE:
	{
		if (m_Threat == 0)
		{
			m_State = AG_CALM;
			break;
		}

		float dx = x - m_Threat->WorldX();
		float dy = y - m_Threat->WorldY();
		float d  = sqrtf(dx * dx + dy * dy);

		if (d > m_Sight * 1.4f)
		{
			m_Threat = 0;
			m_State  = AG_CALM;

			break;
		}

		if (d > 0.01f)
		{
			float step = NPC_SPEED * 1.5f * dt;

			moving = MoveWithCollision(*ctx.world, dx / d * step, dy / d * step, BODY_R * 0.8f);

			if (moving)
				FaceByMovement(dx, dy);
		}

		break;
	}

	}

	StepAnim(dt, moving);

	// ── 스킨 애니메이션 ──
	{
		float rate = 1.0f;
		float spd  = moving ? ((m_State == AG_HOSTILE) ? NPC_SPEED * 1.7f : NPC_SPEED) : 0.0f;

		int clip = -1;
		PickLocomotion(ctx.meshes, spd, m_SwingAnim >= 0.0f, clip, rate);

		// 공격은 **진행도가 애니메이션을 끌고 간다.** m_AnimTime 을 그냥
		// 이어 쓰면 클립이 바뀌는 순간의 누적값이 그대로 남아 attack_01 이
		// 아무 위상에서 시작한다 — 칼이 닿는 그림과 피해 판정이 어긋난다.
		float sync = -1.0f;

		if (m_SwingAnim >= 0.0f && ctx.meshes != 0)
			sync = m_SwingAnim * ctx.meshes->ClipDuration(clip);

		AdvanceAnim(dt, clip, rate, sync,
		            m_Clip, m_AnimTime, m_PrevClip, m_PrevTime, m_Blend);
	}
}

void NpcActor::Render(const RenderContext& ctx) const
{
	float sx, sy;
	ToScreen(*this, ctx, sx, sy);

	// 쓰러지는 중이면 가라앉는다.
	float sink = (m_DeathTimer > 0.0f) ? (1.0f - m_DeathTimer / 0.8f) * 7.0f : 0.0f;

	float lit = Draw::LightAt(WorldX(), WorldY(), ctx.viewX, ctx.viewY);

	// 맞은 직후의 표시. 2D 경로는 밝기만 올려 하얗게 뜨지만, 메시 경로는
	// 아래에서 붉은 틴트를 쓴다 — 밝기만으로는 "맞았다" 로 읽히지 않는다.
	float litFlash = lit + ((m_HurtFlash > 0.0f) ? m_HurtFlash * 0.7f : 0.0f);

	// ── 스킨 메시 ──
	//
	// 포즈를 여기서 만든다 — Render 는 보이는 액터만 불리므로, NPC 115 명이
	// 아니라 화면에 든 스무 명 남짓만 본을 돌린다.
	// 쓰러지는 중에도 **같은 경로로** 그린다. 2D 로 떨어뜨려 두었더니 죽는
	// 순간 사람이 다른 사람으로 바뀌는 것처럼 보였다 — 메시로 서 있던 자가
	// 갑자기 2D 파츠 인형이 됐다.
	//
	// 팩에 쓰러지는 클립이 없어서(humanoid 의 클립은 idle/walk/run/attack_01/
	// jump_*/turn_*뿐이다) 2D 가 하던 것과 같이 가라앉으며 어두워진다.
	if (ctx.meshes != 0 && ctx.meshes->HasHumanoid())
	{
		// 2D 팔레트 번호를 그대로 프리셋 번호로 쓴다. 카탈로그의 프리셋 순서가
		// 마을 주민 순서(미렌 · 호드 · 펠 …)와 같아서 그대로 맞는다.
		if (m_LookIndex < 0)
			m_LookIndex = m_Look % (ctx.meshes->LookCount() > 0 ? ctx.meshes->LookCount() : 1);

		const CharacterLook& look = ctx.meshes->Look(m_LookIndex);

		if (!look.parts.empty())
		{
			if (!m_PoseReady)
				m_PoseReady = m_Pose.Init(ctx.meshes->Humanoid(), 0);

			if (m_PoseReady)
			{
				SamplePose(m_Pose, ctx.meshes->Humanoid(), m_Clip, m_AnimTime,
				           m_PrevClip, m_PrevTime, m_Blend);

				// 가라앉는 만큼 높이를 내린다. 스프라이트는 화면 y 를 밀면
				// 되지만 메시는 월드 높이를 받으므로 픽셀을 타일로 되돌린다.
				float tint[3];
				HurtTint(m_HurtFlash, tint);

				ctx.r->DrawSkinned(&look.parts[0], (int)look.parts.size(),
				                   ctx.originX, ctx.originY,
				                   WorldX(), WorldY(), -sink / TILE_H,
				                   Heading(), 1.0f,
				                   m_Pose.Matrices(), m_Pose.JointCount(),
				                   look.slotColors, lit, tint);

				// 무장한 원형은 무기를 들고 있다 — 산적·자경단·병사·신도다.
				// 절반은 활이고 절반은 검이다. 쓰러지는 중에는 놓는다.
				if (m_Armed && m_DeathTimer <= 0.0f)
				{
					if (m_Ranged)
					{
						RenderSocketBow(ctx, m_Pose, WorldX(), WorldY(), Heading(), lit);
					}
					else
					{
						RenderSocketSword(ctx, m_Pose, WorldX(), WorldY(), Heading(),
						                  m_Clip, m_SwingAnim, m_AnimTime, lit);
					}
				}

				return;
			}
		}
	}

	const PersonLook& look = LookAt(m_Look);

	Draw::Person(*ctx.r, *ctx.models, sx, sy + sink, litFlash, ctx.time, look,
	             facing, WalkPhase(), WalkAmount(), Seed(), false);

	// 검을 든 쪽만 그린다. 궁수는 2D 활 그림이 없어 맨손으로 보인다 —
	// 메시가 없을 때만 타는 길이라 그대로 둔다.
	if (m_Armed && !m_Ranged && m_DeathTimer <= 0.0f)
		Draw::Sword(*ctx.r, sx, sy, look.scale, facing, m_SwingAnim, lit);
}


// ─────────────────────────────────────────────────────────────────────────

BeastActor::BeastActor(int beastKind)
	: m_BeastKind(beastKind)
{
	// 종류가 표의 범위를 넘으면 BEAST_SPECIES 를 넘겨 읽는다.
	if (m_BeastKind < 0 || m_BeastKind > BEAST_CROW)
		m_BeastKind = BEAST_CROW;

	m_Speed = (m_BeastKind == BEAST_WOLF) ? 2.2f
	        : (m_BeastKind == BEAST_DEER) ? 2.6f
	                                      : 1.6f;

	// 셋 다 플레이어를 공격한다. 다만 **먼저** 덤비는 거리가 다르다 —
	// 늑대는 보면 쫓고, 사슴은 바짝 붙으면 들이받고, 까마귀는 가까이서 쪼아
	// 댄다. 맞으면 셋 다 도망가지 않고 맞선다 (m_Provoked).
	switch (m_BeastKind)
	{
	case BEAST_WOLF:
		m_MaxHp = 14; m_Attack = 4; m_AggroRange = 10.0f;

		break;

	case BEAST_DEER:
		// 사슴이 가장 단단하다. 몸집이 크고 뿔이 있다.
		m_MaxHp = 20; m_Attack = 3; m_AggroRange = 3.2f;

		break;

	default:
		m_MaxHp = 6;  m_Attack = 2; m_AggroRange = 5.0f;

		break;
	}

	m_Hp = m_MaxHp;

	cullPad = 110.0f;
}

void BeastActor::SetHome(float hx, float hy)
{
	x = m_HomeX = m_TargetX = hx;
	y = m_HomeY = m_TargetY = hy;
}

// 늑대는 사슴을 쫓고 사슴은 늑대를 피한다.
//
// 예전에는 짐승의 모든 판단이 플레이어 거리에서 나왔다 — 늑대가 사슴 옆을
// 지나쳐도 아무 일이 없었다. 들판이 플레이어를 볼 때만 살아 있었다.
//
// 물지는 않는다. 짐승에게는 체력도 피해 판정도 없고, 사슴(2.6)이 늑대(2.2)
// 보다 빠르니 쫓아도 잡히지 않는다 — 들판을 가로지르는 추격으로 끝난다.
void BeastActor::ScanBeasts(const UpdateContext& ctx)
{
	m_OtherSeen = false;

	if (ctx.scene == 0 || m_BeastKind == BEAST_CROW)
		return;

	int   want  = (m_BeastKind == BEAST_WOLF) ? BEAST_DEER : BEAST_WOLF;
	float range = (m_BeastKind == BEAST_WOLF) ? 16.0f : 12.0f;

	std::vector<Actor*> around;
	ctx.scene->QueryNear(WorldX(), WorldY(), range, ACTOR_BEAST, around);

	float best = range * range;

	for (size_t i = 0; i < around.size(); ++i)
	{
		if (around[i] == this)
			continue;

		BeastActor* b = (BeastActor*)around[i];

		if (b->m_BeastKind != want)
			continue;

		float dx = b->WorldX() - WorldX();
		float dy = b->WorldY() - WorldY();
		float d2 = dx * dx + dy * dy;

		if (d2 >= best)
			continue;

		best        = d2;
		m_OtherX    = b->WorldX();
		m_OtherY    = b->WorldY();
		m_OtherSeen = true;
	}
}

// 사냥 — 짐승도 때릴 수 있다.
//
// 사건 기록을 남기지 않는다. 짐승을 잡는 것은 살인도 처치도 아니라 사냥이므로
// 마을의 공포도와 무법자 판정에 걸리지 않는다. 사람과 짐승을 같은 저울에
// 올리지 않는 것이 이 게임의 전제다.
bool BeastActor::TakeDamage(int amount, float fromX, float fromY, const UpdateContext& ctx)
{
	if (m_DeathTimer > 0.0f)
		return false;

	m_Hp -= amount;
	m_HurtFlash = 1.0f;

	// 한 번 맞으면 도망가지 않고 맞선다. 사슴도 그렇다 — 몰린 짐승이 더 위험하다.
	m_Provoked = true;
	m_Alert    = 1.0f;

	float dx = WorldX() - fromX;
	float dy = WorldY() - fromY;
	float d  = sqrtf(dx * dx + dy * dy);

	if (d > 0.01f)
	{
		m_KnockX = dx / d * 5.0f;
		m_KnockY = dy / d * 5.0f;
	}

	if (m_Hp > 0)
		return false;

	m_DeathTimer = 0.5f;
	DropLoot(ctx);

	return true;
}

// 이빨·뿔·부리가 닿았다. 표적은 플레이어뿐이다.
void BeastActor::Strike(const UpdateContext& ctx)
{
	if (ctx.player == 0)
		return;

	const wchar_t* who = (m_BeastKind == BEAST_WOLF) ? L"늑대"
	                   : (m_BeastKind == BEAST_DEER) ? L"사슴"
	                                                 : L"까마귀";

	ctx.player->Hurt(m_Attack, ctx, who);
}

// 고기와 가죽.
//
// 지금은 세기만 한다. 음식과 장비 업그레이드로 쓰는 것은 나중 일이다.
void BeastActor::DropLoot(const UpdateContext& ctx)
{
	if (ctx.scene == 0)
		return;

	int meat = 0;
	int hide = 0;

	switch (m_BeastKind)
	{
	case BEAST_DEER:  meat = 2; hide = 1;  break;
	case BEAST_WOLF:  meat = 1; hide = 1;  break;

	default:          meat = 1; hide = 0;  break;   // 까마귀 — 가죽이 안 나온다
	}

	if (meat > 0)
	{
		PickupActor* p = new PickupActor(PICKUP_MEAT, meat, m_Seed + 3.0f);
		p->x = x + 0.35f;
		p->y = y - 0.25f;
		ctx.scene->Add(p);
	}

	if (hide > 0)
	{
		PickupActor* p = new PickupActor(PICKUP_HIDE, hide, m_Seed + 4.0f);
		p->x = x - 0.35f;
		p->y = y + 0.25f;
		ctx.scene->Add(p);
	}
}

void BeastActor::Update(float dt, const UpdateContext& ctx)
{
	if (ctx.world == 0)
		return;

	if (m_HurtFlash > 0.0f) m_HurtFlash -= dt * 3.5f;
	if (m_AttackCd  > 0.0f) m_AttackCd  -= dt;

	if (m_SwingAnim >= 0.0f)
	{
		m_SwingAnim += dt / MONSTER_SWING_TIME;

		// 닿는 순간에 피해를 준다. 달려든 순간이 아니다.
		if (SwingLanded(m_SwingAnim, m_HitPending))
		{
			m_HitPending = false;
			Strike(ctx);
		}

		if (m_SwingAnim > 1.0f)
			m_SwingAnim = -1.0f;
	}

	// 쓰러지는 중이면 가라앉다가 사라진다.
	if (m_DeathTimer > 0.0f)
	{
		m_DeathTimer -= dt;

		if (m_DeathTimer <= 0.0f)
			alive = false;

		return;
	}

	// 맞아서 밀려나는 중인가. 조기 반환하지 않는다 — 아래 애니메이션 블록이
	// 클립을 돌리고 m_LookIndex 를 정하므로, 건너뛰면 그 프레임만 2D 로 떨어진다.
	bool knocked = (fabsf(m_KnockX) + fabsf(m_KnockY) > 0.01f);

	if (knocked)
	{
		MoveWithCollision(*ctx.world, m_KnockX * dt, m_KnockY * dt, BODY_R * 0.7f);

		m_KnockX *= 0.82f;
		m_KnockY *= 0.82f;
	}

	float dxp = ctx.playerX - x;
	float dyp = ctx.playerY - y;
	float toPlayer = sqrtf(dxp * dxp + dyp * dyp);

	// 종마다 사람을 의식하는 거리가 다르다.
	float notice = (m_BeastKind == BEAST_DEER) ? 13.0f
	             : (m_BeastKind == BEAST_WOLF) ? 10.0f
	                                           : 7.0f;

	float wantAlert = Clamp01((notice - toPlayer) / notice);
	m_Alert += (wantAlert - m_Alert) * Clamp01(dt * 2.5f);

	m_ScanTimer -= dt;

	if (m_ScanTimer <= 0.0f)
	{
		m_ScanTimer = 0.4f;
		ScanBeasts(ctx);
	}

	float toOther = 1e9f;
	float dxo = 0.0f, dyo = 0.0f;

	if (m_OtherSeen)
	{
		dxo     = m_OtherX - x;
		dyo     = m_OtherY - y;
		toOther = sqrtf(dxo * dxo + dyo * dyo);
	}

	// 멀어지면 흥분이 가라앉는다. 안 풀어 주면 한 번 맞은 사슴이 맵을 가로질러
	// 끝까지 따라온다.
	if (m_Provoked && toPlayer > m_AggroRange * 2.5f)
		m_Provoked = false;

	bool fleeing = false;
	bool hunting = false;

	// 플레이어에게 덤비는가.
	//
	// 한 번 맞으면(m_Provoked) 거리를 가리지 않고 맞선다 — 놓아 줄 거리까지는
	// 쫓는다. 맞지 않았으면 종별 거리 안에 들어왔을 때만 먼저 덤빈다.
	bool onPlayer = (toPlayer < (m_Provoked ? m_AggroRange * 2.5f : m_AggroRange))
	             && toPlayer > 0.01f;

	m_OnPlayer = onPlayer;

	if (onPlayer)
	{
		if (toPlayer > 0.95f)
		{
			m_TargetX = ctx.playerX;
			m_TargetY = ctx.playerY;

			hunting = true;
		}
		else
		{
			// 닿는 거리다. 멈춰 서서 문다.
			m_TargetX = x;
			m_TargetY = y;

			FaceByMovement(dxp, dyp);

			if (m_AttackCd <= 0.0f)
			{
				m_AttackCd   = 1.3f;
				m_SwingAnim  = 0.0f;
				m_HitPending = true;
			}
		}

		m_Alert = 1.0f;
	}
	// 사슴은 늑대를 사람보다 먼저 걱정한다 — 사람은 멀리 있을 수도 있다.
	else if (m_BeastKind == BEAST_DEER && toOther < 9.0f && toOther > 0.01f)
	{
		m_TargetX = x - dxo / toOther * 9.0f;
		m_TargetY = y - dyo / toOther * 9.0f;

		fleeing = true;

		// 늑대를 본 사슴은 사람을 볼 때처럼 긴장한다 — 걸음이 빨라진다.
		m_Alert = 1.0f;
	}
	else if (toPlayer < notice * 0.62f && m_BeastKind != BEAST_WOLF && toPlayer > 0.01f)
	{
		// 사슴과 까마귀는 달아난다.
		m_TargetX = x - dxp / toPlayer * 7.0f;
		m_TargetY = y - dyp / toPlayer * 7.0f;

		fleeing = true;
	}
	else if (toPlayer < notice * 0.45f && m_BeastKind == BEAST_WOLF && toPlayer > 0.01f)
	{
		// 늑대는 물러서되 등을 보이지 않는다 — 아주 가까울 때만 거리를 벌린다.
		m_TargetX = x - dxp / toPlayer * 3.5f;
		m_TargetY = y - dyp / toPlayer * 3.5f;
	}
	else if (m_BeastKind == BEAST_WOLF && m_OtherSeen && toOther > 1.2f)
	{
		// 늑대는 먹잇감 쪽으로 간다. 거점(m_Home)을 벗어나도 좋다 —
		// 사냥은 배회가 아니다.
		m_TargetX = m_OtherX;
		m_TargetY = m_OtherY;

		m_Alert = 1.0f;
		hunting = true;
	}
	else
	{
		m_WaitTimer -= dt;

		if (m_WaitTimer <= 0.0f)
		{
			float a = Wobble(m_Seed, ctx.time, 5);
			float r = 2.0f + Clamp01(Wobble(m_Seed, ctx.time, 13) * 0.16f) * 5.0f;

			m_TargetX = m_HomeX + cosf(a) * r;
			m_TargetY = m_HomeY + sinf(a) * r;

			m_WaitTimer = 2.0f + Wobble(m_Seed, ctx.time, 17);
		}
	}

	float dx = m_TargetX - x;
	float dy = m_TargetY - y;
	float d  = sqrtf(dx * dx + dy * dy);

	bool  moving   = false;
	float curSpeed = 0.0f;

	if (d > 0.15f && !knocked)
	{
		// 쫓는 쪽도 질주한다. 배회 속도(2.31)로는 사슴(5.2)을 두 걸음에
		// 놓쳐 추격이 보이지도 않는다. 4.4 면 따라붙지는 못해도 — 사슴이
		// 더 빠른 쪽이 맞다 — 들판을 가로지르는 추격으로 읽힌다.
		float speed = m_Speed * ((fleeing || hunting) ? 2.0f : (0.55f + m_Alert * 0.5f));
		float step  = speed * dt;

		moving = MoveWithCollision(*ctx.world, dx / d * step, dy / d * step, BODY_R * 0.7f);

		if (!moving)
		{
			m_WaitTimer = 0.0f;
		}
		else
		{
			FaceByMovement(dx, dy);

			// 걸음 클립을 고르는 데 쓴다. 벽에 막혀 못 움직였으면 0 이어야
			// 한다 — 안 그러면 제자리에서 달리는 시늉을 한다.
			curSpeed = speed;
		}
	}

	StepAnim(dt, moving, (m_BeastKind == BEAST_CROW) ? 13.0f : 11.0f);

	// ── 스킨 애니메이션 ──
	{
		ResolveCreature(ctx.meshes, BEAST_SPECIES[m_BeastKind], m_LookIndex);

		float rate = 1.0f;
		int   clip = -1;

		PickGait(ctx.meshes, CreatureFamilyOf(ctx.meshes, m_LookIndex),
		         curSpeed, false, clip, rate);

		AdvanceAnim(dt, clip, rate, -1.0f,
		            m_Clip, m_AnimTime, m_PrevClip, m_PrevTime, m_Blend);
	}
}

void BeastActor::Render(const RenderContext& ctx) const
{
	float sx, sy;
	ToScreen(*this, ctx, sx, sy);

	float lit = Draw::LightAt(WorldX(), WorldY(), ctx.viewX, ctx.viewY);

	// 쓰러지는 중이면 가라앉으며 어두워진다 — 몬스터와 같은 꼴이다.
	float sink = 0.0f;

	if (m_DeathTimer > 0.0f)
	{
		float t = Clamp01(m_DeathTimer / 0.5f);

		sink = (1.0f - t) * 8.0f;
		sy  += sink;
		lit *= t;
	}

	if (RenderCreature(ctx, m_Pose, m_PoseReady, m_LookIndex,
	                   WorldX(), WorldY(), Heading(), m_Clip, m_AnimTime,
	                   m_PrevClip, m_PrevTime, m_Blend, lit,
	                   -sink / TILE_H, m_HurtFlash))
		return;

	Draw::Beast(*ctx.r, *ctx.models, sx, sy, lit + m_HurtFlash * 0.7f,
	            ctx.time, m_BeastKind,
	            facing, WalkPhase(), WalkAmount(), m_Alert);
}


// ─────────────────────────────────────────────────────────────────────────
//  1레벨 몬스터
// ─────────────────────────────────────────────────────────────────────────

// 중간 보스의 이름. 종마다 하나씩 — 같은 놈을 두 번 만나도 같은 이름이다.
// 보스의 덩치. 1.8 배쯤이면 같은 종 옆에 서 있을 때 한눈에 다르다.
static const float BOSS_SIZE = 1.8f;

static const wchar_t* BOSS_NAMES[3] =
{
	L"굴을 파는 어미",
	L"채석장의 주인",
	L"이름을 잊은 것",
};

MonsterActor::MonsterActor(int monsterKind, bool boss)
	: m_MonsterKind(monsterKind)
{
	if (m_MonsterKind < 0 || m_MonsterKind > 2)
		m_MonsterKind = 0;

	const MonsterDef& def = MONSTER_DEFS[m_MonsterKind];

	m_Hp         = def.hp;
	m_MaxHp      = def.hp;
	m_Attack     = def.attack;
	m_XpReward   = def.xp;
	m_Speed      = def.speed;
	m_AggroRange = def.aggro;

	// 중간 보스. 같은 종인데 덩치와 맷집이 다르다.
	//
	// 공격력은 네 배까지 올리지 않는다 — 맷집으로 오래 버티게 하되 한 방에
	// 죽이지는 않는다. 그래야 활을 쏘며 물러나는 싸움이 된다.
	// 발은 오히려 **느리게** 한다. 도망칠 틈이 없으면 활이 무의미해진다.
	if (boss)
	{
		m_Boss     = true;
		m_BossName = BOSS_NAMES[m_MonsterKind];

		m_MaxHp      = def.hp * 5;
		m_Hp         = m_MaxHp;
		m_Attack     = def.attack + def.attack / 2;
		m_XpReward   = def.xp * 6;
		m_Speed      = def.speed * 0.82f;
		m_AggroRange = def.aggro + 4.0f;
	}

	cullPad = boss ? 170.0f : 110.0f;
}

bool MonsterActor::TakeDamage(int amount, float fromX, float fromY, const UpdateContext& ctx)
{
	if (m_DeathTimer > 0.0f)
		return false;

	m_Hp -= amount;
	m_HurtFlash = 1.0f;

	// 맞은 방향으로 밀려난다.
	float dx = WorldX() - fromX;
	float dy = WorldY() - fromY;
	float d  = sqrtf(dx * dx + dy * dy);

	if (d > 0.01f)
	{
		m_KnockX = dx / d * 5.5f;
		m_KnockY = dy / d * 5.5f;
	}

	if (m_Hp > 0)
		return false;

	m_DeathTimer = 0.5f;
	DropLoot(ctx);

	return true;
}

void MonsterActor::DropLoot(const UpdateContext& ctx)
{
	if (ctx.scene == 0)
		return;

	// 경험치 구슬은 반드시 떨어진다.
	PickupActor* orb = new PickupActor(PICKUP_XP, m_XpReward, m_Seed);
	orb->x = x;
	orb->y = y;
	ctx.scene->Add(orb);

	unsigned int roll = (unsigned int)(ctx.time * 1000.0f) + (unsigned int)(m_Seed * 71.0f);

	// 두 판정이 같은 주사위를 쓰고 있었다 — 회복약이 나오면 동전이 **반드시**
	// 같이 나왔다. 독립이어야 할 확률이 묶여 있었다. 한 번 섞어 갈라 쓴다.
	unsigned int roll2 = roll * 1664525u + 1013904223u;

	// 보스는 주머니를 쏟는다. 상점이 생겼으니 이게 곧 다음 강화다.
	if (m_Boss)
	{
		PickupActor* purse = new PickupActor(PICKUP_COIN, 60 + (int)(roll % 41u),
		                                     m_Seed + 1.0f);

		purse->x = WorldX();
		purse->y = WorldY();

		ctx.scene->Add(purse);
	}
	else if ((roll % 100u) < 45u)
	{
		PickupActor* coin = new PickupActor(PICKUP_COIN, 3 + (int)(roll % 7u), m_Seed + 1.0f);
		coin->x = x + 0.4f;
		coin->y = y - 0.3f;
		ctx.scene->Add(coin);
	}

	if (((roll2 >> 8) % 100u) < 18u)
	{
		PickupActor* potion = new PickupActor(PICKUP_POTION, 1, m_Seed + 2.0f);
		potion->x = x - 0.4f;
		potion->y = y + 0.3f;
		ctx.scene->Add(potion);
	}
}

void MonsterActor::ForgetActor(const Actor* gone)
{
	if (m_Target == gone)
		m_Target = 0;
}

// 사거리 안에서 가장 가까운 사람을 고른다.
//
// 예전에는 플레이어만 봤다. FactionHostile 은 몬스터를 전원과 적대로 두고
// NpcActor::Retarget 도 몬스터를 위협으로 잡는데, 몬스터 쪽이 플레이어만
// 보니 **주민이 때려도 반격하지 않았다.** 한쪽만 적대인 셈이었다.
void MonsterActor::Retarget(const UpdateContext& ctx)
{
	m_Target = 0;

	if (ctx.scene == 0)
		return;

	std::vector<Actor*> around;
	ctx.scene->QueryNear(WorldX(), WorldY(), m_AggroRange, ACTOR_GENERIC, around);

	float best = m_AggroRange * m_AggroRange;

	for (size_t i = 0; i < around.size(); ++i)
	{
		Actor* a = around[i];
		int    k = a->Kind();

		// 꿈의 부산물에게는 사람이면 누구든 먹잇감이다. 짐승은 건드리지 않는다 —
		// 짐승에게는 체력도 피해 판정도 없다.
		if (k != ACTOR_PLAYER && k != ACTOR_NPC)
			continue;

		if (k == ACTOR_NPC && ((NpcActor*)a)->IsDying())
			continue;

		float dx = a->WorldX() - WorldX();
		float dy = a->WorldY() - WorldY();
		float d2 = dx * dx + dy * dy;

		if (d2 >= best)
			continue;

		best     = d2;
		m_Target = a;
	}
}

// 이빨이 닿았다.
//
// 표적을 **지금 다시 읽는다.** 달려든 뒤 상대가 죽었으면 ForgetActor 가
// 비워 두었으므로 그냥 빗나간다.
void MonsterActor::Bite(const UpdateContext& ctx)
{
	if (m_Target == 0)
		return;

	if (m_Target->Kind() == ACTOR_PLAYER)
	{
		if (ctx.player != 0)
			ctx.player->Hurt(m_Attack, ctx, MonsterLabel(m_MonsterKind));
	}
	else if (m_Target->Kind() == ACTOR_NPC)
	{
		NpcActor* victim = (NpcActor*)m_Target;

		if (victim->TakeHit(m_Attack, x, y, ctx, MonsterLabel(m_MonsterKind), EV_KILL))
			m_Target = 0;
	}
}

void MonsterActor::Update(float dt, const UpdateContext& ctx)
{
	if (m_HurtFlash > 0.0f)
		m_HurtFlash -= dt * 3.5f;

	if (m_SwingAnim >= 0.0f)
	{
		m_SwingAnim += dt / MONSTER_SWING_TIME;

		// 이빨이 닿는 순간에 피해를 준다. 달려든 순간이 아니다.
		if (SwingLanded(m_SwingAnim, m_HitPending))
		{
			m_HitPending = false;
			Bite(ctx);
		}

		if (m_SwingAnim > 1.0f)
			m_SwingAnim = -1.0f;
	}

	// 죽는 중이면 가라앉다가 사라진다.
	if (m_DeathTimer > 0.0f)
	{
		m_DeathTimer -= dt;

		if (m_DeathTimer <= 0.0f)
			alive = false;

		return;
	}

	if (ctx.paused || ctx.world == 0)
		return;

	if (m_AttackCd > 0.0f)
		m_AttackCd -= dt;

	m_ThinkTimer -= dt;

	if (m_ThinkTimer <= 0.0f)
	{
		Retarget(ctx);

		m_ThinkTimer = 0.4f;
	}

	float dx = 0.0f, dy = 0.0f;
	float d  = 1e9f;

	if (m_Target != 0)
	{
		dx = m_Target->WorldX() - x;
		dy = m_Target->WorldY() - y;
		d  = sqrtf(dx * dx + dy * dy);

		// 달아난 상대는 놓는다. 재탐색 주기보다 넉넉히 둬야 사거리 경계에서
		// 붙었다 떨어졌다 하지 않는다.
		if (d > m_AggroRange * 1.4f)
		{
			m_Target = 0;
			d        = 1e9f;
		}
	}

	bool  moving   = false;
	float curSpeed = 0.0f;

	// 밀려나는 중이면 그것부터 처리한다.
	if (fabsf(m_KnockX) + fabsf(m_KnockY) > 0.01f)
	{
		MoveWithCollision(*ctx.world, m_KnockX * dt, m_KnockY * dt, BODY_R * 0.8f);

		m_KnockX *= 0.82f;
		m_KnockY *= 0.82f;

		moving = true;
	}
	else if (m_Target != 0)
	{
		if (d > 0.95f)
		{
			float step = m_Speed * dt;

			moving = MoveWithCollision(*ctx.world, dx / d * step, dy / d * step, BODY_R * 0.8f);

			if (moving)
			{
				FaceByMovement(dx, dy);

				curSpeed = m_Speed;
			}
		}
		else if (m_AttackCd <= 0.0f)
		{
			// 달려드는 동작만 시작한다. 피해는 이빨이 닿을 때 들어간다.
			m_AttackCd   = 1.2f;
			m_SwingAnim  = 0.0f;
			m_HitPending = true;
		}
	}

	StepAnim(dt, moving, 9.0f);

	// ── 스킨 애니메이션 ──
	{
		ResolveCreature(ctx.meshes, MONSTER_SPECIES[m_MonsterKind], m_LookIndex);

		int   family = CreatureFamilyOf(ctx.meshes, m_LookIndex);
		float rate   = 1.0f;
		int   clip   = -1;

		PickGait(ctx.meshes, family, curSpeed, m_SwingAnim >= 0.0f, clip, rate);

		// 공격은 진행도가 애니메이션을 끌고 간다 — 사람 쪽과 같은 이유다.
		float sync = -1.0f;

		if (m_SwingAnim >= 0.0f && ctx.meshes != 0)
			sync = m_SwingAnim * ctx.meshes->CreatureClipDuration(family, clip);

		AdvanceAnim(dt, clip, rate, sync,
		            m_Clip, m_AnimTime, m_PrevClip, m_PrevTime, m_Blend);
	}
}

void MonsterActor::Render(const RenderContext& ctx) const
{
	float sx, sy;
	ToScreen(*this, ctx, sx, sy);

	float lit = Draw::LightAt(WorldX(), WorldY(), ctx.viewX, ctx.viewY);

	// 죽는 중이면 가라앉으며 어두워진다.
	float sink = 0.0f;

	if (m_DeathTimer > 0.0f)
	{
		float t = Clamp01(m_DeathTimer / 0.5f);

		sink = (1.0f - t) * 8.0f;
		sy  += sink;
		lit *= t;
	}

	// 가라앉는 만큼 높이를 내린다. 스프라이트는 화면 y 를 밀면 되지만 메시는
	// 월드 높이를 받으므로 픽셀을 타일로 되돌려야 한다 (1 타일 = TILE_H px).
	// 피격 섬광을 메시 경로에도 넘긴다. 전에는 2D 쪽(Draw::Monster)에만 줬는데
	// 몬스터가 메시로 그려지면서 **맞아도 아무 표시가 없었다.**
	if (RenderCreature(ctx, m_Pose, m_PoseReady, m_LookIndex,
	                   WorldX(), WorldY(), Heading(), m_Clip, m_AnimTime,
	                   m_PrevClip, m_PrevTime, m_Blend, lit,
	                   -sink / TILE_H, m_HurtFlash, m_Boss ? BOSS_SIZE : 1.0f))
		return;

	Draw::Monster(*ctx.r, *ctx.models, sx, sy, lit, ctx.time, m_MonsterKind,
	              facing, WalkPhase(), WalkAmount(), m_HurtFlash);
}


// ─────────────────────────────────────────────────────────────────────────
//  습득물
// ─────────────────────────────────────────────────────────────────────────

// ─────────────────────────────────────────────────────────────────────────
//  화살
// ─────────────────────────────────────────────────────────────────────────

namespace
{
	const float ARROW_SPEED = 18.0f;   // 타일/초. 활은 눈으로 따라갈 만큼만 빠르다
	const float ARROW_HIT_R = 0.55f;   // 맞았다고 볼 거리
}

ArrowActor::ArrowActor(float fromX, float fromY, float toX, float toY,
                       int damage, int shooterFaction, bool fromPlayer,
                       bool anyTarget)
	: m_VelX(0.0f)
	, m_VelY(0.0f)
	, m_Life(1.6f)
	, m_Damage(damage)
	, m_Faction(shooterFaction)
	, m_FromPlayer(fromPlayer)
	, m_AnyTarget(anyTarget)
{
	x = fromX;
	y = fromY;

	float dx = toX - fromX;
	float dy = toY - fromY;
	float d  = sqrtf(dx * dx + dy * dy);

	if (d > 0.01f)
	{
		m_VelX = dx / d * ARROW_SPEED;
		m_VelY = dy / d * ARROW_SPEED;
	}
	else
	{
		m_VelX = ARROW_SPEED;
	}

	cullPad = 64.0f;
}

void ArrowActor::Update(float dt, const UpdateContext& ctx)
{
	if (ctx.paused)
		return;

	m_Life -= dt;

	if (m_Life <= 0.0f)
	{
		alive = false;
		return;
	}

	x += m_VelX * dt;
	y += m_VelY * dt;

	// 벽에 박히면 거기서 끝난다. 화살은 얇으니 반지름을 거의 0 으로 둔다.
	if (ctx.world != 0 && ctx.world->Blocked(x, y, 0.05f))
	{
		alive = false;
		return;
	}

	if (HitSomething(ctx))
		alive = false;
}

// 맞을 상대를 찾아 피해를 준다.
//
// 세력이 같으면 지나친다 — 아군 오사는 없다. 짐승은 세력이 없어서 플레이어의
// 화살만 맞는다(사냥이다). 짐승이 쏘는 일은 없다.
bool ArrowActor::HitSomething(const UpdateContext& ctx)
{
	if (ctx.scene == 0)
		return false;

	std::vector<Actor*> near;
	ctx.scene->QueryNear(x, y, ARROW_HIT_R, ACTOR_GENERIC, near);

	for (size_t i = 0; i < near.size(); ++i)
	{
		Actor* a    = near[i];
		int    kind = a->Kind();

		if (kind == ACTOR_PLAYER)
		{
			if (m_FromPlayer || ctx.player == 0)
				continue;

			if (!FactionHostile(m_Faction, (int)FC_PARTY))
				continue;

			ctx.player->Hurt(m_Damage, ctx, L"화살");

			return true;
		}

		if (kind == ACTOR_NPC)
		{
			NpcActor* n = (NpcActor*)a;

			if (n->IsDying())
				continue;

			int theirs = (n->covertCultist && !n->revealed) ? (int)FC_NONE : n->Faction();

			if (!m_AnyTarget && !FactionHostile(m_Faction, theirs))
				continue;

			// 쏜 자가 플레이어면 처치로, 아니면 그냥 죽음으로 기록된다.
			// 적대하지 않는 자를 쏘았다면 처치가 아니라 살인이다.
			int kindOfEvent = EV_KILL;

			if (m_FromPlayer)
			{
				kindOfEvent = FactionHostile((int)FC_PARTY, theirs) ? EV_PLAYER_KILL
				                                                    : EV_MURDER;
			}

			bool died = n->TakeHit(m_Damage, x, y, ctx,
			                       m_FromPlayer ? L"플레이어" : L"화살", kindOfEvent);

			// 처치 수와 낙인은 쏜 자가 플레이어일 때만. 근접 공격이 하던
			// 일인데, 활로 바뀌면서 여기로 옮겨 왔다.
			if (m_FromPlayer && ctx.player != 0)
			{
				if (died)
					++ctx.player->kills;

				// 적대하지 않는 자를 쏘면 무법자가 된다. 되돌릴 수 없다.
				if (kindOfEvent == EV_MURDER)
					ctx.player->outlaw = true;
			}

			return true;
		}

		if (kind == ACTOR_MONSTER)
		{
			MonsterActor* m = (MonsterActor*)a;

			if (m->IsDying() || !FactionHostile(m_Faction, (int)FC_MONSTER))
				continue;

			if (m->TakeDamage(m_Damage, x, y, ctx) && m_FromPlayer && ctx.player != 0)
				++ctx.player->kills;

			return true;
		}

		if (kind == ACTOR_BEAST && m_FromPlayer)
		{
			BeastActor* b = (BeastActor*)a;

			if (b->IsDying())
				continue;

			if (b->TakeDamage(m_Damage, x, y, ctx) && ctx.player != 0)
				++ctx.player->kills;

			return true;
		}
	}

	return false;
}

void ArrowActor::Render(const RenderContext& ctx) const
{
	float sx, sy;
	ToScreen(*this, ctx, sx, sy);

	// 날아가는 방향을 화면 각도로 옮긴다. 아이소라 수평 성분이 눌린다.
	float ddx = (m_VelX - m_VelY) * (TILE_W * 0.5f);
	float ddy = (m_VelX + m_VelY) * (TILE_H * 0.5f);

	float len = sqrtf(ddx * ddx + ddy * ddy);

	if (len < 0.01f)
		return;

	float rad = atan2f(ddx, -ddy);

	// 자루 → 깃. 가늘고 길어서 한 장이면 화살로 읽힌다.
	ctx.r->DrawQuadRot(sx, sy - 14.0f, 2.2f, 17.0f, rad,
	                   0.62f, 0.52f, 0.36f);

	ctx.r->DrawQuadRot(sx - ddx / len * 7.0f, sy - 14.0f - ddy / len * 7.0f,
	                   4.6f, 4.0f, rad,
	                   0.86f, 0.84f, 0.78f, 0.9f);
}

PickupActor::PickupActor(int kind, int value, float bobSeed)
	: m_Kind(kind)
	, m_Value(value)
	, m_BobSeed(bobSeed)
	, m_Life(60.0f)
{
	cullPad = 64.0f;
}

void PickupActor::Update(float dt, const UpdateContext& ctx)
{
	m_Life -= dt;

	if (m_Life <= 0.0f)
	{
		alive = false;
		return;
	}

	// 가까워지면 빨려 온다 — 일일이 밟으러 다니지 않아도 되게.
	float dx = ctx.playerX - x;
	float dy = ctx.playerY - y;
	float d  = sqrtf(dx * dx + dy * dy);

	if (d >= MAGNET_RANGE || d <= 0.01f)
		return;

	float pull = (MAGNET_RANGE - d) / MAGNET_RANGE * 6.0f * dt;

	x += dx / d * pull;
	y += dy / d * pull;
}

void PickupActor::Render(const RenderContext& ctx) const
{
	float sx, sy;
	ToScreen(*this, ctx, sx, sy);

	float lit = Draw::LightAt(WorldX(), WorldY(), ctx.viewX, ctx.viewY);

	Draw::Pickup(*ctx.r, *ctx.models, sx, sy, lit, ctx.time, m_Kind, m_BobSeed);
}
