#include "stdafx.h"
#include "Renderer.h"
#include "Profiler.h"
#include "IsoMath.h"
#include "Skin.h"

#include <cstring>
#include <cmath>
#include <vector>

Renderer::Renderer(int windowSizeX, int windowSizeY)
{
	Initialize(windowSizeX, windowSizeY);
}

Renderer::~Renderer()
{
	DestroyTargets();

	if (m_VBOQuad)    glDeleteBuffers(1, &m_VBOQuad);
	if (m_VBODiamond) glDeleteBuffers(1, &m_VBODiamond);
	if (m_VBOEllipse) glDeleteBuffers(1, &m_VBOEllipse);

	if (m_SpriteProg) glDeleteProgram(m_SpriteProg);
	if (m_MeshProg)   glDeleteProgram(m_MeshProg);
	if (m_SkinProg)   glDeleteProgram(m_SkinProg);

	for (size_t i = 0; i < m_Meshes.size(); ++i)
	for (size_t k = 0; k < m_Meshes[i].prims.size(); ++k)
	{
		glDeleteBuffers(1, &m_Meshes[i].prims[k].vbo);
		glDeleteBuffers(1, &m_Meshes[i].prims[k].ibo);
	}
	if (m_TexProg)    glDeleteProgram(m_TexProg);
	if (m_WaterProg)  glDeleteProgram(m_WaterProg);
	if (m_FlameProg)  glDeleteProgram(m_FlameProg);
	if (m_BrightProg) glDeleteProgram(m_BrightProg);
	if (m_DownProg)   glDeleteProgram(m_DownProg);
	if (m_UpProg)     glDeleteProgram(m_UpProg);
	if (m_CompProg)   glDeleteProgram(m_CompProg);

	m_FontSmall.Destroy();
	m_FontBody.Destroy();
	m_FontTitle.Destroy();
}

