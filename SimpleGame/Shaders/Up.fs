#version 330

in vec2 v_UV;
layout(location=0) out vec4 FragColor;

uniform sampler2D u_Tex;
uniform vec2      u_Texel;    // 읽는 쪽(한 단계 아래, 더 흐린) 텍셀의 UV 크기
uniform float     u_Radius;   // 텍셀 배수. 글로우가 퍼지는 폭

// 9탭 텐트 확대. 흐린 단계를 한 단계 위에 더하며 올라간다.
// 호출하는 쪽이 가산 블렌딩(GL_ONE, GL_ONE)으로 걸어 둔다 — 단계마다
// 더해져야 좁은 심지부터 넓은 달무리까지 한 장에 겹친다.
//
// 텐트(삼각) 가중치를 쓰는 이유: 바이리니어 확대만 하면 단계 사이에
// 계단이 보인다. 가우시안을 또 돌리는 것보다 싸고 결과가 비슷하다.
void main()
{
	vec2 o = u_Texel * u_Radius;

	vec3 a = texture(u_Tex, v_UV + vec2(-o.x,  o.y)).rgb;
	vec3 b = texture(u_Tex, v_UV + vec2( 0.0,  o.y)).rgb;
	vec3 c = texture(u_Tex, v_UV + vec2( o.x,  o.y)).rgb;
	vec3 d = texture(u_Tex, v_UV + vec2(-o.x,  0.0)).rgb;
	vec3 e = texture(u_Tex, v_UV).rgb;
	vec3 f = texture(u_Tex, v_UV + vec2( o.x,  0.0)).rgb;
	vec3 g = texture(u_Tex, v_UV + vec2(-o.x, -o.y)).rgb;
	vec3 h = texture(u_Tex, v_UV + vec2( 0.0, -o.y)).rgb;
	vec3 i = texture(u_Tex, v_UV + vec2( o.x, -o.y)).rgb;

	vec3 sum = e * 4.0;

	sum += (b + d + f + h) * 2.0;
	sum += (a + c + g + i);

	FragColor = vec4(sum * (1.0 / 16.0), 1.0);
}
