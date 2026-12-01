#include "stdafx.h"
#include "Skin.h"
#include "IsoMath.h"

#include <cmath>
#include <cstring>

namespace
{
	// 열 우선(column-major) 4x4. OpenGL 이 그대로 받는 배치다.
	void Identity(float* m)
	{
		memset(m, 0, sizeof(float) * 16);

		m[0] = m[5] = m[10] = m[15] = 1.0f;
	}

	void Multiply(const float* a, const float* b, float* out)
	{
		for (int c = 0; c < 4; ++c)
		for (int r = 0; r < 4; ++r)
		{
			out[c * 4 + r] = a[0 * 4 + r] * b[c * 4 + 0]
			               + a[1 * 4 + r] * b[c * 4 + 1]
			               + a[2 * 4 + r] * b[c * 4 + 2]
			               + a[3 * 4 + r] * b[c * 4 + 3];
		}
	}

	// TRS 를 하나로 합친다. glTF 의 쿼터니언은 [x, y, z, w] 순서다.
	void Compose(const float* t, const float* q, const float* s, float* m)
	{
		float x = q[0], y = q[1], z = q[2], w = q[3];

		float xx = x * x, yy = y * y, zz = z * z;
		float xy = x * y, xz = x * z, yz = y * z;
		float wx = w * x, wy = w * y, wz = w * z;

		m[0]  = (1.0f - 2.0f * (yy + zz)) * s[0];
		m[1]  = (       2.0f * (xy + wz)) * s[0];
		m[2]  = (       2.0f * (xz - wy)) * s[0];
		m[3]  = 0.0f;

		m[4]  = (       2.0f * (xy - wz)) * s[1];
		m[5]  = (1.0f - 2.0f * (xx + zz)) * s[1];
		m[6]  = (       2.0f * (yz + wx)) * s[1];
		m[7]  = 0.0f;

		m[8]  = (       2.0f * (xz + wy)) * s[2];
		m[9]  = (       2.0f * (yz - wx)) * s[2];
		m[10] = (1.0f - 2.0f * (xx + yy)) * s[2];
		m[11] = 0.0f;

		m[12] = t[0];
		m[13] = t[1];
		m[14] = t[2];
		m[15] = 1.0f;
	}

	// time 이 놓인 키 구간과 그 안에서의 비율.
	//
	// 키가 30fps 로 촘촘해서 선형 탐색으로 충분하다. 이분 탐색을 넣을 만큼
	// 키가 많지 않고(채널당 31개), 보통 직전 프레임과 같은 구간에 떨어진다.
	int FindKey(const std::vector<float>& times, float t, float& outFrac)
	{
		outFrac = 0.0f;

		if (times.size() < 2)
			return 0;

		if (t <= times[0])
			return 0;

		for (size_t i = 0; i + 1 < times.size(); ++i)
		{
			if (t < times[i + 1])
			{
				float span = times[i + 1] - times[i];

				outFrac = (span > 1e-6f) ? (t - times[i]) / span : 0.0f;

				return (int)i;
			}
		}

		return (int)times.size() - 1;
	}

	// 자세를 섞을 때 쓰는 임시 자리.
	//
	// 액터마다 들고 있으면 1 만 개 × 2.5 KB 가 된다. 섞는 일은 한 번에 한
	// 액터뿐이고 렌더는 한 스레드라 공유해도 된다.
	std::vector<float> g_BlendT;
	std::vector<float> g_BlendR;
	std::vector<float> g_BlendS;

	// 쿼터니언 보간.
	//
	// slerp 가 아니라 nlerp 를 쓴다. 키가 30fps 라 인접 키 사이의 각도가 작아
	// 눈으로는 구별되지 않고, 삼각함수를 본 수 × NPC 수만큼 돌리지 않아도 된다.
	// 부호만 맞춰 주지 않으면 먼 길로 돌아 팔이 뒤집힌다.
	void NLerp(const float* a, const float* b, float f, float* out)
	{
		float dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
		float sign = (dot < 0.0f) ? -1.0f : 1.0f;

		for (int i = 0; i < 4; ++i)
			out[i] = a[i] + (b[i] * sign - a[i]) * f;

		float len = sqrtf(out[0] * out[0] + out[1] * out[1] + out[2] * out[2] + out[3] * out[3]);

		if (len > 1e-6f)
		{
			for (int i = 0; i < 4; ++i)
				out[i] /= len;
		}
	}
}