void Renderer::Initialize(int windowSizeX, int windowSizeY)
{
	m_WindowSizeX = (float)windowSizeX;
	m_WindowSizeY = (float)windowSizeY;

	m_SpriteProg = CompileShaders("Sprite.vs",   "Sprite.fs");
	m_MeshProg   = CompileShaders("Mesh.vs",     "Mesh.fs");
	m_SkinProg   = CompileShaders("MeshSkin.vs", "Mesh.fs");   // 프래그먼트는 같다
	m_TexProg    = CompileShaders("Textured.vs", "Textured.fs");
	m_WaterProg  = CompileShaders("Water.vs",    "Water.fs");
	m_FlameProg  = CompileShaders("Flame.vs",    "Flame.fs");
	m_BrightProg = CompileShaders("Post.vs",     "Bright.fs");
	m_DownProg   = CompileShaders("Post.vs",     "Down.fs");
	m_UpProg     = CompileShaders("Post.vs",     "Up.fs");
	m_CompProg   = CompileShaders("Post.vs",     "Composite.fs");

	CreateVertexBufferObjects();

	// uniform / attribute 위치는 여기서 한 번만 조회한다.
	// 드로우 콜마다 조회하면 오브젝트가 늘어날수록 비용이 쌓인다.
	if (m_SpriteProg && m_TexProg && m_WaterProg && m_FlameProg &&
	    m_BrightProg && m_DownProg && m_UpProg && m_CompProg &&
	    m_VBOQuad && m_VBODiamond && m_VBOEllipse)
	{
		m_SpriteAttribPos = glGetAttribLocation(m_SpriteProg, "a_Position");
		m_SpriteUniRect   = glGetUniformLocation(m_SpriteProg, "u_Rect");
		m_SpriteUniColor  = glGetUniformLocation(m_SpriteProg, "u_Color");
		m_SpriteUniRes    = glGetUniformLocation(m_SpriteProg, "u_Resolution");
		m_SpriteUniRot    = glGetUniformLocation(m_SpriteProg, "u_Rot");
		m_SpriteUniDepth  = glGetUniformLocation(m_SpriteProg, "u_Depth");

		// 메시 프로그램은 실패해도 넘어간다. 그 경우 UploadMesh 가 -1 을 돌려주고
		// 소품은 2D 모델로 그려진다 — 화면이 심심해질 뿐 게임은 돈다.
		if (m_MeshProg == 0)
			printf("[MESH] Mesh 셰이더 컴파일 실패 — 2D 모델로 그립니다\n");

		m_MeshAttribPos   = glGetAttribLocation (m_MeshProg, "a_Pos");
		m_MeshAttribNrm   = glGetAttribLocation (m_MeshProg, "a_Normal");
		m_MeshAttribCol   = glGetAttribLocation (m_MeshProg, "a_Color");
		m_MeshUniOrigin   = glGetUniformLocation(m_MeshProg, "u_Origin");
		m_MeshUniWorld    = glGetUniformLocation(m_MeshProg, "u_World");
		m_MeshUniYaw      = glGetUniformLocation(m_MeshProg, "u_Yaw");
		m_MeshUniScale    = glGetUniformLocation(m_MeshProg, "u_Scale");
		m_MeshUniRes      = glGetUniformLocation(m_MeshProg, "u_Resolution");
		m_MeshUniTile     = glGetUniformLocation(m_MeshProg, "u_Tile");
		m_MeshUniBase     = glGetUniformLocation(m_MeshProg, "u_Base");
		m_MeshUniEmissive = glGetUniformLocation(m_MeshProg, "u_Emissive");
		m_MeshUniTint     = glGetUniformLocation(m_MeshProg, "u_Tint");
		m_MeshUniLit      = glGetUniformLocation(m_MeshProg, "u_Lit");

		if (m_SkinProg == 0)
			printf("[MESH] MeshSkin 셰이더 컴파일 실패 — 캐릭터는 2D 로 그립니다\n");

		m_SkinAttribPos   = glGetAttribLocation (m_SkinProg, "a_Pos");
		m_SkinAttribNrm   = glGetAttribLocation (m_SkinProg, "a_Normal");
		m_SkinAttribJnt   = glGetAttribLocation (m_SkinProg, "a_Joints");
		m_SkinAttribWgt   = glGetAttribLocation (m_SkinProg, "a_Weights");
		m_SkinUniOrigin   = glGetUniformLocation(m_SkinProg, "u_Origin");
		m_SkinUniWorld    = glGetUniformLocation(m_SkinProg, "u_World");
		m_SkinUniYaw      = glGetUniformLocation(m_SkinProg, "u_Yaw");
		m_SkinUniScale    = glGetUniformLocation(m_SkinProg, "u_Scale");
		m_SkinUniRes      = glGetUniformLocation(m_SkinProg, "u_Resolution");
		m_SkinUniTile     = glGetUniformLocation(m_SkinProg, "u_Tile");
		m_SkinUniBase     = glGetUniformLocation(m_SkinProg, "u_Base");
		m_SkinUniEmissive = glGetUniformLocation(m_SkinProg, "u_Emissive");
		m_SkinUniTint     = glGetUniformLocation(m_SkinProg, "u_Tint");
		m_SkinUniLit      = glGetUniformLocation(m_SkinProg, "u_Lit");
		m_SkinUniJoints   = glGetUniformLocation(m_SkinProg, "u_Joints");

		m_TexAttribPos = glGetAttribLocation(m_TexProg, "a_Position");
		m_TexUniRect   = glGetUniformLocation(m_TexProg, "u_Rect");
		m_TexUniUV     = glGetUniformLocation(m_TexProg, "u_UV");
		m_TexUniRes    = glGetUniformLocation(m_TexProg, "u_Resolution");
		m_TexUniColor  = glGetUniformLocation(m_TexProg, "u_Color");
		m_TexUniTex    = glGetUniformLocation(m_TexProg, "u_Tex");

		m_WaterAttribPos = glGetAttribLocation(m_WaterProg, "a_Position");
		m_WaterUniRect   = glGetUniformLocation(m_WaterProg, "u_Rect");
		m_WaterUniRes    = glGetUniformLocation(m_WaterProg, "u_Resolution");
		m_WaterUniWorld  = glGetUniformLocation(m_WaterProg, "u_World");
		m_WaterUniColor  = glGetUniformLocation(m_WaterProg, "u_Color");
		m_WaterUniTime   = glGetUniformLocation(m_WaterProg, "u_Time");
		m_WaterUniDepth  = glGetUniformLocation(m_WaterProg, "u_Depth");
		m_WaterUniLit    = glGetUniformLocation(m_WaterProg, "u_Lit");

		m_FlameAttribPos = glGetAttribLocation(m_FlameProg, "a_Position");
		m_FlameUniRect   = glGetUniformLocation(m_FlameProg, "u_Rect");
		m_FlameUniRes    = glGetUniformLocation(m_FlameProg, "u_Resolution");
		m_FlameUniTime   = glGetUniformLocation(m_FlameProg, "u_Time");
		m_FlameUniSeed   = glGetUniformLocation(m_FlameProg, "u_Seed");
		m_FlameUniInten  = glGetUniformLocation(m_FlameProg, "u_Intensity");

		m_BrightAttribPos = glGetAttribLocation (m_BrightProg, "a_Position");
		m_BrightUniScene  = glGetUniformLocation(m_BrightProg, "u_Scene");
		m_BrightUniTexel  = glGetUniformLocation(m_BrightProg, "u_Texel");
		m_BrightUniThr    = glGetUniformLocation(m_BrightProg, "u_Threshold");
		m_BrightUniKnee   = glGetUniformLocation(m_BrightProg, "u_Knee");

		m_DownAttribPos = glGetAttribLocation (m_DownProg, "a_Position");
		m_DownUniTex    = glGetUniformLocation(m_DownProg, "u_Tex");
		m_DownUniTexel  = glGetUniformLocation(m_DownProg, "u_Texel");

		m_UpAttribPos = glGetAttribLocation (m_UpProg, "a_Position");
		m_UpUniTex    = glGetUniformLocation(m_UpProg, "u_Tex");
		m_UpUniTexel  = glGetUniformLocation(m_UpProg, "u_Texel");
		m_UpUniRadius = glGetUniformLocation(m_UpProg, "u_Radius");

		m_CompAttribPos   = glGetAttribLocation (m_CompProg, "a_Position");
		m_CompUniScene    = glGetUniformLocation(m_CompProg, "u_Scene");
		m_CompUniBloom    = glGetUniformLocation(m_CompProg, "u_Bloom");
		m_CompUniStrength = glGetUniformLocation(m_CompProg, "u_BloomStrength");
		m_CompUniRes      = glGetUniformLocation(m_CompProg, "u_Resolution");
		m_CompUniDread    = glGetUniformLocation(m_CompProg, "u_Dread");
		m_CompUniNight    = glGetUniformLocation(m_CompProg, "u_Night");
		m_CompUniTime     = glGetUniformLocation(m_CompProg, "u_Time");

		m_Initialized = true;
	}

	// 한글 폰트. Malgun Gothic 이 없으면 GDI 가 HANGEUL_CHARSET 기준으로 대체한다.
	if (!m_FontSmall.Create(L"Malgun Gothic", 14, false))
		m_FontSmall.Create(L"Gulim", 14, false);

	if (!m_FontBody.Create(L"Malgun Gothic", 17, false))
		m_FontBody.Create(L"Gulim", 17, false);

	if (!m_FontTitle.Create(L"Malgun Gothic", 25, true))
		m_FontTitle.Create(L"Gulim", 25, true);

	m_TargetsOK = CreateTargets(windowSizeX, windowSizeY);

	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	// 깊이는 그리기 순서(painter's algorithm)로 해결한다.
	glDisable(GL_DEPTH_TEST);
}

bool Renderer::IsInitialized() const
{
	return m_Initialized;
}


// ─────────────────────────────────────────────────────────────────────────
//  렌더 타깃
// ─────────────────────────────────────────────────────────────────────────

// internalFormat 을 받는 이유: 블룸 단계만 부동소수점으로 잡는다.
// 8비트에 넓은 글로우를 담으면 계조가 띠로 보이고, 단계를 더해 올릴 때
// 1.0 에서 잘려 밝은 심지가 납작해진다.
static GLuint MakeColorTarget(int w, int h, GLint internalFormat, GLenum type, GLuint* fboOut)
{
	GLuint tex = 0;

	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D, tex);
	glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, w, h, 0, GL_RGBA, type, 0);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	GLuint fbo = 0;

	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);

	GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);

	if (status != GL_FRAMEBUFFER_COMPLETE)
	{
		glDeleteFramebuffers(1, &fbo);
		glDeleteTextures(1, &tex);

		*fboOut = 0;
		return 0;
	}

	*fboOut = fbo;

	return tex;
}

