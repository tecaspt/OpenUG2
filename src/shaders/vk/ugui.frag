#version 450
layout(location=0) in vec2 vL; layout(location=1) in vec4 vS; layout(location=2) in vec2 vM; layout(location=3) in vec4 vC;
layout(set=0,binding=1) uniform sampler2D uTex;
layout(set=0,binding=0,std140) uniform Params { mat4 proj; vec2 pixelCenter; float px; } p;
layout(location=0) out vec4 outColor;
float sdBox(vec2 p, vec2 b, float r) {
  r = min(r, min(b.x, b.y));
  vec2 d = abs(p) - (b - vec2(r));
  return length(max(d, vec2(0.0))) + min(max(d.x, d.y), 0.0) - r;
}
void main() {
  float m = vM.x;
  if (m > 7.5) {
    vec4 c = texture(uTex, vL) * vC;
    c.rgb *= 2.0;
    outColor = c;
    return;
  }
  float cov = 1.0;
  float tx = texture(uTex, vL).a;
  if (m < 0.5) {
    cov = clamp(0.5 - sdBox(vL, vS.xy, vS.z) * p.px, 0.0, 1.0);
  } else if (m < 1.5) {
    float d = sdBox(vL, vS.xy, vS.z);
    float r = abs(d + vS.w * 0.5) - vS.w * 0.5;
    cov = clamp(0.5 - r * p.px, 0.0, 1.0);
  } else if (m < 2.5) {
    cov = tx;
  } else if (m < 3.5) {
    float k = length(vL / max(vS.xy, vec2(0.001)));
    cov = 1.0 - smoothstep(0.0, 1.0, k);
    cov = cov * cov;
  } else if (m < 4.5) {
    float d = sdBox(vL, vS.xy, vS.z);
    float r = abs(d + vS.w * 0.5) - vS.w * 0.5;
    float s = max(vM.y, 0.001);
    cov = exp(-(max(r, 0.0) * max(r, 0.0)) / (s * s)) * 0.9;
  } else if (m < 5.5) {
    cov = 1.0;
  } else if (m < 6.5) {
    float d = sdBox(vL, vS.xy, vS.z);
    float r = abs(d + vS.w * 0.5) - vS.w * 0.5;
    float a = atan(vL.y, vL.x) / 6.2831853 + 0.5;
    float behind = fract(vM.y - a);
    cov = clamp(0.5 - r * p.px, 0.0, 1.0) * clamp(1.0 - behind * 1.1, 0.0, 1.0);
  } else {
    float d = length(vL - vec2(vS.x, vS.y)) - vS.z;
    cov = clamp(0.5 - d * p.px, 0.0, 1.0) * step(abs(vL.x), vS.x) * step(abs(vL.y), vS.y);
  }
  outColor = vec4(vC.rgb, vC.a * cov);
}
