#version 450
#extension GL_GOOGLE_include_directive : require
#include "modern_common.glsl"
layout(set = 1, binding = 0) uniform sampler2D uTex;
layout(set = 1, binding = 1) uniform sampler2D uNormal;
layout(set = 1, binding = 3) uniform sampler2D uGlow;
#include "modern_leaf.glsl"
#include "modern_fade.glsl"
layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUV;
layout(location = 3) in vec4 vColor;
void main() {
  fade(vColor.a);
  // For a lamp: this near to it nothing is in its way.
  if (p.cascade >= 3 && distance(vWorld, all.lamp[(p.cascade - 3) / 6].at.xyz) < p.look.x) discard;
  if (p.material != 2) return;
  if (vUV.x < 0.0) farTree(vUV, vNormal);
  else if (leafHole(vUV)) discard;
}