bool Renderer::CreateTargets(int w, int h)
{
	DestroyTargets();

	if (w < 1) w = 1;
	if (h < 1) h = 1;

	m_SceneTex = MakeColorTarget(w, h, GL_RGBA8, GL_UNSIGNED_BYTE, &m_SceneFBO);

	if (m_SceneTex == 0)
		return false;

	// 메시가 생기면서 씬 FBO 에 깊이가 필요해졌다. 블룸 타깃에는 필요 없다 —
	// 거기는 이미 그려진 그림을 흐리는 자리다.
	glGenRenderbuffers(1, &m_SceneDepth);
	glBindRenderbuffer(GL_RENDERBUFFER, m_SceneDepth);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);

	glBindFramebuffer(GL_FRAMEBUFFER, m_SceneFBO);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_SceneDepth);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);

	// 블룸 단계. 절반에서 시작해 반씩 줄인다. 넓은 달무리는 큰 커널로 뭉개는
	// 것보다 작은 그림을 흐려서 늘리는 쪽이 싸고 결이 곱다.
	int levelW = w / 2;
	int levelH = h / 2;

	m_BloomCount = 0;

	for (int i = 0; i < BLOOM_LEVELS; ++i)
	{
		// 4픽셀 아래로 내려가면 13탭이 자기 꼬리를 물어 의미가 없다.
		if (levelW < 4 || levelH < 4)
			break;

		m_BloomTex[i] = MakeColorTarget(levelW, levelH, GL_RGBA16F, GL_FLOAT, &m_BloomFBO[i]);

		// 부동소수점 타깃이 안 서는 드라이버면 8비트로 내려간다.
		// 띠가 보일 뿐 그림은 나온다 — 블룸 때문에 게임이 멈출 이유는 없다.
		if (m_BloomTex[i] == 0)
			m_BloomTex[i] = MakeColorTarget(levelW, levelH, GL_RGBA8, GL_UNSIGNED_BYTE, &m_BloomFBO[i]);

		if (m_BloomTex[i] == 0)
			break;

		m_BloomW[i] = levelW;
		m_BloomH[i] = levelH;

		++m_BloomCount;

		levelW /= 2;
		levelH /= 2;
	}

	// 한 단계도 못 세웠으면 사후처리를 걸 자리가 없다.
	if (m_BloomCount == 0)
		return false;

	return true;
}

void Renderer::DestroyTargets()
{
	if (m_SceneDepth) { glDeleteRenderbuffers(1, &m_SceneDepth); m_SceneDepth = 0; }
	if (m_SceneFBO) { glDeleteFramebuffers(1, &m_SceneFBO); m_SceneFBO = 0; }
	if (m_SceneTex) { glDeleteTextures(1, &m_SceneTex);     m_SceneTex = 0; }

	for (int i = 0; i < BLOOM_LEVELS; ++i)
	{
		if (m_BloomFBO[i]) { glDeleteFramebuffers(1, &m_BloomFBO[i]); m_BloomFBO[i] = 0; }
		if (m_BloomTex[i]) { glDeleteTextures(1, &m_BloomTex[i]);     m_BloomTex[i] = 0; }

		m_BloomW[i] = 0;
		m_BloomH[i] = 0;
	}

	m_BloomCount = 0;
}

void Renderer::Resize(int windowSizeX, int windowSizeY)
{
	m_WindowSizeX = (float)windowSizeX;
	m_WindowSizeY = (float)windowSizeY;

	m_TargetsOK = CreateTargets(windowSizeX, windowSizeY);
}


// ─────────────────────────────────────────────────────────────────────────
//  셰이더 / VBO
// ─────────────────────────────────────────────────────────────────────────

void Renderer::CreateVertexBufferObjects()
{
	float quad[] =
	{
		0.f, 0.f, 0.f,   1.f, 0.f, 0.f,   1.f, 1.f, 0.f,
		0.f, 0.f, 0.f,   1.f, 1.f, 0.f,   0.f, 1.f, 0.f,
	};

	// 같은 [0,1] 바운딩 박스 안의 마름모
	float diamond[] =
	{
		0.5f, 0.f, 0.f,   1.f, 0.5f, 0.f,   0.5f, 1.f, 0.f,
		0.5f, 0.f, 0.f,   0.5f, 1.f, 0.f,   0.f, 0.5f, 0.f,
	};

	glGenBuffers(1, &m_VBOQuad);
	glBindBuffer(GL_ARRAY_BUFFER, m_VBOQuad);
	glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);

	glGenBuffers(1, &m_VBODiamond);
	glBindBuffer(GL_ARRAY_BUFFER, m_VBODiamond);
	glBufferData(GL_ARRAY_BUFFER, sizeof(diamond), diamond, GL_STATIC_DRAW);

	// 단위 타원 — 중심에서 뻗는 삼각형들로 채운다.
	const int   segments = 24;
	const float twoPi    = 6.2831853f;

	std::vector<float> ellipse;
	ellipse.reserve(segments * 9);

	for (int i = 0; i < segments; ++i)
	{
		float a0 = twoPi * (float)i / (float)segments;
		float a1 = twoPi * (float)(i + 1) / (float)segments;

		float x0 = 0.5f + 0.5f * cosf(a0);
		float y0 = 0.5f + 0.5f * sinf(a0);
		float x1 = 0.5f + 0.5f * cosf(a1);
		float y1 = 0.5f + 0.5f * sinf(a1);

		ellipse.push_back(0.5f); ellipse.push_back(0.5f); ellipse.push_back(0.0f);
		ellipse.push_back(x0);   ellipse.push_back(y0);   ellipse.push_back(0.0f);
		ellipse.push_back(x1);   ellipse.push_back(y1);   ellipse.push_back(0.0f);
	}

	m_EllipseVerts = segments * 3;

	glGenBuffers(1, &m_VBOEllipse);
	glBindBuffer(GL_ARRAY_BUFFER, m_VBOEllipse);
	glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(ellipse.size() * sizeof(float)),
	             &ellipse[0], GL_STATIC_DRAW);
}

void Renderer::AddShader(GLuint shaderProgram, const char* shaderText, GLenum shaderType)
{
	GLuint shaderObj = glCreateShader(shaderType);

	if (shaderObj == 0)
	{
		std::cout << "Error creating shader type " << shaderType << "\n";
		return;
	}

	const GLchar* p[1]     = { shaderText };
	GLint         lengths[1] = { (GLint)strlen(shaderText) };

	glShaderSource(shaderObj, 1, p, lengths);
	glCompileShader(shaderObj);

	GLint success = 0;
	glGetShaderiv(shaderObj, GL_COMPILE_STATUS, &success);

	if (!success)
	{
		GLchar infoLog[1024] = { 0 };
		glGetShaderInfoLog(shaderObj, sizeof(infoLog), NULL, infoLog);

		std::cout << "Error compiling shader type " << shaderType << ": " << infoLog << "\n";
	}

	glAttachShader(shaderProgram, shaderObj);

	// 링크 후에는 프로그램이 참조를 갖는다. 여기서 지워야 셰이더 오브젝트가 남지 않는다.
	glDeleteShader(shaderObj);
}