bool SkinnedPose::Init(const GltfModel& model, int skinIndex)
{
	m_JointCount = 0;
	m_Skin       = -1;

	if (skinIndex < 0 || skinIndex >= (int)model.Skins().size())
		return false;

	const GltfSkin& skin  = model.Skins()[skinIndex];
	const size_t    nodes = model.Nodes().size();

	if (skin.joints.empty() || (int)skin.joints.size() > MAX_JOINTS)
		return false;

	m_Skin       = skinIndex;
	m_JointCount = (int)skin.joints.size();

	// ── 부모 관계 ──
	m_Parent.assign(nodes, -1);

	for (size_t i = 0; i < nodes; ++i)
	{
		const std::vector<int>& kids = model.Nodes()[i].children;

		for (size_t k = 0; k < kids.size(); ++k)
			if (kids[k] >= 0 && kids[k] < (int)nodes)
				m_Parent[kids[k]] = (int)i;
	}

	// ── 순회 순서 ──
	// 부모가 반드시 먼저 오게 한다. 그래야 전역 행렬을 한 번에 훑어 만들 수 있다.
	m_Order.clear();
	m_Order.reserve(nodes);

	std::vector<char> done(nodes, 0);

	for (size_t guard = 0; guard < nodes && m_Order.size() < nodes; ++guard)
	{
		for (size_t i = 0; i < nodes; ++i)
		{
			if (done[i])
				continue;

			int p = m_Parent[i];

			if (p < 0 || done[p])
			{
				m_Order.push_back((int)i);
				done[i] = 1;
			}
		}
	}

	// ── 기본 TRS ──
	m_T.assign(nodes * 3, 0.0f);
	m_R.assign(nodes * 4, 0.0f);
	m_S.assign(nodes * 3, 1.0f);

	for (size_t i = 0; i < nodes; ++i)
	{
		const GltfNode& n = model.Nodes()[i];

		for (int k = 0; k < 3; ++k) m_T[i * 3 + k] = n.translation[k];
		for (int k = 0; k < 4; ++k) m_R[i * 4 + k] = n.rotation[k];
		for (int k = 0; k < 3; ++k) m_S[i * 3 + k] = n.scale[k];
	}

	m_Global.assign(nodes * 16, 0.0f);

	// 애니메이션이 없어도 바인드 포즈로는 설 수 있게 한 번 채워 둔다.
	Sample(model, -1, 0.0f);

	return true;
}

// 클립을 읽어 노드마다의 지역 TRS 를 채운다. 전역 행렬은 만들지 않는다.
//
// 섞기 때문에 갈라 두었다 — 두 클립의 **지역** 값을 섞은 뒤에 한 번만
// 계층을 훑어야 한다.
void SkinnedPose::SampleLocals(const GltfModel& model, int animIndex, float time)
{
	const size_t nodes = model.Nodes().size();

	// ── 1) 기본 TRS 로 되돌린다 ──
	// 클립이 건드리지 않는 본은 노드의 원래 값으로 서야 한다.
	for (size_t i = 0; i < nodes; ++i)
	{
		const GltfNode& n = model.Nodes()[i];

		for (int k = 0; k < 3; ++k) m_T[i * 3 + k] = n.translation[k];
		for (int k = 0; k < 4; ++k) m_R[i * 4 + k] = n.rotation[k];
		for (int k = 0; k < 3; ++k) m_S[i * 3 + k] = n.scale[k];
	}

	if (animIndex < 0 || animIndex >= (int)model.Animations().size())
		return;

	// ── 2) 클립 샘플링 ──
	const GltfAnimation& anim = model.Animations()[animIndex];

	float t = time;

	if (anim.duration > 1e-6f)
	{
		t = fmodf(time, anim.duration);

		if (t < 0.0f)
			t += anim.duration;
	}

	for (size_t c = 0; c < anim.channels.size(); ++c)
	{
		const GltfChannel& ch = anim.channels[c];

		if (ch.node < 0 || ch.node >= (int)nodes || ch.times.empty())
			continue;

		int   comps = (ch.path == GLTF_ROTATION) ? 4 : 3;
		float frac  = 0.0f;
		int   k0    = FindKey(ch.times, t, frac);
		int   k1    = (k0 + 1 < (int)ch.times.size()) ? k0 + 1 : k0;

		if ((k1 + 1) * comps > (int)ch.values.size())
			continue;

		const float* a = &ch.values[(size_t)k0 * comps];
		const float* b = &ch.values[(size_t)k1 * comps];

		// STEP 은 보간하지 않는다 — base 클립만 해당한다.
		if (ch.step)
			frac = 0.0f;

		if (ch.path == GLTF_ROTATION)
		{
			NLerp(a, b, frac, &m_R[(size_t)ch.node * 4]);
		}
		else
		{
			float* dst = (ch.path == GLTF_SCALE) ? &m_S[(size_t)ch.node * 3]
			                                     : &m_T[(size_t)ch.node * 3];

			for (int k = 0; k < 3; ++k)
				dst[k] = a[k] + (b[k] - a[k]) * frac;
		}
	}
}

