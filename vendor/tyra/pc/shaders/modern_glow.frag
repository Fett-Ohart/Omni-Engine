#version 450
// The glow round bright things, at a quarter of the size: the picture's four
// smaller copies, each once more softened, added up.
layout(set = 0, binding = 0) uniform sampler2D uScene;  // HDR, with mips
layout(push_constant) uniform P { vec4 size; } p;  // drawn w h, image w h
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
void main() {
  vec2 part = p.size.xy / p.size.zw, uv = vUV * part;
  vec3 glow = vec3(0.0);
  for (int i = 2; i < 6; i++) {
    // What lies beyond the whole dots that are drawn may be anything at all.
    vec2 full = vec2(textureSize(uScene, i)), px = 0.5 / full, last = (max(floor(p.size.xy / float(1 << i)), vec2(1.0)) - 0.52) / full;  // lastOf() in modern_tone.frag
    for (int k = 0; k < 4; k++) {
      vec2 at = uv + px * vec2(k % 2 == 0 ? -1 : 1, k < 2 ? -1 : 1);
      glow += textureLod(uScene, min(at, last), float(i)).rgb;
    }
  }
  outColor = vec4(glow / 16.0, 1.0);
}