bool Renderer::ReadShaderFile(const char* filename, std::string* target)
{
	// 실행 위치(VS 디버깅 / exe 직접 실행)에 따라 작업 디렉터리가 달라진다.
	const char* prefixes[] =
	{
		"./Shaders/",
		"./SimpleGame/Shaders/",
		"../SimpleGame/Shaders/",
		"../../SimpleGame/Shaders/",
	};

	for (int i = 0; i < 4; ++i)
	{
		std::string   path = std::string(prefixes[i]) + filename;
		std::ifstream file(path.c_str());

		if (file.fail())
			continue;

		std::string line;

		while (getline(file, line))
		{
			target->append(line);
			target->append("\n");
		}

		return true;
	}

	std::cout << "Shader file not found: " << filename << "\n";

	return false;
}

GLuint Renderer::CompileShaders(const char* filenameVS, const char* filenameFS)
{
	GLuint shaderProgram = glCreateProgram();

	if (shaderProgram == 0)
	{
		std::cout << "Error creating shader program\n";
		return 0;
	}

	std::string vs, fs;

	// 실패는 0 을 돌려준다. GLuint 에 -1 을 넣으면 거대한 양수가 되어 성공으로 오인된다.
	if (!ReadShaderFile(filenameVS, &vs) || !ReadShaderFile(filenameFS, &fs))
	{
		glDeleteProgram(shaderProgram);
		return 0;
	}

	AddShader(shaderProgram, vs.c_str(), GL_VERTEX_SHADER);
	AddShader(shaderProgram, fs.c_str(), GL_FRAGMENT_SHADER);

	GLint  success       = 0;
	GLchar errorLog[1024] = { 0 };

	glLinkProgram(shaderProgram);
	glGetProgramiv(shaderProgram, GL_LINK_STATUS, &success);

	if (success == 0)
	{
		glGetProgramInfoLog(shaderProgram, sizeof(errorLog), NULL, errorLog);
		std::cout << filenameVS << ", " << filenameFS << " link error\n" << errorLog << "\n";

		glDeleteProgram(shaderProgram);
		return 0;
	}

	glValidateProgram(shaderProgram);
	glGetProgramiv(shaderProgram, GL_VALIDATE_STATUS, &success);

	if (!success)
	{
		glGetProgramInfoLog(shaderProgram, sizeof(errorLog), NULL, errorLog);
		std::cout << filenameVS << ", " << filenameFS << " validate error\n" << errorLog << "\n";

		glDeleteProgram(shaderProgram);
		return 0;
	}

	std::cout << filenameVS << ", " << filenameFS << " compiled.\n";

	return shaderProgram;
}


// ─────────────────────────────────────────────────────────────────────────
//  프레임 흐름
// ─────────────────────────────────────────────────────────────────────────

void Renderer::Submit(int vertexCount, int counter)
{
	glDrawArrays(GL_TRIANGLES, 0, vertexCount);

	Prof::Add(counter);
}

void Renderer::BeginScene(float r, float g, float b)
{
	if (m_TargetsOK)
		glBindFramebuffer(GL_FRAMEBUFFER, m_SceneFBO);

	glViewport(0, 0, (int)m_WindowSizeX, (int)m_WindowSizeY);
	glClearColor(r, g, b, 1.0f);

	// 깊이도 같이 지운다. 기록은 메시 패스에서만 켜지므로 여기서는 풀어 둔다.
	glDepthMask(GL_TRUE);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glDepthMask(GL_FALSE);
	glDisable(GL_DEPTH_TEST);
}

