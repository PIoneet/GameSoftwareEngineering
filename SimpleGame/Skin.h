#pragma once

#include <vector>

#include "Gltf.h"

// 스키닝 — 본을 애니메이션으로 움직이고, 정점이 따라갈 행렬을 만든다.
//
// 휴머노이드가 본 29, 4족이 34 개다. 셰이더 유니폼 배열은 그보다 넉넉히 잡는다.
const int MAX_JOINTS = 40;

class SkinnedPose
{
public:
	// 모델의 노드 계층을 한 번 훑어 부모 관계와 순회 순서를 만든다.
	// 매 프레임 다시 할 일이 아니다.
	bool Init(const GltfModel& model, int skinIndex);

	bool Ready() const { return m_JointCount > 0; }

	// 클립을 time 위치에서 샘플링한다. time 은 클립 길이로 나머지 연산된다.
	void Sample(const GltfModel& model, int animIndex, float time);

	// 두 클립 사이를 섞는다. t 는 0(from) ~ 1(to).
	//
	// 섞지 않으면 걷다가 베는 순간 자세가 **튄다** — 걷기 중간 프레임에서
	// 공격 0 프레임으로 한 프레임에 건너뛰기 때문이다.
	//
	// **지역 TRS 를 섞는다.** 본 행렬을 그대로 섞으면 회전의 호가 현으로
	// 눌려 뼈가 줄어든다 — 재 보니 걷기에서 달리기로 넘어갈 때 54 %,
	// 최악은 68 % 까지 짧아졌다. 지역 값을 섞고 계층을 다시 훑으면 길이가
	// 그대로 보존된다.
	void SampleBlended(const GltfModel& model,
	                   int fromAnim, float fromTime,
	                   int toAnim, float toTime, float t);

	// 본 행렬 팔레트. 16 * JointCount 개.
	const float* Matrices()  const { return m_Joint; }
	int          JointCount() const { return m_JointCount; }

	// 노드의 전역 행렬 — 역바인드를 곱하기 **전**의 값이다. 정점을 옮기는 데는
	// 쓸 수 없고, 소켓 본이 지금 어디에 있는지 읽는 용도다. 없으면 0.
	const float* NodeGlobal(int node) const;

private:
	// 클립을 읽어 지역 TRS 만 채운다 / 그것을 계층으로 합친다.
	// 섞을 때 두 클립의 지역 값을 먼저 섞어야 해서 갈라 두었다.
	void SampleLocals(const GltfModel& model, int animIndex, float time);
	void BuildGlobals(const GltfModel& model);

	int m_Skin       = -1;
	int m_JointCount = 0;

	std::vector<int>   m_Parent;   // 노드당 부모 (-1 이면 루트)
	std::vector<int>   m_Order;    // 부모가 먼저 오도록 정렬한 노드 순서

	// 노드당 TRS. 애니메이션이 덮어쓰지 않으면 노드의 기본값이 남는다.
	std::vector<float> m_T;        // 3
	std::vector<float> m_R;        // 4
	std::vector<float> m_S;        // 3

	std::vector<float> m_Global;   // 노드당 16

	float m_Joint[MAX_JOINTS * 16];
};


// 소켓 본에 붙은 물건이 놓일 자리.
//
// 팩은 소켓을 **메쉬 없는 본**으로 두고 "월드 행렬을 가져와 소품을 곱해라" 고만
// 한다(FORMAT.md 5절). 우리에게는 아직 무기 메쉬가 없어서 2D 검을 그 자리에
// 얹는다 — 그래서 3D 행렬이 아니라 화면 좌표와 각도로 환산해 받는다.
struct SocketPlace
{
	float sx    = 0.0f;   // 쥔 자리의 화면 좌표
	float sy    = 0.0f;
	float depth = 0.0f;   // x + y. 스프라이트 깊이에 그대로 넘긴다
	float angle = 0.0f;   // 날이 향하는 화면 각도. 0 이 위쪽, 시계 방향이 +
};

// 소켓 본의 지금 자리를 화면으로 환산한다.
//
// 인자 순서는 Renderer::DrawSkinned 와 같게 맞췄다 — 같은 캐릭터를 두 번
// 기술하는 셈이라, 하나만 고치고 다른 쪽을 잊는 일이 없어야 한다.
// 소켓 행렬에 국소 회전을 덧붙인다 — 팩의 동작 위에 무기 자신의 호를 더한다.
//
// axis 는 0=X · 1=Y · 2=Z. out 은 16 float(열 우선)이고, 본 하나짜리 팔레트로
// 그대로 DrawSkinned 에 넘길 수 있다.
void SocketSpin(const float* socket, int axis, float radians, float* out);

// lx/ly/lz 로 소켓 **국소** 좌표의 한 점을 지정할 수 있다. 0 이면 소켓
// 자신의 자리다. 칼끝이 훑은 자취를 그릴 때 날 길이를 넣어 쓴다.
bool SocketPlaceOf(const SkinnedPose& pose, int node,
                   float originX, float originY,
                   float wx, float wy, float h, float yaw, float scale,
                   SocketPlace& out,
                   float lx = 0.0f, float ly = 0.0f, float lz = 0.0f);
