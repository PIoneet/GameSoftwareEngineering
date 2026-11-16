/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)

This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/

#include "stdafx.h"
#include <iostream>
#include <cstdio>

// SetConsoleOutputCP 때문에 필요하다.
//
// 예전에는 freeglut.h 가 windows.h 를 끌어와서 저절로 됐다. GLEW 는 필요한 타입만
// 직접 선언하고 windows.h 를 포함하지 않으므로, 이제 여기서 직접 받아야 한다.
// 이 파일은 전부터 freeglut 을 통해 windows.h 영향권에 있었으니 범위는 그대로다
// (CLAUDE.md 4-5 의 매크로 함정).
#include <windows.h>

// glew.h 는 GLFW 보다 먼저 와야 GLFW 가 GL 헤더를 중복으로 끌어오지 않는다.
#include "Dependencies\glew.h"
#include "Dependencies\glfw\include\GLFW\glfw3.h"

#include "Renderer.h"
#include "Input.h"
#include "Game.h"
#include "Profiler.h"
#include "Monitor.h"

static const int WINDOW_W = 1280;
static const int WINDOW_H = 720;

Renderer* g_Renderer = NULL;
Game*     g_Game     = NULL;

static GLFWwindow* s_Window      = 0;
static int         s_PrevTimeMs  = 0;
static float       s_LastDt      = 0.0f;

// GLUT 의 glutGet(GLUT_ELAPSED_TIME) 과 같은 값을 돌려준다.
//
// glfwGetTime 은 초 단위 double 이라 더 정밀하지만, 일부러 밀리초 정수로 깎는다.
// dt 의 양자화가 달라지면 프레임 타이밍이 미세하게 달라지고, 프로파일러가
// 쌓아 둔 수치와 비교가 안 된다.
static int ElapsedMs()
{
	return (int)(glfwGetTime() * 1000.0);
}

void RenderScene(void)
{
	// GPU 질의는 실제 GL 명령만 감싸야 한다.
	Prof::GpuFrameBegin();

	g_Game->Render();

	Prof::GpuFrameEnd();

	glfwSwapBuffers(s_Window);

	// 계측은 UI 까지 다 그린 뒤 닫아야 한 프레임 전체가 잡힌다.
	Prof::EndFrame(s_LastDt);
}

void Idle(void)
{
	// 실시간 게임의 심장. 그리기만 반복하던 기존 구조와 달리
	// 경과 시간을 재서 Update 와 Render 를 분리한다.
	Prof::BeginFrame();

	int   now = ElapsedMs();
	float dt  = (float)(now - s_PrevTimeMs) / 1000.0f;
	s_PrevTimeMs = now;

	// 창을 끌거나 멈췄다 돌아오면 dt 가 크게 튄다. 한 프레임 분량으로 자른다.
	if (dt > 0.1f)
		dt = 0.1f;

	s_LastDt = dt;

	g_Game->Update(dt);
	Input::EndFrame();

	// 브라우저 요청 처리. 받을 게 없으면 즉시 돌아온다.
	Monitor::Poll();
}

// GLUT 의 reshape 은 창 크기를, GLFW 의 이 콜백은 프레임버퍼 크기를 준다.
// glViewport 와 FBO 가 원하는 것은 픽셀 수이므로 이쪽이 더 정확하다.
// 배율 100% 화면에서는 둘이 같은 값이다.
static void OnFramebufferSize(GLFWwindow* window, int w, int h)
{
	(void)window;

	if (h < 1) h = 1;

	glViewport(0, 0, w, h);

	g_Renderer->Resize(w, h);
	g_Game->Resize(w, h);
}

// GLUT 은 ASCII 문자를, GLFW 는 키 코드를 준다. 다행히 이 게임이 쓰는 키는
// 전부 겹친다 — GLFW_KEY_W 는 87 이고 'W' 도 87 이다. 숫자와 스페이스도 같다.
// 그래서 256 미만이면 그대로 넘긴다. Esc(GLFW 에서 256)만 따로 받는다.
static void OnKey(GLFWwindow* window, int key, int scancode, int action, int mods)
{
	(void)scancode;

	if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
	{
		glfwSetWindowShouldClose(window, GLFW_TRUE);
		return;
	}

	if (key < 0 || key > 255)
		return;

	if (action == GLFW_PRESS)
	{
		// P — 프로파일러 출력 on/off
		if (key == 'P')
		{
			Prof::SetEnabled(!Prof::Enabled());
			printf("\n-- 프로파일러: %s --\n", Prof::Enabled() ? "켜짐" : "꺼짐");
		}

		// GLFW_MOD_SHIFT 는 1 로 GLUT_ACTIVE_SHIFT 와 값이 같다. 그대로 넘긴다.
		Input::OnKeyDown((unsigned char)key, mods);
	}
	else if (action == GLFW_RELEASE)
	{
		Input::OnKeyUp((unsigned char)key);
	}

	// GLFW_REPEAT 은 버린다. 예전 glutIgnoreKeyRepeat(1) 과 같은 뜻이다 —
	// 누르고 있는 동안 Pressed 가 계속 서면 한 번 누른 것과 구별이 안 된다.
}