void Renderer::EndScene()
{
	if (m_TargetsOK)
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::DrawFullscreen(GLint attribLocation)
{
	glEnableVertexAttribArray(attribLocation);
	glBindBuffer(GL_ARRAY_BUFFER, m_VBOQuad);
	glVertexAttribPointer(attribLocation, 3, GL_FLOAT, GL_FALSE, sizeof(float) * 3, 0);

	Submit(6, PROF_DC_POST);

	glDisableVertexAttribArray(attribLocation);
}

// ─────────────────────────────────────────────────────────────────────────
//  블룸 손잡이 — 빛 번짐이 거슬리면 여기 다섯 줄만 만진다
// ─────────────────────────────────────────────────────────────────────────

// 이 루마 아래는 블룸에 들지 않는다. 마을을 재어 보니 벽·지붕이 0.25 언저리,
// 창문 불빛이 0.8 쯤이다. 0.6 이면 빛만 걸리고, 더 내리면 벽이 따라 들어온다.
static const float BLOOM_THRESHOLD = 0.60f;

// 임계값을 넘어가는 구간의 폭. 0 이면 칼같이 끊어 경계에서 블룸이 펄럭인다.
static const float BLOOM_KNEE = 0.25f;

// 합성 때 얹는 양.
//
// 단계로 퍼뜨리면 **작은 광원일수록 봉우리가 낮아진다** — 넓게 번지는 대신
// 한 점의 밝기를 잃기 때문이다. 좁은 블러 한 장보다 세게 줘야 같은 세기로
// 보인다. 0.34 로 잡았다가 창문(6px)에서 글로우가 아예 안 보여 올린 값이다.
static const float BLOOM_STRENGTH = 0.85f;

// 업샘플 텐트 반경(텍셀 배수). 1.0 이 표준 3x3 텐트다. 키우면 넓고 묽게.
static const float BLOOM_RADIUS = 1.00f;

// 심연에서는 번짐을 좀 더 세게. 예전엔 합성 셰이더가 하던 일이다.
static const float BLOOM_DREAD_GAIN = 0.45f;

void Renderer::PostProcess(float dread, float night, float time)
{
	if (!m_Initialized || !m_TargetsOK)
		return;

	PROF_SCOPE(PROF_RND_POST);

	// 사후처리는 덮어쓰기다. 블렌딩이 켜져 있으면 결과가 섞인다.
	glDisable(GL_BLEND);
	glActiveTexture(GL_TEXTURE0);

	// ── 1) 밝은 부분만 뽑으면서 절반으로 줄인다 ──
	glBindFramebuffer(GL_FRAMEBUFFER, m_BloomFBO[0]);
	glViewport(0, 0, m_BloomW[0], m_BloomH[0]);

	glUseProgram(m_BrightProg);
	glBindTexture(GL_TEXTURE_2D, m_SceneTex);
	glUniform1i(m_BrightUniScene, 0);
	glUniform2f(m_BrightUniTexel, 1.0f / m_WindowSizeX, 1.0f / m_WindowSizeY);
	glUniform1f(m_BrightUniThr, BLOOM_THRESHOLD);
	glUniform1f(m_BrightUniKnee, BLOOM_KNEE);

	DrawFullscreen(m_BrightAttribPos);

	// ── 2) 내리막 : 단계마다 반씩 줄인다 ──
	glUseProgram(m_DownProg);
	glUniform1i(m_DownUniTex, 0);

	for (int i = 1; i < m_BloomCount; ++i)
	{
		glBindFramebuffer(GL_FRAMEBUFFER, m_BloomFBO[i]);
		glViewport(0, 0, m_BloomW[i], m_BloomH[i]);

		glBindTexture(GL_TEXTURE_2D, m_BloomTex[i - 1]);
		glUniform2f(m_DownUniTexel, 1.0f / (float)m_BloomW[i - 1], 1.0f / (float)m_BloomH[i - 1]);

		DrawFullscreen(m_DownAttribPos);
	}

	// ── 3) 오르막 : 흐린 단계를 더하며 되올린다 ──
	//
	// 가산으로 쌓는 이유: 좁은 심지와 넓은 달무리가 한 장에 겹쳐야 빛처럼
	// 보인다. 한 단계만 쓰면 굵기가 하나뿐이라 테두리로 읽힌다.
	glEnable(GL_BLEND);
	glBlendFunc(GL_ONE, GL_ONE);

	glUseProgram(m_UpProg);
	glUniform1i(m_UpUniTex, 0);
	glUniform1f(m_UpUniRadius, BLOOM_RADIUS);

	for (int i = m_BloomCount - 1; i > 0; --i)
	{
		glBindFramebuffer(GL_FRAMEBUFFER, m_BloomFBO[i - 1]);
		glViewport(0, 0, m_BloomW[i - 1], m_BloomH[i - 1]);

		glBindTexture(GL_TEXTURE_2D, m_BloomTex[i]);
		glUniform2f(m_UpUniTexel, 1.0f / (float)m_BloomW[i], 1.0f / (float)m_BloomH[i]);

		DrawFullscreen(m_UpAttribPos);
	}

	glDisable(GL_BLEND);

	// ── 4) 합성 → 백버퍼 ──
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glViewport(0, 0, (int)m_WindowSizeX, (int)m_WindowSizeY);

	glUseProgram(m_CompProg);

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, m_SceneTex);
	glUniform1i(m_CompUniScene, 0);

	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, m_BloomTex[0]);
	glUniform1i(m_CompUniBloom, 1);

	glUniform1f(m_CompUniStrength, BLOOM_STRENGTH * (1.0f + BLOOM_DREAD_GAIN * dread));
	glUniform2f(m_CompUniRes, m_WindowSizeX, m_WindowSizeY);
	glUniform1f(m_CompUniDread, dread);
	glUniform1f(m_CompUniNight, night);
	glUniform1f(m_CompUniTime, time);

	DrawFullscreen(m_CompAttribPos);

	// 텍스처를 걸어 둔 채 다음 프레임에 그 FBO 로 그리면 드라이버가 피드백
	// 루프로 잡는다. 블룸(1번)과 씬(0번) 둘 다 쓰고 나면 내려놓는다.
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, 0);

	// UI 는 이 뒤에 그려진다. 오르막에서 가산으로 바꿔 둔 블렌딩을 되돌리지
	// 않으면 글자와 패널이 희게 들뜬다.
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}


// ─────────────────────────────────────────────────────────────────────────
//  도형
// ─────────────────────────────────────────────────────────────────────────

void Renderer::DrawUnitShape(GLuint vbo, int vertexCount, float x, float y, float w, float h,
                             float r, float g, float b, float a,
                             float rotCos, float rotSin)
{
	if (!m_Initialized)
		return;

	glUseProgram(m_SpriteProg);

	glUniform4f(m_SpriteUniRect, x, y, w, h);
	glUniform4f(m_SpriteUniColor, r, g, b, a);
	glUniform2f(m_SpriteUniRes, m_WindowSizeX, m_WindowSizeY);

	// 유니폼의 기본값은 0 이다. 여기서 빠뜨리면 회전이 (0,0) 이 되어
	// 모든 도형이 한 점으로 무너진다.
	glUniform2f(m_SpriteUniRot, rotCos, rotSin);
	glUniform1f(m_SpriteUniDepth, m_SpriteDepth);

	glEnableVertexAttribArray(m_SpriteAttribPos);
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	glVertexAttribPointer(m_SpriteAttribPos, 3, GL_FLOAT, GL_FALSE, sizeof(float) * 3, 0);

	Submit(vertexCount, PROF_DC_SHAPE);

	glDisableVertexAttribArray(m_SpriteAttribPos);
}

void Renderer::DrawQuad(float x, float y, float w, float h,
                        float r, float g, float b, float a)
{
	DrawUnitShape(m_VBOQuad, 6, x, y, w, h, r, g, b, a);
}

void Renderer::DrawQuadRot(float cx, float cy, float w, float h, float angle,
                           float r, float g, float b, float a)
{
	DrawUnitShape(m_VBOQuad, 6, cx - w * 0.5f, cy - h * 0.5f, w, h, r, g, b, a,
	              cosf(angle), sinf(angle));
}

void Renderer::DrawDiamond(float cx, float cy, float w, float h,
                           float r, float g, float b, float a)
{
	DrawUnitShape(m_VBODiamond, 6, cx - w * 0.5f, cy - h * 0.5f, w, h, r, g, b, a);
}

void Renderer::DrawEllipse(float cx, float cy, float w, float h,
                           float r, float g, float b, float a)
{
	DrawUnitShape(m_VBOEllipse, m_EllipseVerts,
	              cx - w * 0.5f, cy - h * 0.5f, w, h, r, g, b, a);
}

void Renderer::DrawWater(float cx, float cy, float w, float h,
                         float worldX, float worldY, float depth, float lit, float time,
                         float r, float g, float b)
{
	if (!m_Initialized)
		return;

	glUseProgram(m_WaterProg);

	glUniform4f(m_WaterUniRect, cx - w * 0.5f, cy - h * 0.5f, w, h);
	glUniform2f(m_WaterUniRes, m_WindowSizeX, m_WindowSizeY);
	glUniform2f(m_WaterUniWorld, worldX, worldY);
	glUniform4f(m_WaterUniColor, r, g, b, 1.0f);
	glUniform1f(m_WaterUniTime, time);
	glUniform1f(m_WaterUniDepth, depth);
	glUniform1f(m_WaterUniLit, lit);

	glEnableVertexAttribArray(m_WaterAttribPos);
	glBindBuffer(GL_ARRAY_BUFFER, m_VBODiamond);
	glVertexAttribPointer(m_WaterAttribPos, 3, GL_FLOAT, GL_FALSE, sizeof(float) * 3, 0);

	Submit(6, PROF_DC_SHAPE);

	glDisableVertexAttribArray(m_WaterAttribPos);
}

