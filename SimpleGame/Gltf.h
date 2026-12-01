#pragma once

#include <string>
#include <vector>

// glTF 2.0 로더.
//
// Resource/FORMAT.md §1 이 "로더가 지원해야 하는 기능 범위" 를 좁게 못박아 두었다.
// 그 범위만 읽는다 — 실제로 구워진 아홉 파일을 전수 조사해 확인한 것은 이렇다.
//
//   정점 속성   POSITION · NORMAL · COLOR_0 · JOINTS_0 · WEIGHTS_0
//   프리미티브  TRIANGLES(4) 뿐
//   인덱스      UNSIGNED_SHORT
//   byteStride  없음 — 전부 촘촘히 담겨 있다
//
// 스파스 액세서 · 모프 · 카메라 · 라이트 · 텍스처는 나오지 않으므로 구현하지 않는다.
// 스킨과 애니메이션은 구조만 읽어 두고 쓰는 쪽은 다음 단계다.

struct GltfPrimitive
{
	// 정점 하나당 position 3, normal 3, color 4 개씩. color 는 없을 수 있다.
	std::vector<float>         position;
	std::vector<float>         normal;
	std::vector<float>         color;

	// 스키닝용. 없으면 비어 있다.
	std::vector<unsigned char> joints;
	std::vector<float>         weights;

	std::vector<unsigned int>  indices;

	int material = -1;

	int VertexCount() const { return (int)(position.size() / 3); }
};

struct GltfMesh
{
	std::string                name;
	std::vector<GltfPrimitive> prims;
};

struct GltfMaterial
{
	std::string name;

	float baseColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	float emissive[3]  = { 0.0f, 0.0f, 0.0f };
	float roughness    = 1.0f;
};

struct GltfNode
{
	std::string name;

	// TRS. 없으면 단위값이 그대로 남는다.
	float translation[3] = { 0.0f, 0.0f, 0.0f };
	float rotation[4]    = { 0.0f, 0.0f, 0.0f, 1.0f };   // x, y, z, w
	float scale[3]       = { 1.0f, 1.0f, 1.0f };

	int mesh = -1;
	int skin = -1;

	std::vector<int> children;
};

// 스킨 — 메시를 어느 본들이 끌고 다니는가.
struct GltfSkin
{
	// 노드 번호. 정점의 JOINTS_0 는 이 배열의 **인덱스**를 가리킨다.
	std::vector<int> joints;

	// 본마다 4x4 하나. 바인드 포즈를 되돌리는 행렬이다.
	std::vector<float> inverseBind;
};

enum GltfPath
{
	GLTF_TRANSLATION,
	GLTF_ROTATION,
	GLTF_SCALE
};

// 한 본의 한 성분이 시간에 따라 어떻게 변하는가.
struct GltfChannel
{
	int node = -1;
	int path = GLTF_TRANSLATION;

	std::vector<float> times;    // 키 하나당 1
	std::vector<float> values;   // 키 하나당 3 (T, S) 또는 4 (R)

	// base 클립만 STEP 으로 나간다. 값이 전 구간 같은 상수 곡선이라
	// LINEAR 로 읽어도 결과가 같다 (FORMAT.md 1절).
	bool step = false;
};

struct GltfAnimation
{
	std::string name;
	float       duration = 0.0f;

	std::vector<GltfChannel> channels;
};

class GltfModel
{
public:
	// path 는 .gltf 파일. .bin 은 그 옆에서 uri 대로 찾는다.
	// 실패하면 false — 호출한 쪽이 조용히 넘어갈 수 있게 한다.
	bool Load(const char* path);

	bool Loaded() const { return m_Loaded; }

	// 이름으로 메시를 찾는다. FORMAT.md §4 가 노드 이름을 메시 이름과 같게
	// 보장하므로 문자열로 집어도 된다. 없으면 -1.
	int FindMesh(const char* name) const;

	const std::vector<GltfMesh>&     Meshes()    const { return m_Meshes; }
	const std::vector<GltfMaterial>& Materials() const { return m_Materials; }
	const std::vector<GltfNode>&     Nodes()     const { return m_Nodes; }
	const std::vector<GltfSkin>&     Skins()     const { return m_Skins; }
	const std::vector<GltfAnimation>& Animations() const { return m_Animations; }

	// 이름으로 클립을 찾는다 (walk, run, idle, attack_01 ...). 없으면 -1.
	int FindAnimation(const char* name) const;

	// 이름으로 노드를 찾는다. 소켓 본(sk_hand_R 등)을 집는 데 쓴다. 없으면 -1.
	int FindNode(const char* name) const;

	// 마지막 실패 이유. 로그에 찍을 때 쓴다.
	const char* Error() const { return m_Error.c_str(); }

private:
	bool m_Loaded = false;

	std::string m_Error;

	std::vector<GltfMesh>      m_Meshes;
	std::vector<GltfMaterial>  m_Materials;
	std::vector<GltfNode>      m_Nodes;
	std::vector<GltfSkin>      m_Skins;
	std::vector<GltfAnimation> m_Animations;
};
