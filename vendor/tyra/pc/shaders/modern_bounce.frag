#version 450
// Bounced light at a quarter of the size: how much of the light that lies on
// things nearby comes back onto this one. From the picture itself, so only
// what is on it counts.
layout(set = 0, binding = 0) uniform sampler2D uScene;  // HDR, with mips
layout(set = 1, binding = 1) uniform sampler2D uDepth;
layout(set = 2, binding = 0, std140) uniform F {
  mat4 before;
  vec4 how, more, lens;
  vec4 hot[8];
} f;
layout(push_constant) uniform P { vec4 size; } p;  // drawn w h, image w h
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
float depth(vec2 uv) { return textureLod(uDepth, clamp(uv * p.size.xy, vec2(0.5), p.size.xy - 0.5) / p.size.zw, 0.0).r; }
vec3 place(vec2 uv, float d) {
  float z = f.lens.z / max(d, 1e-7);
  return vec3((uv.x * 2.0 - 1.0) * f.lens.x * z, (1.0 - uv.y * 2.0) * f.lens.y * z, -z);
}
void main() {
  outColor = vec4(0.0);
  float d = depth(vUV);
  if (d < f.lens.z / 120.0) return;  // too far off to matter
  vec2 px = 1.0 / p.size.xy, part = p.size.xy / p.size.zw;
  vec3 at = place(vUV, d);
  float dl = depth(vUV - vec2(px.x, 0)), dr = depth(vUV + vec2(px.x, 0)), du = depth(vUV - vec2(0, px.y)), dd = depth(vUV + vec2(0, px.y));
  vec3 a = abs(dl - d) < abs(dr - d) ? at - place(vUV - vec2(px.x, 0), dl) : place(vUV + vec2(px.x, 0), dr) - at;
  vec3 b = abs(du - d) < abs(dd - d) ? place(vUV - vec2(0, px.y), du) - at : at - place(vUV + vec2(0, px.y), dd);
  vec3 n = normalize(cross(a, b)), sum = vec3(0.0);
  float z = -at.z, reach = 1.6 + z * 0.06, wide = min(reach / (z * f.lens.y) * 0.5, 0.22);
  const int kTaps = 20;
  // What lies beyond the whole dots that are drawn may be anything at all.
  vec2 last = (max(floor(p.size.xy / 8.0), vec2(1.0)) - 0.52) / vec2(textureSize(uScene, 3));
  for (int i = 0; i < kTaps; i++) {
    float r = sqrt((float(i) + 0.5) / float(kTaps)), w = float(i) * 2.3999632;
    vec2 uv = vUV + vec2(cos(w) * p.size.y / p.size.x, sin(w)) * r * wide;
    if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) continue;
    float q = depth(uv);
    if (q < 1e-5) continue;
    vec3 v = place(uv, q) - at;
    float far2 = dot(v, v), up = dot(v, n) * inversesqrt(far2 + 1e-4);
    float in_ = max(1.0 - far2 / (reach * reach), 0.0);
    // Only what is well lit gives light on; the shade already has its own.
    vec3 c = min(textureLod(uScene, min(uv * part, last), 3.0).rgb, vec3(4.0));
    c *= smoothstep(0.10, 0.55, dot(c, vec3(0.30, 0.59, 0.11)));
    sum += c * (in_ * max(up - 0.08, 0.0));
  }
  outColor = vec4(sum / float(kTaps) * smoothstep(120.0, 70.0, z), 1.0);
}
