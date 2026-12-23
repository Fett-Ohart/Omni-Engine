#version 450
#extension GL_GOOGLE_include_directive : require
#include "modern_common.glsl"
// centroid: at the rim of a blade thinner than a pixel, colours would run far
// past those of its corners, and one such pixel lights up half the picture.
layout(location = 0) centroid in vec3 vWorld;
layout(location = 1) centroid in vec3 vNormal;
layout(location = 2) centroid in vec4 vColor;
layout(location = 0) out vec4 outColor;
void main() {
  if (kMirrored && dot(s.clip, vec4(vWorld, 1.0)) < 0.0) discard;
  vec3 n = normalize(vNormal);
  float shadow = sunlight(vWorld, n);
  vec3 c = shade(linear(vColor.rgb) * underfoot(vWorld), n, vWorld, shadow, 0.3);
  if (s.darkMore.z > 0.0 && s.natural.x > 0.0) {  // rained on: darker, with a glint at the tips
    float wet = s.darkMore.z * s.natural.x * (1.0 - s.season.w);
    c = c * (1.0 - 0.28 * wet) + s.skyHorizon.rgb * 0.16 * wet * vColor.a * vColor.a * vColor.a;
  }
  outColor = vec4(air(c * (0.84 + 0.22 * vColor.a), vWorld), 0.0);  // alpha 0: no outlines here
}
