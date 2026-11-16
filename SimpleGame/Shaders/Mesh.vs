#version 330

// 3D 메시를 쿼터뷰 화면에 올린다.
//
// 투영 행렬을 쓰지 않는다. 2D 스프라이트가 쓰던 아이소 수식을 그대로 확장한 것이라
// 메시와 스프라이트가 한 화면에서 어긋나지 않는다 — 전환기에 둘이 섞여야 하므로
// 이게 가장 중요하다.
//
//   sx = (gx - gy) * TILE_W/2
//   sy = (gx + gy) * TILE_H/2 - gh * TILE_H

in vec3 a_Pos;
in vec3 a_Normal;
in vec3 a_Color;

uniform vec2  u_Origin;       // 카메라가 민 화면 원점
uniform vec3  u_World;        // 놓을 자리 (wx, wy, 높이 타일)
uniform vec2  u_Yaw;          // (cos, sin) — 지면에서 돌린다
uniform float u_Scale;
uniform vec2  u_Resolution;
uniform vec2  u_Tile;         // (TILE_W, TILE_H)

out vec3 v_Normal;
out vec3 v_Color;

void main()
{
	// glTF 는 Y-up / 전방 +Z. 게임은 Z-up 이라 (x, -z, y) 로 받는다 (FORMAT.md 2절).
	vec3 p = a_Pos * u_Scale;
	vec3 g = vec3(p.x, -p.z, p.y);

	vec2 r = vec2(g.x * u_Yaw.x - g.y * u_Yaw.y,
	              g.x * u_Yaw.y + g.y * u_Yaw.x);

	float gx = u_World.x + r.x;
	float gy = u_World.y + r.y;
	float gh = u_World.z + g.z;

	float sx = u_Origin.x + (gx - gy) * (u_Tile.x * 0.5);
	float sy = u_Origin.y + (gx + gy) * (u_Tile.y * 0.5) - gh * u_Tile.y;

	// 깊이는 x + y 뿐이다. 높이는 넣지 않는다 — 넣으면 언덕 위/아래의 앞뒤가
	// 뒤집힌다 (CLAUDE.md 4-1 과 같은 규약을 깊이 버퍼로 옮긴 것).
	float depth = gx + gy;

	vec2 ndc = vec2(sx / u_Resolution.x * 2.0 - 1.0,
	                1.0 - sy / u_Resolution.y * 2.0);

	gl_Position = vec4(ndc, 1.0 - depth / 256.0, 1.0);

	vec3 n = vec3(a_Normal.x, -a_Normal.z, a_Normal.y);

	v_Normal = vec3(n.x * u_Yaw.x - n.y * u_Yaw.y,
	                n.x * u_Yaw.y + n.y * u_Yaw.x,
	                n.z);

	v_Color = a_Color;
}
