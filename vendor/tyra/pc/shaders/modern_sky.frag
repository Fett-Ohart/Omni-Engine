#version 450
#extension GL_GOOGLE_include_directive : require
#include "modern_common.glsl"
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
void main() {
  celNow = s.cel.w;
  vec2 ndc = vec2(vUV.x * 2.0 - 1.0, 1.0 - vUV.y * 2.0);
  vec4 q = s.invViewProj * vec4(ndc, 0.5, 1.0);
  vec3 d = normalize(q.xyz / q.w - s.eye.xyz);
  vec3 c = sky(d);
  float disc = dot(d, s.discDir.xyz);
  if (s.world.w > 0.0 && d.y > 0.0) {  // stars, thinner near the horizon
    vec2 q = d.xz / (1.0 + d.y) * 130.0;
    vec2 cell = floor(q);
    float r = hash(cell);
    vec2 at = vec2(hash(cell + 3.1), hash(cell + 9.7)) * 0.6 + 0.2;
    float twinkle = 0.75 + 0.25 * sin(s.eye.w * (1.0 + 3.0 * r) + r * 40.0);
    c += vec3(0.85, 0.92, 1.1) * step(0.86, r) * smoothstep(0.16, 0.02, distance(fract(q), at)) *
         twinkle * (r - 0.80) * 5.0 * s.world.w * smoothstep(0.02, 0.3, d.y);
  }
  if (s.discDir.w > 0.5) {  // the moon, with a few grey seas
    float m = smoothstep(0.99925, 0.99940, disc);
    c = mix(c, vec3(1.05, 1.08, 1.12) * (0.75 + 0.5 * fbm(d.xy * 70.0)), m * (1.0 - s.sunColor.w));
    c += vec3(0.10, 0.13, 0.20) * pow(max(disc, 0.0), 300.0);
  } else {
    c += vec3(2.25, 1.75, 1.25) * smoothstep(0.99955, 0.9998, disc) * 14.0 * (1.0 - s.sunColor.w);
  }
  if (d.y > 0.01) {
    vec2 u = d.xz / (d.y + 0.12) * 1.5 + s.eye.w * vec2(0.006, 0.003);
    float a = fbm(u + 0.35 * fbm(u * 2.0));
    float b = fbm(u + s.sunDir.xz * 0.16 + 0.35 * fbm(u * 2.0));
    float cover = smoothstep(mix(0.51, 0.05, s.sunColor.w), mix(0.70, 0.40, s.sunColor.w), a) * smoothstep(0.01, 0.16, d.y);
    vec3 cloud = mix(s.cloudColor.rgb * vec3(0.53, 0.61, 0.79), s.cloudColor.rgb,
                     clamp(0.55 + (a - b) * 5.0, 0.0, 1.0));
    // Drawn clouds: an edge, one light tone and one for the shaded side.
    float k = drawn();
    cover = mix(cover, smoothstep(0.30, 0.36, cover) * (0.72 + 0.28 * smoothstep(0.62, 0.68, cover)), k);
    cloud = mix(cloud, mix(s.cloudColor.rgb * vec3(0.70, 0.78, 0.93), s.cloudColor.rgb, smoothstep(-0.012, -0.004, a - b)), k);
    c = mix(c, cloud, cover * 0.9);
  }
  // Up through the fog; the ground's own is in air().
  if (s.skyHorizon.w > 0.0) c = mix(c, fogColour(d), fog(4000.0, d.y * 4000.0));
  outColor = vec4(c, 0.0);
}
