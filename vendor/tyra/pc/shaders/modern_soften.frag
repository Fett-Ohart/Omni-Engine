#version 450
// Smooths modern_corner.frag's speckles over their 4x4 square, never across
// the edge of a thing.
layout(set = 0, binding = 0) uniform sampler2D uCorner;
layout(set = 1, binding = 1) uniform sampler2D uDepth;
layout(push_constant) uniform P { vec4 size; } p;  // drawn w h, image w h
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
void main() {
  vec2 part = p.size.xy / p.size.zw, px = 1.0 / vec2(textureSize(uCorner, 0));
  vec2 top = part - px * 0.5;
  float d = textureLod(uDepth, vUV * part, 0.0).r;
  float shut = 0.0, w = 0.0, rays = 0.0;
  vec2 air = vec2(0.0);
  for (int y = -2; y < 2; y++)
    for (int x = -2; x < 2; x++) {
      vec2 uv = min(vUV * part + (vec2(x, y) + 0.5) * px, top);
      vec4 c = textureLod(uCorner, uv, 0.0);
      float q = textureLod(uDepth, uv, 0.0).r;
      float k = max(1.0 - abs(q - d) / max(d, 1e-6) * 14.0, 0.0) + 1e-4;
      shut += c.r * k;
      air += c.ba * c.ba * k;
      w += k;
      rays += c.g;
    }
  outColor = vec4(shut / w, rays / 16.0, sqrt(air / w));
}
