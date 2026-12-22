#version 450
#extension GL_GOOGLE_include_directive : require
#include "modern_common.glsl"
#include "modern_leaf.glsl"
#include "modern_fade.glsl"
layout(location = 2) in vec2 vUV;
layout(location = 3) in vec4 vColor;
void main() {
  fade(vColor.a);
  if (p.material == 2 && leafHole(vUV)) discard;
}
