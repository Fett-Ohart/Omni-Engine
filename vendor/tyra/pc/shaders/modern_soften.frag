#version 450
// Smooths the speckles of modern_corner.frag and modern_air.frag over their
// 4x4 squares, never across the edge of a thing. Four dots at a time: both say
// how near each of their dots is.
layout(set = 0, binding = 0) uniform sampler2D uCorner;
layout(set = 1, binding = 1) uniform sampler2D uDepth;
layout(set = 2, binding = 3) uniform sampler2D uAir;
layout(push_constant) uniform P { vec4 size; vec4 lens, sun; } p;  // drawn w h, image w h; sun.w: air that catches light
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
vec4 near(vec4 q, float d) { return max(1.0 - abs(q - d) / max(d, 1e-6) * 14.0, vec4(0.0)) + 1e-4; }
void main() {
  vec2 part = p.size.xy / p.size.zw, at = vUV * part;
  float d = textureLod(uDepth, at, 0.0).r;
  vec2 px = 1.0 / vec2(textureSize(uCorner, 0)), top = (floor(p.size.xy / 2.0) - 1.0) * px;  // beyond may be anything at all
  float shut = 0.0, w = 0.0, rays = 0.0;
  for (int k = 0; k < 4; k++) {
    // Between four dots.
    vec2 uv = min(at + (vec2(k & 1, k >> 1) * 2.0 - 0.5) * px, top);
    vec4 by = near(textureGather(uCorner, uv, 2), d);
    shut += dot(textureGather(uCorner, uv, 0), by), rays += dot(textureGather(uCorner, uv, 1), vec4(1.0)), w += dot(by, vec4(1.0));
  }
  vec2 air = vec2(0.0);
  if (p.sun.w > 0.0) {
    px = 1.0 / vec2(textureSize(uAir, 0)), top = (floor(p.size.xy / 4.0) - 1.0) * px;
    vec2 mid = (floor(at / px - 0.5) + 1.0) * px;  // the corner of four dots nearest to here
    float all = 0.0, here = max(d, p.lens.z / 80.0);  // as modern_air.frag has it
    for (int k = 0; k < 4; k++) {
      vec2 uv = min(mid + (vec2(k & 1, k >> 1) * 2.0 - 1.0) * px, top);
      vec4 by = near(textureGather(uAir, uv, 2), here), sun = textureGather(uAir, uv, 0), warm = textureGather(uAir, uv, 1);
      air += vec2(dot(sun * sun, by), dot(warm * warm, by)), all += dot(by, vec4(1.0));
    }
    air /= all;
  }
  outColor = vec4(shut / w, rays / 16.0, sqrt(air));
}