void Renderer::DrawFlame(float cx, float cyBase, float w, float h,
                         float time, float seed, float intensity)
{
	if (!m_Initialized)
		return;

	glUseProgram(m_FlameProg);

	glUniform4f(m_FlameUniRect, cx - w * 0.5f, cyBase - h, w, h);
	glUniform2f(m_FlameUniRes, m_WindowSizeX, m_WindowSizeY);
	glUniform1f(m_FlameUniTime, time);
	glUniform1f(m_FlameUniSeed, seed);
	glUniform1f(m_FlameUniInten, intensity);

	glEnableVertexAttribArray(m_FlameAttribPos);
	glBindBuffer(GL_ARRAY_BUFFER, m_VBOQuad);
	glVertexAttribPointer(m_FlameAttribPos, 3, GL_FLOAT, GL_FALSE, sizeof(float) * 3, 0);

	Submit(6, PROF_DC_SHAPE);

	glDisableVertexAttribArray(m_FlameAttribPos);
}


// ─────────────────────────────────────────────────────────────────────────
//  메시
// ─────────────────────────────────────────────────────────────────────────

int Renderer::UploadMesh(const GltfMesh& mesh, const std::vector<GltfMaterial>& materials)
{
	if (!m_Initialized || m_MeshProg == 0)
		return -1;

	GpuMesh out;

	for (size_t i = 0; i < mesh.prims.size(); ++i)
	{
		const GltfPrimitive& p = mesh.prims[i];

		int verts = p.VertexCount();

		if (verts <= 0 || p.indices.empty())
			continue;

		// position 3 + normal 3 + color 3 으로 엮는다. 버퍼를 셋으로 나누면
		// 드로우마다 바인딩이 셋이 된다 — 메시가 백 개 넘으니 묶는 쪽이 낫다.
		std::vector<float> packed;
		packed.resize((size_t)verts * 9);

		bool hasNormal = ((int)p.normal.size() >= verts * 3);
		bool hasColor  = ((int)p.color.size()  >= verts * 4);

		for (int v = 0; v < verts; ++v)
		{
			float* d = &packed[(size_t)v * 9];

			d[0] = p.position[v * 3 + 0];
			d[1] = p.position[v * 3 + 1];
			d[2] = p.position[v * 3 + 2];

			d[3] = hasNormal ? p.normal[v * 3 + 0] : 0.0f;
			d[4] = hasNormal ? p.normal[v * 3 + 1] : 1.0f;
			d[5] = hasNormal ? p.normal[v * 3 + 2] : 0.0f;

			// COLOR_0 는 색이 아니라 배율이다 (FORMAT.md 3절). 없으면 1 이다.
			d[6] = hasColor ? p.color[v * 4 + 0] : 1.0f;
			d[7] = hasColor ? p.color[v * 4 + 1] : 1.0f;
			d[8] = hasColor ? p.color[v * 4 + 2] : 1.0f;
		}

		MeshPrim gp;

		glGenBuffers(1, &gp.vbo);
		glBindBuffer(GL_ARRAY_BUFFER, gp.vbo);
		glBufferData(GL_ARRAY_BUFFER, packed.size() * sizeof(float), packed.data(), GL_STATIC_DRAW);

		glGenBuffers(1, &gp.ibo);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gp.ibo);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, p.indices.size() * sizeof(unsigned int),
		             p.indices.data(), GL_STATIC_DRAW);

		gp.indexCount = (int)p.indices.size();

		if (p.material >= 0 && p.material < (int)materials.size())
		{
			const GltfMaterial& m = materials[p.material];

			for (int k = 0; k < 3; ++k)
			{
				gp.base[k]     = m.baseColor[k];
				gp.emissive[k] = m.emissive[k];
			}
		}

		out.prims.push_back(gp);
	}

	if (out.prims.empty())
		return -1;

	m_Meshes.push_back(out);

	return (int)m_Meshes.size() - 1;
}

namespace
{
	// 머티리얼 이름이 교체 가능한 색 슬롯을 가리키는가 (FORMAT.md 3절).
	// slot.* 는 개체마다 갈아끼우고, fix.* 와 emit.* 는 고정이다.
	//
	// 사람과 짐승이 슬롯 **번호를 공유한다.** 이름만 다르고 쓰임이 같아서
	// (몸 · 머리 · 액센트) slotColors 배열을 하나로 유지할 수 있다 — 짐승
	// 때문에 4~6 번을 새로 파면 셰이더 유니폼과 인스턴스 자료가 같이 늘어난다.
	int SlotFromMaterial(const std::string& name)
	{
		if (name == "slot.skin"  || name == "slot.fur_main")  return 1;   // SLOT_SKIN
		if (name == "slot.hair"  || name == "slot.fur_belly") return 2;   // SLOT_HAIR

		// 사슴만 눈이 slot 이다. 개과 · 고양이과는 emit.eye_glow 로 고정이다.
		if (name == "slot.cloth_main" || name == "slot.eye")  return 3;   // SLOT_CLOTH

		return 0;
	}
}

