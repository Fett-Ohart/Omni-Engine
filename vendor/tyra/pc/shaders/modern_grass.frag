#version 450
#extension GL_GOOGLE_include_directive : require
#include "modern_common.glsl"
layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec4 vColor;
layout(location = 0) out vec4 outColor;
void main() {
  if (kMirrored && dot(s.clip, vec4(vWorld, 1.0)) < 0.0) discard;
  vec3 n = normalize(vNormal);
  float shadow = sunlight(vWorld, n);
  vec3 c = shade(linear(vColor.rgb), n, vWorld, shadow, 0.3);
  outColor = vec4(air(c * (0.84 + 0.22 * vColor.a), vWorld), 0.0);  // alpha 0: no outlines here
}
