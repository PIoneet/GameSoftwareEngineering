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

	// 본 행렬 팔레트. 16 * JointCount 개.
	const float* Matrices()  const { return m_Joint; }
	int          JointCount() const { return m_JointCount; }

private:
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
