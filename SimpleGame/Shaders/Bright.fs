#version 330

in vec2 v_UV;
layout(location=0) out vec4 FragColor;

uniform sampler2D u_Scene;
uniform vec2      u_Texel;       // 씬 한 텍셀의 UV 크기
uniform float     u_Threshold;   // 이 밝기 아래는 블룸에 들지 않는다
uniform float     u_Knee;        // 임계값 주변을 뭉개는 폭. 0 이면 칼같이 끊는다

const vec3 LUMA = vec3(0.299, 0.587, 0.114);

// 네 텍셀을 평균하되 밝은 쪽의 입김을 줄인다 (Karis average).
// 그냥 평균하면 아주 밝은 점 하나가 네 텍셀을 전부 끌어올린다. 그러면 카메라가
// 반 픽셀 움직일 때마다 블룸이 켜졌다 꺼져 반딧불처럼 깜빡인다.
vec3 Average4(vec3 a, vec3 b, vec3 c, vec3 d)
{
	float wa = 1.0 / (1.0 + dot(a, LUMA));
	float wb = 1.0 / (1.0 + dot(b, LUMA));
	float wc = 1.0 / (1.0 + dot(c, LUMA));
	float wd = 1.0 / (1.0 + dot(d, LUMA));

	return (a * wa + b * wb + c * wc + d * wd) / (wa + wb + wc + wd);
}

// 임계값을 2차 곡선으로 넘는다. 경계에서 뚝 끊으면 밝기가 흔들리는 픽셀
// (불꽃 테두리, 물 하이라이트)에서 블룸이 펄럭인다.
vec3 Prefilter(vec3 c)
{
	float lum  = dot(c, LUMA);
	float knee = max(u_Knee, 0.0001);

	float soft = clamp(lum - u_Threshold + knee, 0.0, 2.0 * knee);
	soft = soft * soft / (4.0 * knee);

	float k = max(soft, lum - u_Threshold) / max(lum, 0.0001);

	return c * max(k, 0.0);
}

// 블룸용 밝은 영역 추출 — 창문 불빛·모닥불·비석의 인광만 걸러낸다.
// 추출과 절반 축소를 한 패스에서 같이 한다. 풀해상도를 바이리니어 한 번으로
// 받으면 1픽셀짜리 밝은 선을 샘플이 넘겨 버려 깜빡임이 생긴다.
void main()
{
	vec2 t = u_Texel;

	vec3 a = texture(u_Scene, v_UV + t * vec2(-2.0,  2.0)).rgb;
	vec3 b = texture(u_Scene, v_UV + t * vec2( 0.0,  2.0)).rgb;
	vec3 c = texture(u_Scene, v_UV + t * vec2( 2.0,  2.0)).rgb;
	vec3 d = texture(u_Scene, v_UV + t * vec2(-2.0,  0.0)).rgb;
	vec3 e = texture(u_Scene, v_UV).rgb;
	vec3 f = texture(u_Scene, v_UV + t * vec2( 2.0,  0.0)).rgb;
	vec3 g = texture(u_Scene, v_UV + t * vec2(-2.0, -2.0)).rgb;
	vec3 h = texture(u_Scene, v_UV + t * vec2( 0.0, -2.0)).rgb;
	vec3 i = texture(u_Scene, v_UV + t * vec2( 2.0, -2.0)).rgb;

	vec3 j = texture(u_Scene, v_UV + t * vec2(-1.0,  1.0)).rgb;
	vec3 k = texture(u_Scene, v_UV + t * vec2( 1.0,  1.0)).rgb;
	vec3 l = texture(u_Scene, v_UV + t * vec2(-1.0, -1.0)).rgb;
	vec3 m = texture(u_Scene, v_UV + t * vec2( 1.0, -1.0)).rgb;

	// 가운데 네 점이 절반, 겹치는 2x2 네 묶음이 나머지 절반.
	vec3 sum = Average4(j, k, l, m) * 0.5;

	sum += Average4(a, b, d, e) * 0.125;
	sum += Average4(b, c, e, f) * 0.125;
	sum += Average4(d, e, g, h) * 0.125;
	sum += Average4(e, f, h, i) * 0.125;

	FragColor = vec4(Prefilter(sum), 1.0);
}
