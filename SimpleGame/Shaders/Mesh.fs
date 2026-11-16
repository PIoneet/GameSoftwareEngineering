#version 330

in vec3 v_Normal;
in vec3 v_Color;

layout(location=0) out vec4 FragColor;

uniform vec3  u_Base;       // 머티리얼 baseColorFactor
uniform vec3  u_Emissive;
uniform vec3  u_Tint;       // 개체별 색 변주
uniform float u_Lit;        // 주변 밝기 (랜턴 감광)

void main()
{
	// 해 하나짜리 램버트. 쿼터뷰라 그림자는 지면 스프라이트가 대신 그린다.
	vec3  L = normalize(vec3(-0.45, -0.55, 0.70));
	float d = max(dot(normalize(v_Normal), L), 0.0);

	// 바닥을 깔아 완전히 검어지지 않게 한다. 어두운 톤이어도 형태는 읽혀야 한다.
	float shade = 0.44 + 0.56 * d;

	// glTF 의 baseColorFactor 는 **선형**이고 이 게임의 색은 sRGB 다.
	// 그대로 쓰면 전부 새까맣게 나온다 — fix.grass 는 선형 (0.047, 0.078, 0.027) 인데
	// 게임의 풀 타일은 (0.141, 0.196, 0.126) 이다.
	//
	// 근거: 이 변환을 걸면 nature_catalog.json 의 base_color 와 정확히 맞는다.
	// fix.grass → (0.249, 0.314, 0.194), 카탈로그 nat_ground_grass → [0.24, 0.31, 0.18].
	vec3 base = pow(u_Base,     vec3(1.0 / 2.2));
	vec3 emis = pow(u_Emissive, vec3(1.0 / 2.2));

	// COLOR_0 은 색이 아니라 배율이라(FORMAT.md 3절) 감마를 먹이지 않는다.
	vec3 c = base * v_Color * u_Tint * shade * u_Lit + emis;

	FragColor = vec4(c, 1.0);
}