static void OnGlfwError(int code, const char* desc)
{
	printf("[GLFW] 오류 %d: %s\n", code, desc ? desc : "(설명 없음)");
}

int main(int argc, char **argv)
{
	(void)argc;
	(void)argv;

	// 소스는 /utf-8 로 컴파일되므로 narrow 리터럴이 UTF-8 바이트다.
	// 콘솔 기본 코드페이지(한국어 윈도우면 949)로는 한글이 깨진다.
	SetConsoleOutputCP(65001);

	glfwSetErrorCallback(OnGlfwError);

	if (!glfwInit())
	{
		std::cout << "GLFW initialization failed.\n";
		return -1;
	}

	// 예전 glutInitDisplayMode(GLUT_DEPTH | GLUT_DOUBLE | GLUT_RGBA) 에 해당한다.
	// GLFW 의 기본값과 같지만, 무엇에 기대고 있는지 드러나도록 적어 둔다.
	glfwWindowHint(GLFW_DOUBLEBUFFER, GLFW_TRUE);
	glfwWindowHint(GLFW_DEPTH_BITS,   24);
	glfwWindowHint(GLFW_RED_BITS,      8);
	glfwWindowHint(GLFW_GREEN_BITS,    8);
	glfwWindowHint(GLFW_BLUE_BITS,     8);

	// **코어 프로파일을 요구하지 않는다.** 이 렌더러는 VAO 없이 정점 속성을
	// 거는데, 코어에서는 VAO 가 없으면 드로우가 통째로 실패한다. freeglut 이
	// 주던 것과 같은 호환 컨텍스트를 그대로 받아야 결과가 달라지지 않는다.

	s_Window = glfwCreateWindow(WINDOW_W, WINDOW_H,
	                            "Ravenhold - The Name of the Sleeper (Prototype)", 0, 0);

	if (s_Window == 0)
	{
		std::cout << "Window creation failed.\n";
		glfwTerminate();

		return -1;
	}

	glfwSetWindowPos(s_Window, 60, 40);
	glfwMakeContextCurrent(s_Window);

	// **수직 동기를 끈다.** freeglut 은 걸지 않았고, 지금까지 프로파일러가 잰
	// 200fps 대 수치가 전부 이 상태의 것이다. 켜면 60 에 묶여 비교가 끊긴다.
	glfwSwapInterval(0);

	if (glewInit() != GLEW_OK)
	{
		std::cout << "GLEW initialization failed.\n";
		return -1;
	}
	if (!glewIsSupported("GL_VERSION_3_0"))
	{
		std::cout << "OpenGL 3.0 is not supported on this machine.\n";
		return -1;
	}

	g_Renderer = new Renderer(WINDOW_W, WINDOW_H);
	if (!g_Renderer->IsInitialized())
	{
		std::cout << "Renderer could not be initialized.\n";
		delete g_Renderer;
		return -1;
	}

	// GL 컨텍스트가 선 뒤에야 GPU 타이머 질의를 만들 수 있다.
	Prof::Init();

	g_Game = new Game();
	g_Game->Init(g_Renderer, WINDOW_W, WINDOW_H);

	// 실패해도 게임은 그대로 돈다. 포트가 막혀 있으면 조용히 꺼진 채로 둔다.
	Monitor::Start(8777);

	Input::Reset();

	glfwSetFramebufferSizeCallback(s_Window, OnFramebufferSize);
	glfwSetKeyCallback(s_Window, OnKey);

	printf("\n  라벤홀 — 프로토타입\n"
	       "  WASD 이동   E 상호작용   Space 공격   J 일지   C 능력치\n"
	       "  0 마을↔폐허   P 프로파일러 on/off   Esc 종료\n\n");

	s_PrevTimeMs = ElapsedMs();

	// glutMainLoop 가 돌려 주던 것을 직접 돈다.
	//
	// 순서가 중요하다. GLUT 은 이벤트를 처리한 뒤 Idle 을, 그다음 Display 를
	// 불렀다. 입력 → 갱신 → 그리기 순서가 어긋나면 한 프레임 늦게 반응한다.
	while (!glfwWindowShouldClose(s_Window))
	{
		glfwPollEvents();

		Idle();
		RenderScene();
	}

	Monitor::Stop();
	Prof::Shutdown();

	delete g_Game;
	delete g_Renderer;

	glfwDestroyWindow(s_Window);
	glfwTerminate();

	return 0;
}
