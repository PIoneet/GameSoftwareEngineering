#version 330

in vec2 v_UV;
layout(location=0) out vec4 FragColor;

uniform sampler2D u_Tex;
uniform vec2      u_Texel;   // 읽는 쪽(한 단계 위) 텍셀의 UV 크기

// 13탭 축소. 밉 단계를 내려갈 때마다 부른다.
//
// 왜 13탭인가: 2x2 평균으로 내려가면 단계마다 격자 무늬가 남아 블룸이
// 네모지게 번진다. 겹치는 2x2 묶음 다섯 개로 받으면 그 결이 사라진다.
void main()
{
	vec2 t = u_Texel;

	vec3 a = texture(u_Tex, v_UV + t * vec2(-2.0,  2.0)).rgb;
	vec3 b = texture(u_Tex, v_UV + t * vec2( 0.0,  2.0)).rgb;
	vec3 c = texture(u_Tex, v_UV + t * vec2( 2.0,  2.0)).rgb;
	vec3 d = texture(u_Tex, v_UV + t * vec2(-2.0,  0.0)).rgb;
	vec3 e = texture(u_Tex, v_UV).rgb;
	vec3 f = texture(u_Tex, v_UV + t * vec2( 2.0,  0.0)).rgb;
	vec3 g = texture(u_Tex, v_UV + t * vec2(-2.0, -2.0)).rgb;
	vec3 h = texture(u_Tex, v_UV + t * vec2( 0.0, -2.0)).rgb;
	vec3 i = texture(u_Tex, v_UV + t * vec2( 2.0, -2.0)).rgb;

	vec3 j = texture(u_Tex, v_UV + t * vec2(-1.0,  1.0)).rgb;
	vec3 k = texture(u_Tex, v_UV + t * vec2( 1.0,  1.0)).rgb;
	vec3 l = texture(u_Tex, v_UV + t * vec2(-1.0, -1.0)).rgb;
	vec3 m = texture(u_Tex, v_UV + t * vec2( 1.0, -1.0)).rgb;

	vec3 sum = e * 0.125;

	sum += (a + c + g + i) * 0.03125;
	sum += (b + d + f + h) * 0.0625;
	sum += (j + k + l + m) * 0.125;

	FragColor = vec4(sum, 1.0);
}