// 지역 TRS 를 계층으로 합쳐 전역 행렬과 본 행렬을 만든다.
void SkinnedPose::BuildGlobals(const GltfModel& model)
{
	const size_t nodes = model.Nodes().size();

	// ── 3) 전역 행렬 ──
	for (size_t o = 0; o < m_Order.size(); ++o)
	{
		int i = m_Order[o];
		int p = m_Parent[i];

		float local[16];
		Compose(&m_T[(size_t)i * 3], &m_R[(size_t)i * 4], &m_S[(size_t)i * 3], local);

		if (p < 0)
			memcpy(&m_Global[(size_t)i * 16], local, sizeof(local));
		else
			Multiply(&m_Global[(size_t)p * 16], local, &m_Global[(size_t)i * 16]);
	}

	// ── 4) 본 행렬 = 전역 × 역바인드 ──
	const GltfSkin& skin = model.Skins()[m_Skin];

	for (int j = 0; j < m_JointCount; ++j)
	{
		int node = skin.joints[j];

		if (node < 0 || node >= (int)nodes)
		{
			Identity(&m_Joint[j * 16]);
			continue;
		}

		if ((size_t)(j + 1) * 16 <= skin.inverseBind.size())
			Multiply(&m_Global[(size_t)node * 16], &skin.inverseBind[(size_t)j * 16], &m_Joint[j * 16]);
		else
			memcpy(&m_Joint[j * 16], &m_Global[(size_t)node * 16], sizeof(float) * 16);
	}
}

void SkinnedPose::Sample(const GltfModel& model, int animIndex, float time)
{
	if (m_JointCount <= 0)
		return;

	SampleLocals(model, animIndex, time);
	BuildGlobals(model);
}

// 두 클립을 섞는다.
//
// **지역 TRS 를 섞는다.** 전역 행렬이나 본 행렬을 섞으면 회전의 호가 현으로
// 눌려 뼈가 줄어든다 — 실제로 재 보니 걷기에서 달리기로 넘어갈 때 54 %,
// 최악은 68 % 까지 짧아졌다. 팔다리가 접히는 것이 그대로 보인다.
//
// 지역 값을 섞고 계층을 한 번 다시 훑으면 뼈 길이가 그대로 보존된다 —
// 회전은 nlerp 로, 위치·크기는 선형으로 섞는다.
void SkinnedPose::SampleBlended(const GltfModel& model,
                                int fromAnim, float fromTime,
                                int toAnim, float toTime, float t)
{
	if (m_JointCount <= 0)
		return;

	if (t <= 0.0f)
	{
		Sample(model, fromAnim, fromTime);
		return;
	}

	if (t >= 1.0f)
	{
		Sample(model, toAnim, toTime);
		return;
	}

	const size_t nodes = model.Nodes().size();

	SampleLocals(model, fromAnim, fromTime);

	if (g_BlendT.size() < nodes * 3)
	{
		g_BlendT.resize(nodes * 3);
		g_BlendR.resize(nodes * 4);
		g_BlendS.resize(nodes * 3);
	}

	memcpy(&g_BlendT[0], &m_T[0], sizeof(float) * nodes * 3);
	memcpy(&g_BlendR[0], &m_R[0], sizeof(float) * nodes * 4);
	memcpy(&g_BlendS[0], &m_S[0], sizeof(float) * nodes * 3);

	SampleLocals(model, toAnim, toTime);

	for (size_t i = 0; i < nodes; ++i)
	{
		for (int k = 0; k < 3; ++k)
		{
			float* tv = &m_T[i * 3 + k];
			float* sv = &m_S[i * 3 + k];

			*tv = g_BlendT[i * 3 + k] + (*tv - g_BlendT[i * 3 + k]) * t;
			*sv = g_BlendS[i * 3 + k] + (*sv - g_BlendS[i * 3 + k]) * t;
		}

		float blended[4];
		NLerp(&g_BlendR[i * 4], &m_R[i * 4], t, blended);

		for (int k = 0; k < 4; ++k)
			m_R[i * 4 + k] = blended[k];
	}

	BuildGlobals(model);
}

