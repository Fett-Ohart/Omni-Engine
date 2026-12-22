#version 450
#extension GL_GOOGLE_include_directive : require
// AMD FidelityFX Super Resolution 1 (vendor/ffx-fsr1, MIT): the edge-aware
// upscale. The small picture sits in the top left corner of its image.
layout(set = 0, binding = 0) uniform sampler2D uSmall;
layout(push_constant) uniform P { vec4 size; } p;  // small w h, output w h
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
#define A_GPU 1
#define A_GLSL 1
#include "ffx_a.h"
#define FSR_EASU_F 1
vec2 keep(vec2 q) {  // never read past the small picture's edge
  vec2 full = vec2(textureSize(uSmall, 0));
  return clamp(q, vec2(1.0) / full, (p.size.xy - 1.0) / full);
}
AF4 FsrEasuRF(AF2 q) { return textureGather(uSmall, keep(q), 0); }
AF4 FsrEasuGF(AF2 q) { return textureGather(uSmall, keep(q), 1); }
AF4 FsrEasuBF(AF2 q) { return textureGather(uSmall, keep(q), 2); }
#include "ffx_fsr1.h"
void main() {
  AU4 a, b, c, d;
  vec2 full = vec2(textureSize(uSmall, 0));
  FsrEasuCon(a, b, c, d, p.size.x, p.size.y, full.x, full.y, p.size.z, p.size.w);
  AF3 o;
  FsrEasuF(o, AU2(gl_FragCoord.xy), a, b, c, d);
  outColor = vec4(o, 1.0);
}
