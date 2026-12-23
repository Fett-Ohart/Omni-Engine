#version 450
// The depth alone, of things with holes in them (Scene::depthFirst). It leaves
// out exactly the dots modern_mesh.frag leaves out.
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
  if (kMirrored && dot(s.clip, vec4(vWorld, 1.0)) < 0.0) discard;
  fade(vColor.a);
  if (p.material == 2) {
    if (vUV.x < 0.0) farTree(vUV, vNormal);
    else if (leafHole(vUV)) discard;
    clearView(vWorld);
  } else if (p.material == 0) {
    if (mod(p.tint.w, 4.0) > 1.5) clearView(vWorld);
    if (texture(uTex, vUV).a < 0.4) discard;
  }
}
