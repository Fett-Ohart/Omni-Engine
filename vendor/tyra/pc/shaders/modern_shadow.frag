#version 450
#extension GL_GOOGLE_include_directive : require
#include "modern_common.glsl"
layout(set = 1, binding = 0) uniform sampler2D uTex;
layout(set = 1, binding = 1) uniform sampler2D uNormal;
#include "modern_leaf.glsl"
#include "modern_fade.glsl"
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUV;
layout(location = 3) in vec4 vColor;
void main() {
  fade(vColor.a);
  if (p.material != 2) return;
  if (vUV.x < 0.0) farTree(vUV, vNormal);
  else if (leafHole(vUV)) discard;
}
