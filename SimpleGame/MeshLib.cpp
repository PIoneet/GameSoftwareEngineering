#include "stdafx.h"
#include "MeshLib.h"
#include "Renderer.h"
#include "Gltf.h"

#include <cstdio>

namespace
{
	// 셰이더와 같은 방식으로 후보를 훑는다. 실행 위치가 디버거냐 탐색기냐에 따라
	// 작업 디렉터리가 달라서, 한 경로만 믿으면 디버거에서만 돈다.
	const char* ROOTS[] =
	{
		"./Resource/export/",
		"../Resource/export/",
		"../../Resource/export/",
	};

	const int ROOT_COUNT = (int)(sizeof(ROOTS) / sizeof(ROOTS[0]));

	// 게임의 오브젝트 종류와 팩의 메시 이름을 잇는다.
	//
	// 배율은 전부 1 이다. 메시가 이미 미터 단위이고 1 타일 = 1 미터라, 손대면
	// 비율이 깨진다 — 참나무 4.93m 는 화면 158px 이고 플레이어(1.7m)의 2.9배다.
	// 처음에 숲을 빽빽해 보이게 하려고 1.9 배를 줬다가 화면을 뒤덮었다.
	//
	// 건물(HOUSE/INN/CHAPEL)은 모듈 조립이라 여기 없다 — 벽·모서리·지붕을
	// 쌓아 올려야 해서 단순 대응이 안 된다. 그때까지는 2D 모델로 그린다.
	// 모닥불도 없다. 불꽃은 매 프레임 달라져서 메시가 아니라 셰이더의 몫이다.
	struct ObjectMesh
	{
		int         type;
		const char* mesh;
		float       scale;
	};

	const ObjectMesh OBJECT_MESH[] =
	{
		{ OBJ_TREE,    "nat_tree_oak",        1.0f },
		{ OBJ_PINE,    "nat_tree_pine",       1.0f },
		{ OBJ_BUSH,    "nat_bush_round",      1.0f },
		{ OBJ_STUMP,   "nat_tree_stump",      1.0f },
		{ OBJ_ROCK,    "nat_rock_boulder",    1.0f },
		{ OBJ_REED,    "nat_grass_reed",      1.0f },
		{ OBJ_FENCE,   "prop_fence_straight", 1.0f },
		{ OBJ_WELL,    "prop_house_well",     1.0f },
		{ OBJ_BOARD,   "prop_tool_sign_board", 1.0f },
		{ OBJ_LANTERN, "prop_tool_lantern",   1.0f },
		{ OBJ_CRATE,   "prop_furn_crate",     1.0f },
		{ OBJ_SIGIL,   "nat_rock_ruin_block", 1.0f },
		{ OBJ_PILLAR,  "prop_house_pillar",   1.0f },
		{ OBJ_RUBBLE,  "nat_rock_cluster",    1.0f },
	};

	const int OBJECT_MESH_COUNT = (int)(sizeof(OBJECT_MESH) / sizeof(OBJECT_MESH[0]));
}

void MeshLibrary::LoadAll(Renderer& r)
{
	for (int i = 0; i <= OBJ_RUBBLE; ++i)
		m_ByObject[i] = -1;

	LoadFile(r, "nature/flora.gltf");
	LoadFile(r, "props/structure.gltf");
	LoadFile(r, "props/furniture.gltf");
	LoadFile(r, "props/tools.gltf");

	m_Ready = !m_Names.empty();

	if (!m_Ready)
	{
		printf("[MESH] Resource/export 를 찾지 못했습니다 — 2D 모델로 그립니다\n");
		return;
	}

	int matched = 0;

	for (int i = 0; i < OBJECT_MESH_COUNT; ++i)
	{
		int id = Id(OBJECT_MESH[i].mesh);

		m_ByObject[OBJECT_MESH[i].type] = id;

		if (id >= 0)
			++matched;
	}

	printf("[MESH] 메시 %d 개 로드, 오브젝트 %d/%d 종 연결\n",
	       (int)m_Names.size(), matched, OBJECT_MESH_COUNT);
}

void MeshLibrary::LoadFile(Renderer& r, const char* rel)
{
	GltfModel model;

	for (int i = 0; i < ROOT_COUNT; ++i)
	{
		std::string path = std::string(ROOTS[i]) + rel;

		if (model.Load(path.c_str()))
			break;
	}

	if (!model.Loaded())
		return;

	for (size_t i = 0; i < model.Meshes().size(); ++i)
	{
		int id = r.UploadMesh(model.Meshes()[i], model.Materials());

		if (id < 0)
			continue;

		m_Names.push_back(model.Meshes()[i].name);
		m_Ids.push_back(id);
	}
}

int MeshLibrary::Id(const char* name) const
{
	if (name == 0)
		return -1;

	for (size_t i = 0; i < m_Names.size(); ++i)
		if (m_Names[i] == name)
			return m_Ids[i];

	return -1;
}

int MeshLibrary::ForObject(int objType) const
{
	if (objType < 0 || objType > OBJ_RUBBLE)
		return -1;

	return m_ByObject[objType];
}

float MeshLibrary::ScaleForObject(int objType) const
{
	for (int i = 0; i < OBJECT_MESH_COUNT; ++i)
		if (OBJECT_MESH[i].type == objType)
			return OBJECT_MESH[i].scale;

	return 1.0f;
}