int Renderer::UploadSkinnedMesh(const GltfMesh& mesh, const std::vector<GltfMaterial>& materials)
{
	if (!m_Initialized || m_SkinProg == 0)
		return -1;

	GpuMesh out;

	for (size_t i = 0; i < mesh.prims.size(); ++i)
	{
		const GltfPrimitive& p = mesh.prims[i];

		int verts = p.VertexCount();

		if (verts <= 0 || p.indices.empty())
			continue;

		bool hasSkin = ((int)p.joints.size()  >= verts * 4)
		            && ((int)p.weights.size() >= verts * 4);

		if (!hasSkin)
			continue;

		bool hasNormal = ((int)p.normal.size() >= verts * 3);

		// pos 3 + normal 3 + joints 4 + weights 4 = 14
		std::vector<float> packed;
		packed.resize((size_t)verts * 14);

		for (int v = 0; v < verts; ++v)
		{
			float* d = &packed[(size_t)v * 14];

			d[0] = p.position[v * 3 + 0];
			d[1] = p.position[v * 3 + 1];
			d[2] = p.position[v * 3 + 2];

			d[3] = hasNormal ? p.normal[v * 3 + 0] : 0.0f;
			d[4] = hasNormal ? p.normal[v * 3 + 1] : 1.0f;
			d[5] = hasNormal ? p.normal[v * 3 + 2] : 0.0f;

			// 본 번호는 정수지만 float 로 싣는다. 정수 속성(glVertexAttribIPointer)을
			// 따로 쓰지 않아도 되고, 29~34 범위라 float 정밀도로 넉넉하다.
			for (int k = 0; k < 4; ++k)
			{
				d[6 + k]  = (float)p.joints[v * 4 + k];
				d[10 + k] = p.weights[v * 4 + k];
			}
		}

		MeshPrim gp;
		gp.skinned = true;

		glGenBuffers(1, &gp.vbo);
		glBindBuffer(GL_ARRAY_BUFFER, gp.vbo);
		glBufferData(GL_ARRAY_BUFFER, packed.size() * sizeof(float), packed.data(), GL_STATIC_DRAW);

		glGenBuffers(1, &gp.ibo);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gp.ibo);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, p.indices.size() * sizeof(unsigned int),
		             p.indices.data(), GL_STATIC_DRAW);

		gp.indexCount = (int)p.indices.size();

		if (p.material >= 0 && p.material < (int)materials.size())
		{
			const GltfMaterial& m = materials[p.material];

			for (int k = 0; k < 3; ++k)
			{
				gp.base[k]     = m.baseColor[k];
				gp.emissive[k] = m.emissive[k];
			}

			gp.colorSlot = SlotFromMaterial(m.name);
		}

		out.prims.push_back(gp);
	}

	if (out.prims.empty())
		return -1;

	m_Meshes.push_back(out);

	return (int)m_Meshes.size() - 1;
}

void Renderer::DrawSkinned(const int* meshIds, int meshCount,
                           float originX, float originY,
                           float wx, float wy, float h, float yaw, float scale,
                           const float* jointMatrices, int jointCount,
                           const float* slotColors, float lit,
                           const float* tint)
{
	if (!m_Initialized || m_SkinProg == 0 || meshIds == 0 || meshCount <= 0)
		return;

	if (jointMatrices == 0 || jointCount <= 0)
		return;

	glDepthMask(GL_TRUE);
	glEnable(GL_CULL_FACE);
	glCullFace(GL_BACK);

	glUseProgram(m_SkinProg);

	glUniform2f(m_SkinUniOrigin, originX, originY);
	glUniform3f(m_SkinUniWorld,  wx, wy, h);
	glUniform2f(m_SkinUniYaw,    cosf(yaw), sinf(yaw));
	glUniform1f(m_SkinUniScale,  scale);
	glUniform2f(m_SkinUniRes,    m_WindowSizeX, m_WindowSizeY);
	glUniform2f(m_SkinUniTile,   TILE_W, TILE_H);
	if (tint != 0)
		glUniform3f(m_SkinUniTint, tint[0], tint[1], tint[2]);
	else
		glUniform3f(m_SkinUniTint, 1.0f, 1.0f, 1.0f);

	glUniform1f(m_SkinUniLit,    lit);

	if (jointCount > MAX_JOINTS)
		jointCount = MAX_JOINTS;

	glUniformMatrix4fv(m_SkinUniJoints, jointCount, GL_FALSE, jointMatrices);

	glEnableVertexAttribArray(m_SkinAttribPos);

	if (m_SkinAttribNrm >= 0) glEnableVertexAttribArray(m_SkinAttribNrm);
	if (m_SkinAttribJnt >= 0) glEnableVertexAttribArray(m_SkinAttribJnt);
	if (m_SkinAttribWgt >= 0) glEnableVertexAttribArray(m_SkinAttribWgt);

	const GLsizei stride = sizeof(float) * 14;

	// 여기부터는 파츠를 바꿔 가며 버퍼만 갈아 끼운다. 프로그램도 유니폼도
	// 그대로라 한 사람을 그리는 비용이 파츠 수에 거의 비례하지 않는다.
	for (int mi = 0; mi < meshCount; ++mi)
	{
		int id = meshIds[mi];

		if (id < 0 || id >= (int)m_Meshes.size())
			continue;

		const GpuMesh& mesh = m_Meshes[id];

		for (size_t i = 0; i < mesh.prims.size(); ++i)
		{
			const MeshPrim& p = mesh.prims[i];

			// 교체 가능한 슬롯이면 인물의 색으로 갈아끼운다.
			// slotColors 는 선형으로 들어온다 — 프래그먼트가 sRGB 로 올린다.
			const float* base = p.base;

			if (p.colorSlot != SLOT_NONE && slotColors != 0)
				base = slotColors + (p.colorSlot - 1) * 3;

			glUniform3f(m_SkinUniBase,     base[0], base[1], base[2]);
			glUniform3f(m_SkinUniEmissive, p.emissive[0], p.emissive[1], p.emissive[2]);

			glBindBuffer(GL_ARRAY_BUFFER, p.vbo);
			glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p.ibo);

			glVertexAttribPointer(m_SkinAttribPos, 3, GL_FLOAT, GL_FALSE, stride, (void*)0);

			if (m_SkinAttribNrm >= 0)
				glVertexAttribPointer(m_SkinAttribNrm, 3, GL_FLOAT, GL_FALSE, stride, (void*)(sizeof(float) * 3));

			if (m_SkinAttribJnt >= 0)
				glVertexAttribPointer(m_SkinAttribJnt, 4, GL_FLOAT, GL_FALSE, stride, (void*)(sizeof(float) * 6));

			if (m_SkinAttribWgt >= 0)
				glVertexAttribPointer(m_SkinAttribWgt, 4, GL_FLOAT, GL_FALSE, stride, (void*)(sizeof(float) * 10));

			glDrawElements(GL_TRIANGLES, p.indexCount, GL_UNSIGNED_INT, 0);

			Prof::Add(PROF_DC_SHAPE);
		}
	}

	glDisableVertexAttribArray(m_SkinAttribPos);

	if (m_SkinAttribNrm >= 0) glDisableVertexAttribArray(m_SkinAttribNrm);
	if (m_SkinAttribJnt >= 0) glDisableVertexAttribArray(m_SkinAttribJnt);
	if (m_SkinAttribWgt >= 0) glDisableVertexAttribArray(m_SkinAttribWgt);

	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

	glDisable(GL_CULL_FACE);
	glDepthMask(GL_FALSE);
}

