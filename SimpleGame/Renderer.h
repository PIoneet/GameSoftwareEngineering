#pragma once

#include <string>
#include <fstream>
#include <iostream>

#include <vector>

#include "Dependencies\glew.h"
#include "Font.h"
#include "Gltf.h"

enum TextFont
{
	FONT_SMALL,
	FONT_BODY,
	FONT_TITLE
};

// 드로우 콜 집계는 Profiler 가 맡는다 (PROF_DC_SHAPE / TEXT / POST).

// 2D 렌더러. 화면 픽셀 좌표(좌상단 원점)만 받는다.
// 월드 → 스크린 변환은 호출하는 쪽의 책임이다.
//
// 한 프레임의 흐름:
//   BeginScene()  → 게임 월드를 오프스크린 버퍼에 그린다
//   EndScene()
//   PostProcess() → 블룸 + 색보정 + 비네트 + 그레인을 얹어 백버퍼로 내보낸다
//   (UI 는 그 위에 직접 그린다)
class Renderer
{
public:
	Renderer(int windowSizeX, int windowSizeY);
	~Renderer();

	bool IsInitialized() const;
	void Resize(int windowSizeX, int windowSizeY);

	void BeginScene(float r, float g, float b);
	void EndScene();
	void PostProcess(float dread, float night, float time);

	// 축 정렬 사각형. (x, y) 는 좌상단.
	void DrawQuad(float x, float y, float w, float h,
	              float r, float g, float b, float a = 1.0f);

	// ── 3D 메시 ──
	//
	// glTF 메시 하나를 GPU 에 올리고 번호를 돌려준다. 실패하면 -1.
	// 프리미티브(머티리얼이 갈리는 단위)마다 버퍼가 하나씩 생긴다.
	int  UploadMesh(const GltfMesh& mesh, const std::vector<GltfMaterial>& materials);

	// 메시를 월드 (wx, wy) 의 밑동에 세운다. h 는 띄울 높이(타일), yaw 는 라디안.
	// 깊이 버퍼를 쓰므로 그리는 순서는 스프라이트만큼 중요하지 않다.
	void DrawMesh(int id, float originX, float originY,
	              float wx, float wy, float h, float yaw, float scale,
	              float tintR, float tintG, float tintB, float lit);

	// 스킨이 걸린 메시를 올린다. 정점에 본 번호와 가중치가 함께 실린다.
	int  UploadSkinnedMesh(const GltfMesh& mesh, const std::vector<GltfMaterial>& materials);

	// 본 행렬 팔레트를 받아 스킨 메시를 그린다.
	//
	// slotColors 는 피부 · 머리 · 옷의 색이다 (각 3 floats, 선형). 머티리얼 이름이
	// slot.skin / slot.hair / slot.cloth_main 인 프리미티브만 이 색으로 갈아끼운다 —
	// 같은 메시로 열다섯 사람을 달라 보이게 하는 장치다.
	// **파츠를 한 번에 넘긴다.** 본 팔레트(29 x 16 = 464 floats)는 한 사람분이
	// 하나뿐인데 파츠마다 올리면 열 배로 샌다 — 실제로 그렇게 했다가 fps 가
	// 171 에서 77 로 주저앉았다.
	// tint 는 개체별 색 변주 3 floats. 0 이면 흰색(변주 없음)이다.
	// 곱셈이라 1 보다 크면 밝아진다 — 피격 섬광이 이걸 쓴다.
	void DrawSkinned(const int* meshIds, int meshCount,
	                 float originX, float originY,
	                 float wx, float wy, float h, float yaw, float scale,
	                 const float* jointMatrices, int jointCount,
	                 const float* slotColors, float lit,
	                 const float* tint = 0);

	// 메시 패스를 열고 닫는다. 그 사이에만 깊이 기록이 켜진다.
	void BeginMeshPass();
	void EndMeshPass();

	// 스프라이트도 같은 깊이 버퍼를 쓴다. 안 그러면 나무 뒤의 NPC 가 나무 위에 그려진다.
	// 월드 x + y 를 넘긴다. 음수면 깊이를 쓰지 않는다 (UI · 사후처리).
	void SetSpriteDepth(float worldDepth);

	// 중심 (cx, cy) 를 축으로 angle(라디안) 만큼 돌린 사각형.
	// angle 이 0 이면 세로로 선다. 칼날처럼 축에 정렬되지 않는 것에 쓴다.
	void DrawQuadRot(float cx, float cy, float w, float h, float angle,
	                 float r, float g, float b, float a = 1.0f);

	// 아이소메트릭 지면 타일. (cx, cy) 는 마름모의 중심.
	void DrawDiamond(float cx, float cy, float w, float h,
	                 float r, float g, float b, float a = 1.0f);

	// 원과 타원. 생물 몸통, 구슬, 둥근 창에 쓴다.
	void DrawEllipse(float cx, float cy, float w, float h,
	                 float r, float g, float b, float a = 1.0f);

