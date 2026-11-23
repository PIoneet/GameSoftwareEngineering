#version 330

// 스킨이 걸린 메시. Mesh.vs 와 투영·깊이 식이 **똑같아야** 한다 —
// 캐릭터와 소품이 한 화면에서 앞뒤가 맞아야 하기 때문이다.

in vec3 a_Pos;
in vec3 a_Normal;
in vec4 a_Joints;    // 본 번호 넷. 정수지만 float 로 올린다 (정수 속성 설정을 피하려고)
in vec4 a_Weights;   // 합이 1

// 휴머노이드 29, 4족 34. 넉넉히 40 으로 잡았다.
uniform mat4  u_Joints[40];

uniform vec2  u_Origin;
uniform vec3  u_World;
uniform vec2  u_Yaw;
uniform float u_Scale;
uniform vec2  u_Resolution;
uniform vec2  u_Tile;

out vec3 v_Normal;
out vec3 v_Color;

void main()
{
	// 네 본의 영향을 가중 합한다. 행렬을 먼저 섞고 한 번만 곱하는 쪽이
	// 정점마다 네 번 변환하는 것보다 싸다.
	mat4 skin = a_Weights.x * u_Joints[int(a_Joints.x)]
	          + a_Weights.y * u_Joints[int(a_Joints.y)]
	          + a_Weights.z * u_Joints[int(a_Joints.z)]
	          + a_Weights.w * u_Joints[int(a_Joints.w)];

	vec3 skinned = (skin * vec4(a_Pos, 1.0)).xyz * u_Scale;

	// glTF 는 Y-up. 게임은 Z-up 이라 (x, -z, y) 로 받는다 (FORMAT.md 2절).
	vec3 g = vec3(skinned.x, -skinned.z, skinned.y);

	vec2 r = vec2(g.x * u_Yaw.x - g.y * u_Yaw.y,
	              g.x * u_Yaw.y + g.y * u_Yaw.x);

	float gx = u_World.x + r.x;
	float gy = u_World.y + r.y;
	float gh = u_World.z + g.z;

	float sx = u_Origin.x + (gx - gy) * (u_Tile.x * 0.5);
	float sy = u_Origin.y + (gx + gy) * (u_Tile.y * 0.5) - gh * u_Tile.y;

	// 깊이는 x + y 뿐. 높이는 넣지 않는다 (CLAUDE.md 4-1).
	float depth = gx + gy;

	vec2 ndc = vec2(sx / u_Resolution.x * 2.0 - 1.0,
	                1.0 - sy / u_Resolution.y * 2.0);

	gl_Position = vec4(ndc, 1.0 - depth / 256.0, 1.0);

	vec3 n = mat3(skin) * a_Normal;
	vec3 gn = vec3(n.x, -n.z, n.y);

	v_Normal = vec3(gn.x * u_Yaw.x - gn.y * u_Yaw.y,
	                gn.x * u_Yaw.y + gn.y * u_Yaw.x,
	                gn.z);

	// 캐릭터 메시에는 COLOR_0 가 없다. 색은 전부 머티리얼이 정한다.
	v_Color = vec3(1.0);
}