const float* SkinnedPose::NodeGlobal(int node) const
{
	if (node < 0 || (size_t)(node + 1) * 16 > m_Global.size())
		return 0;

	return &m_Global[(size_t)node * 16];
}

bool SocketPlaceOf(const SkinnedPose& pose, int node,
                   float originX, float originY,
                   float wx, float wy, float h, float yaw, float scale,
                   SocketPlace& out,
                   float lx, float ly, float lz)
{
	const float* m = pose.NodeGlobal(node);

	if (m == 0)
		return false;

	float cs = cosf(yaw);
	float sn = sinf(yaw);

	// ── 쥔 자리 ──
	// 국소 점을 소켓 행렬로 옮긴다. lx/ly/lz 가 0 이면 열 3(소켓 자신)이다.
	// glTF 는 Y-up, 게임은 Z-up 이라 아래에서 (x, -z, y) 로 받는다.
	float px = (m[0] * lx + m[4] * ly + m[8]  * lz + m[12]) * scale;
	float py = (m[1] * lx + m[5] * ly + m[9]  * lz + m[13]) * scale;
	float pz = (m[2] * lx + m[6] * ly + m[10] * lz + m[14]) * scale;

	float gx = px;
	float gy = -pz;
	float gz = py;

	float rx = gx * cs - gy * sn;
	float ry = gx * sn + gy * cs;

	gx = wx + rx;
	gy = wy + ry;
	gz = h  + gz;

	// MeshSkin.vs 와 **같은 식**이다. 높이는 TILE_H 를 곱해 픽셀로 바꾼다 —
	// IsoScreenY 는 이미 픽셀인 z 를 받으므로 여기서 직접 쓴다.
	out.sx    = originX + (gx - gy) * (TILE_W * 0.5f);
	out.sy    = originY + (gx + gy) * (TILE_H * 0.5f) - gz * TILE_H;
	out.depth = gx + gy;

	// ── 날이 향하는 곳 ──
	// 소켓의 국소 +X 다. 바인드 포즈에서 이 축의 화면 각도가 116.6도 인데,
	// 2D 검이 손으로 맞춰 둔 준비 자세(118도)와 사실상 같다 — 리그가 검을
	// 염두에 두고 축을 정렬해 둔 것이라, 다른 축을 고를 이유가 없다.
	float ax = m[0];
	float ay = m[1];
	float az = m[2];

	float dgx = ax;
	float dgy = -az;
	float dgz = ay;

	float drx = dgx * cs - dgy * sn;
	float dry = dgx * sn + dgy * cs;

	// 방향은 델타라 원점도 월드 위치도 더하지 않는다.
	float ddx = (drx - dry) * (TILE_W * 0.5f);
	float ddy = (drx + dry) * (TILE_H * 0.5f) - dgz * TILE_H;

	// Draw::Sword 의 규약 — 각도 0 이면 칼끝이 (0, -1), 곧 화면 위쪽이다.
	out.angle = atan2f(ddx, -ddy);

	return true;
}

void SocketSpin(const float* socket, int axis, float radians, float* out)
{
	if (socket == 0 || out == 0)
		return;

	float c = cosf(radians);
	float s = sinf(radians);

	float rot[16];
	Identity(rot);

	// 축을 중심으로 나머지 두 축을 돈다. 열 우선이라 rot[열*4 + 행] 이다.
	switch (axis)
	{
	case 0:   // X
		rot[5] =  c; rot[6]  =  s;
		rot[9] = -s; rot[10] =  c;

		break;

	case 1:   // Y
		rot[0] =  c; rot[2]  = -s;
		rot[8] =  s; rot[10] =  c;

		break;

	default:  // Z
		rot[0] =  c; rot[1] =  s;
		rot[4] = -s; rot[5] =  c;

		break;
	}

	Multiply(socket, rot, out);
}