	// 물 타일. 파동은 전부 셰이더가 그린다.
	// (worldX, worldY) 를 넘겨야 타일 경계에서 물결이 끊기지 않는다.
	void DrawWater(float cx, float cy, float w, float h,
	               float worldX, float worldY, float depth, float lit, float time,
	               float r, float g, float b);

	// 불꽃. 흔들림과 색 그라데이션도 셰이더가 만든다.
	// (cx, cyBase) 는 불꽃의 밑동 중앙.
	void DrawFlame(float cx, float cyBase, float w, float h,
	               float time, float seed, float intensity);

	// (x, y) 는 글자의 베이스라인 좌측.
	// 주의: 이름을 DrawText 로 두면 안 된다. <windows.h> 가 DrawText 를
	//       DrawTextW 매크로로 치환해 버려서, windows.h 를 포함한 번역 단위에서만
	//       멤버 이름이 달라지는 지옥이 열린다.
	void DrawString(float x, float y, const wchar_t* text,
	                float r, float g, float b, float a = 1.0f,
	                TextFont font = FONT_BODY);

	// 글리프를 즉석에서 굽기 때문에 const 가 아니다.
	float TextWidth(const wchar_t* text, TextFont font = FONT_BODY);
	float LineHeight(TextFont font);

	int WindowWidth()  const { return (int)m_WindowSizeX; }
	int WindowHeight() const { return (int)m_WindowSizeY; }

private:
	void   Initialize(int windowSizeX, int windowSizeY);
	bool   ReadShaderFile(const char* filename, std::string* target);
	void   AddShader(GLuint shaderProgram, const char* shaderText, GLenum shaderType);
	GLuint CompileShaders(const char* filenameVS, const char* filenameFS);
	void   CreateVertexBufferObjects();

	bool   CreateTargets(int w, int h);
	void   DestroyTargets();
	void   DrawFullscreen(GLint attribLocation);

	// rotCos/rotSin 을 기본값으로 두면 회전이 없는 것과 같다.
	void   DrawUnitShape(GLuint vbo, int vertexCount, float x, float y, float w, float h,
	                     float r, float g, float b, float a,
	                     float rotCos = 1.0f, float rotSin = 0.0f);

	// 드로우 콜은 전부 이 문을 지난다. 여기서만 세면 빠뜨릴 곳이 없다.
	// counter 는 ProfCounter (PROF_DC_*).
	void   Submit(int vertexCount, int counter);

	Font&  FontFor(TextFont font);

	bool m_Initialized = false;
	bool m_TargetsOK   = false;

	float m_WindowSizeX = 0.0f;
	float m_WindowSizeY = 0.0f;

	GLuint m_VBOQuad    = 0;   // 단위 사각형
	GLuint m_VBODiamond = 0;   // 단위 마름모
	GLuint m_VBOEllipse = 0;   // 단위 타원 (삼각형 부채꼴)
	int    m_EllipseVerts = 0;

	// ── 씬 셰이더 ──
	GLuint m_SpriteProg      = 0;
	GLint  m_SpriteAttribPos = -1;
	GLint  m_SpriteUniRect   = -1;
	GLint  m_SpriteUniColor  = -1;
	GLint  m_SpriteUniRes    = -1;
	GLint  m_SpriteUniRot    = -1;
	GLint  m_SpriteUniDepth  = -1;

	float  m_SpriteDepth = -1.0f;

	// ── 메시 ──
	GLuint m_MeshProg        = 0;
	GLint  m_MeshAttribPos   = -1;
	GLint  m_MeshAttribNrm   = -1;
	GLint  m_MeshAttribCol   = -1;
	GLint  m_MeshUniOrigin   = -1;
	GLint  m_MeshUniWorld    = -1;
	GLint  m_MeshUniYaw      = -1;
	GLint  m_MeshUniScale    = -1;
	GLint  m_MeshUniRes      = -1;
	GLint  m_MeshUniTile     = -1;
	GLint  m_MeshUniBase     = -1;
	GLint  m_MeshUniEmissive = -1;
	GLint  m_MeshUniTint     = -1;
	GLint  m_MeshUniLit      = -1;

	// ── 스킨 메시 ──
	GLuint m_SkinProg        = 0;
	GLint  m_SkinAttribPos   = -1;
	GLint  m_SkinAttribNrm   = -1;
	GLint  m_SkinAttribJnt   = -1;
	GLint  m_SkinAttribWgt   = -1;
	GLint  m_SkinUniOrigin   = -1;
	GLint  m_SkinUniWorld    = -1;
	GLint  m_SkinUniYaw      = -1;
	GLint  m_SkinUniScale    = -1;
	GLint  m_SkinUniRes      = -1;
	GLint  m_SkinUniTile     = -1;
	GLint  m_SkinUniBase     = -1;
	GLint  m_SkinUniEmissive = -1;
	GLint  m_SkinUniTint     = -1;
	GLint  m_SkinUniLit      = -1;
	GLint  m_SkinUniJoints   = -1;

