#version 450
#extension GL_GOOGLE_include_directive : require
// FSR 1's second half: sharpens what the upscale left soft.
layout(set = 0, binding = 0) uniform sampler2D uBig;
layout(push_constant) uniform P { vec4 size; float how; } p;  // 0 = most
layout(location = 0) out vec4 outColor;
#define A_GPU 1
#define A_GLSL 1
#include "ffx_a.h"
#define FSR_RCAS_F 1
AF4 FsrRcasLoadF(ASU2 q) {
  return texelFetch(uBig, clamp(q, ivec2(0), textureSize(uBig, 0) - 1), 0);
}
void FsrRcasInputF(inout AF1 r, inout AF1 g, inout AF1 b) {}
#include "ffx_fsr1.h"
void main() {
  AU4 c;
  FsrRcasCon(c, p.how);
  AF3 o;
  FsrRcasF(o.r, o.g, o.b, AU2(gl_FragCoord.xy), c);
  outColor = vec4(o, 1.0);
}