// 액터를 그리는 구간을 연다.
//
// 이 안에서는 깊이를 **읽는다.** 쓰는 것은 불투명한 메시뿐이다 — 스프라이트는
// 알파가 있어서(그림자·빛무리) 깊이를 남기면 뒤에 오는 것이 통째로 가려진다.
// 스프라이트끼리의 앞뒤는 지금처럼 정렬이 맡는다.
void Renderer::BeginMeshPass()
{
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_LESS);
	glDepthMask(GL_FALSE);
}

void Renderer::EndMeshPass()
{
	glDisable(GL_DEPTH_TEST);
	glDepthMask(GL_FALSE);

	// 다음 프레임의 스프라이트가 깊이를 물려받지 않게 풀어 둔다.
	m_SpriteDepth = -1.0f;
}

void Renderer::SetSpriteDepth(float worldDepth)
{
	m_SpriteDepth = worldDepth;
}

void Renderer::DrawMesh(int id, float originX, float originY,
                        float wx, float wy, float h, float yaw, float scale,
                        float tintR, float tintG, float tintB, float lit)
{
	if (!m_Initialized || id < 0 || id >= (int)m_Meshes.size())
		return;

	const GpuMesh& mesh = m_Meshes[id];

	// 메시만 깊이를 남긴다. 뒷면은 버린다 — 집 안쪽 벽이 비쳐 보이지 않게.
	glDepthMask(GL_TRUE);
	glEnable(GL_CULL_FACE);
	glCullFace(GL_BACK);

	glUseProgram(m_MeshProg);

	glUniform2f(m_MeshUniOrigin, originX, originY);
	glUniform3f(m_MeshUniWorld,  wx, wy, h);
	glUniform2f(m_MeshUniYaw,    cosf(yaw), sinf(yaw));
	glUniform1f(m_MeshUniScale,  scale);
	glUniform2f(m_MeshUniRes,    m_WindowSizeX, m_WindowSizeY);
	glUniform2f(m_MeshUniTile,   TILE_W, TILE_H);
	glUniform3f(m_MeshUniTint,   tintR, tintG, tintB);
	glUniform1f(m_MeshUniLit,    lit);

	glEnableVertexAttribArray(m_MeshAttribPos);

	if (m_MeshAttribNrm >= 0) glEnableVertexAttribArray(m_MeshAttribNrm);
	if (m_MeshAttribCol >= 0) glEnableVertexAttribArray(m_MeshAttribCol);

	for (size_t i = 0; i < mesh.prims.size(); ++i)
	{
		const MeshPrim& p = mesh.prims[i];

		glUniform3f(m_MeshUniBase,     p.base[0],     p.base[1],     p.base[2]);
		glUniform3f(m_MeshUniEmissive, p.emissive[0], p.emissive[1], p.emissive[2]);

		glBindBuffer(GL_ARRAY_BUFFER, p.vbo);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p.ibo);

		const GLsizei stride = sizeof(float) * 9;

		glVertexAttribPointer(m_MeshAttribPos, 3, GL_FLOAT, GL_FALSE, stride, (void*)0);

		if (m_MeshAttribNrm >= 0)
			glVertexAttribPointer(m_MeshAttribNrm, 3, GL_FLOAT, GL_FALSE, stride, (void*)(sizeof(float) * 3));

		if (m_MeshAttribCol >= 0)
			glVertexAttribPointer(m_MeshAttribCol, 3, GL_FLOAT, GL_FALSE, stride, (void*)(sizeof(float) * 6));

		glDrawElements(GL_TRIANGLES, p.indexCount, GL_UNSIGNED_INT, 0);

		Prof::Add(PROF_DC_SHAPE);
	}

	glDisableVertexAttribArray(m_MeshAttribPos);

	if (m_MeshAttribNrm >= 0) glDisableVertexAttribArray(m_MeshAttribNrm);
	if (m_MeshAttribCol >= 0) glDisableVertexAttribArray(m_MeshAttribCol);

	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

	glDisable(GL_CULL_FACE);
	glDepthMask(GL_FALSE);
}


// ─────────────────────────────────────────────────────────────────────────
//  텍스트
// ─────────────────────────────────────────────────────────────────────────

Font& Renderer::FontFor(TextFont font)
{
	switch (font)
	{
	case FONT_SMALL: return m_FontSmall;
	case FONT_TITLE: return m_FontTitle;
	case FONT_BODY:
	default:         return m_FontBody;
	}
}

void Renderer::DrawString(float x, float y, const wchar_t* text,
                          float r, float g, float b, float a, TextFont font)
{
	if (!m_Initialized || text == 0)
		return;

	Font& f = FontFor(font);

	if (f.Texture() == 0)
		return;

	// 글리프를 먼저 전부 구워 둔다. 그리는 도중에 구우면 Bake 가
	// 텍스처 바인딩을 건드려서 뒤따르는 글자가 깨진다.
	for (const wchar_t* p = text; *p != L'\0'; ++p)
		f.Get(*p);

	glUseProgram(m_TexProg);
	glUniform2f(m_TexUniRes, m_WindowSizeX, m_WindowSizeY);
	glUniform4f(m_TexUniColor, r, g, b, a);

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, f.Texture());
	glUniform1i(m_TexUniTex, 0);

	glEnableVertexAttribArray(m_TexAttribPos);
	glBindBuffer(GL_ARRAY_BUFFER, m_VBOQuad);
	glVertexAttribPointer(m_TexAttribPos, 3, GL_FLOAT, GL_FALSE, sizeof(float) * 3, 0);

	float penX = x;
	float top  = y - (float)f.Ascent();

	for (const wchar_t* p = text; *p != L'\0'; ++p)
	{
		const Glyph* g = f.Get(*p);

		if (g == 0)
			continue;

		if (g->w > 0)
		{
			glUniform4f(m_TexUniRect, penX, top, (float)g->w, (float)g->h);
			glUniform4f(m_TexUniUV, g->u0, g->v0, g->u1, g->v1);

			// 글자 한 자가 드로우 콜 하나다. UI 텍스트가 많으면 여기서 쌓인다.
			Submit(6, PROF_DC_TEXT);
		}

		penX += (float)g->advance;
	}

	glDisableVertexAttribArray(m_TexAttribPos);
	glBindTexture(GL_TEXTURE_2D, 0);
}

float Renderer::TextWidth(const wchar_t* text, TextFont font)
{
	return (float)FontFor(font).MeasureWidth(text);
}

float Renderer::LineHeight(TextFont font)
{
	return (float)FontFor(font).LineHeight();
}
