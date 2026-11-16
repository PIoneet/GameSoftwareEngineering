#pragma once

#include <string>
#include <vector>

#include "World.h"

class Renderer;

// 건물 한 채를 이루는 조각 하나.
//
// 팩의 건축 모듈은 2m 격자로 설계돼 있다(prop_catalog.json 의 grid). 벽·모서리·
// 지붕을 이 간격으로 쌓으면 집이 된다 — blueprint `cottage_small` 이 그 본보기다.
struct MeshPiece
{
	int   mesh;

	float ox, oy, oz;   // 건물 원점 기준 오프셋 (타일 = 미터)
	float yaw;          // 라디안
};

// Resource 팩의 메시를 읽어 GPU 에 올리고, 게임의 오브젝트 종류와 이어 준다.
//
// 아직 전부를 메시로 바꾸지는 않는다. 이름을 못 찾거나 파일이 없으면 Id() 가 -1 을
// 돌려주고, 그리는 쪽은 기존 2D 모델로 떨어진다 — 리소스가 없어도 게임은 돈다.
class MeshLibrary
{
public:
	// GL 컨텍스트가 선 뒤에 부른다. 실패해도 조용히 넘어간다.
	void LoadAll(Renderer& r);

	bool Ready() const { return m_Ready; }

	// 올라간 메시 번호. 없으면 -1.
	int Id(const char* name) const;

	// 오브젝트 종류에 해당하는 메시. 없으면 -1 (2D 로 떨어진다).
	int ForObject(int objType) const;

	// 건물처럼 여러 조각으로 이뤄진 것. 단일 메시면 비어 있다.
	const std::vector<MeshPiece>& Building(int objType) const;

	// 종류별 그리기 크기 배율. 메시는 미터 단위라 대부분 1 이지만,
	// 숲을 빽빽해 보이게 하려고 나무만 조금 키운다.
	float ScaleForObject(int objType) const;

	int MeshCount() const { return (int)m_Names.size(); }

private:
	void LoadFile(Renderer& r, const char* path);

	// 2m 모듈을 쌓아 건물 한 채를 만든다. modulesX × modulesY 칸.
	void BuildHouse(std::vector<MeshPiece>& out, int modulesX, int modulesY, bool door);

	// 폐허 벽 한 장처럼 조각 하나짜리도 같은 통로로 둔다.
	void BuildSingle(std::vector<MeshPiece>& out, const char* mesh);

	bool m_Ready = false;

	std::vector<std::string> m_Names;
	std::vector<int>         m_Ids;

	// OBJ_* → 메시 번호. 한 번 찾아 두고 매 프레임 쓰지 않는다.
	int m_ByObject[OBJ_RUBBLE + 1];

	// OBJ_* → 조립 조각들. 건물만 채워진다.
	std::vector<MeshPiece> m_Pieces[OBJ_RUBBLE + 1];

	std::vector<MeshPiece> m_Empty;
};