	// 프리미티브 하나 = 버퍼 한 쌍 + 머티리얼 색.
	// 머티리얼 이름이 가리키는 교체 가능한 색 슬롯.
	enum MeshColorSlot
	{
		SLOT_NONE,
		SLOT_SKIN,
		SLOT_HAIR,
		SLOT_CLOTH
	};

	struct MeshPrim
	{
		GLuint vbo = 0;
		GLuint ibo = 0;
		int    indexCount = 0;

		float base[3]     = { 1.0f, 1.0f, 1.0f };
		float emissive[3] = { 0.0f, 0.0f, 0.0f };

		int   colorSlot = SLOT_NONE;
		bool  skinned   = false;
	};

	struct GpuMesh
	{
		std::vector<MeshPrim> prims;
	};

	std::vector<GpuMesh> m_Meshes;

	// 씬 FBO 의 깊이 첨부. 메시가 생기면서 필요해졌다.
	GLuint m_SceneDepth = 0;

	// ── 텍스처 쿼드 (글리프) ──
	GLuint m_TexProg      = 0;
	GLint  m_TexAttribPos = -1;
	GLint  m_TexUniRect   = -1;
	GLint  m_TexUniUV     = -1;
	GLint  m_TexUniRes    = -1;
	GLint  m_TexUniColor  = -1;
	GLint  m_TexUniTex    = -1;

	// ── 물 / 불꽃 ──
	GLuint m_WaterProg      = 0;
	GLint  m_WaterAttribPos = -1;
	GLint  m_WaterUniRect   = -1;
	GLint  m_WaterUniRes    = -1;
	GLint  m_WaterUniWorld  = -1;
	GLint  m_WaterUniColor  = -1;
	GLint  m_WaterUniTime   = -1;
	GLint  m_WaterUniDepth  = -1;
	GLint  m_WaterUniLit    = -1;

	GLuint m_FlameProg      = 0;
	GLint  m_FlameAttribPos = -1;
	GLint  m_FlameUniRect   = -1;
	GLint  m_FlameUniRes    = -1;
	GLint  m_FlameUniTime   = -1;
	GLint  m_FlameUniSeed   = -1;
	GLint  m_FlameUniInten  = -1;

	// ── 사후처리 ──
	//
	// 블룸은 밉 체인이다. 절반 해상도에서 밝은 곳만 뽑고(Bright), 단계마다
	// 반씩 줄였다가(Down), 흐린 단계를 더하며 되올린다(Up).
	// 좁은 블러 한 번으로는 윤곽에 붙는 띠밖에 안 나와서 "빛이 번진다" 가
	// 아니라 "테가 생겼다" 로 보인다 — 그걸 고치려고 단계를 쌓는다.
	GLuint m_BrightProg      = 0;
	GLint  m_BrightAttribPos = -1;
	GLint  m_BrightUniScene  = -1;
	GLint  m_BrightUniTexel  = -1;
	GLint  m_BrightUniThr    = -1;
	GLint  m_BrightUniKnee   = -1;

	GLuint m_DownProg      = 0;
	GLint  m_DownAttribPos = -1;
	GLint  m_DownUniTex    = -1;
	GLint  m_DownUniTexel  = -1;

	GLuint m_UpProg      = 0;
	GLint  m_UpAttribPos = -1;
	GLint  m_UpUniTex    = -1;
	GLint  m_UpUniTexel  = -1;
	GLint  m_UpUniRadius = -1;

	GLuint m_CompProg        = 0;
	GLint  m_CompAttribPos   = -1;
	GLint  m_CompUniScene    = -1;
	GLint  m_CompUniBloom    = -1;
	GLint  m_CompUniStrength = -1;
	GLint  m_CompUniRes      = -1;
	GLint  m_CompUniDread    = -1;
	GLint  m_CompUniNight    = -1;
	GLint  m_CompUniTime     = -1;

	// ── 렌더 타깃 ──
	GLuint m_SceneFBO = 0;
	GLuint m_SceneTex = 0;

	// 블룸 단계. [0] 이 절반 해상도이고 뒤로 갈수록 반씩 작아진다.
	// 창이 작으면 끝 단계가 서지 않으니 실제로 선 개수를 따로 센다.
	static const int BLOOM_LEVELS = 5;

	GLuint m_BloomFBO[BLOOM_LEVELS] = { 0, 0, 0, 0, 0 };
	GLuint m_BloomTex[BLOOM_LEVELS] = { 0, 0, 0, 0, 0 };
	int    m_BloomW[BLOOM_LEVELS]   = { 0, 0, 0, 0, 0 };
	int    m_BloomH[BLOOM_LEVELS]   = { 0, 0, 0, 0, 0 };
	int    m_BloomCount = 0;

	Font m_FontSmall;
	Font m_FontBody;
	Font m_FontTitle;
};
