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
    float full = s.night.x;
    // A river of light across the sky, with dark banks in it.
    float across = dot(d, normalize(vec3(0.62, 0.28, -0.73)));
    if (full > 0.0) {
      // Along the river and across it; the seam of the angle lies underground.
      vec3 pole = normalize(vec3(0.62, 0.28, -0.73)), side = normalize(cross(pole, vec3(0.0, 1.0, 0.0)));
      vec2 at = vec2(atan(dot(d, side), dot(d, cross(side, pole))) * 3.0 + 20.0, across * 4.0);
      float milk = exp(-across * across * 16.0) * (0.35 + 0.9 * fbm(at * 2.3)) * mix(1.0, smoothstep(0.30, 0.62, fbm(at * 4.1 + 7.0)), 0.75);
      c += mix(vec3(0.10, 0.13, 0.26), vec3(0.30, 0.25, 0.30), smoothstep(0.35, 0.9, milk)) * milk * full * s.world.w * smoothstep(0.0, 0.35, d.y);
    }
    vec2 q = d.xz / (1.0 + d.y) * mix(130.0, 170.0, step(0.001, full));
    vec2 cell = floor(q);
    float r = hash(cell);
    vec2 at = vec2(hash(cell + 3.1), hash(cell + 9.7)) * 0.6 + 0.2;
    float twinkle = 0.75 + 0.25 * sin(s.eye.w * (1.0 + 3.0 * r) + r * 40.0);
    c += vec3(0.85, 0.92, 1.1) * step(0.86 - 0.34 * full * (0.5 + 0.5 * exp(-across * across * 10.0)), r) * smoothstep(0.16, 0.02, distance(fract(q), at)) *
         twinkle * (max(r - 0.80, 0.0) * 5.0 * (1.0 + 1.6 * full) + 0.28 * full) * s.world.w * smoothstep(0.02, 0.3, d.y);
  }
  if (s.discDir.w > 0.5) {  // the moons, with grey seas and their dark side
    for (int k = int(s.moonLight.w) - 1; k >= 0; k--) {
      vec3 to = s.moon[k].xyz;
      float wide = s.moon[k].w, near = dot(d, to);
      vec3 side = normalize(cross(vec3(0.0, 1.0, 0.0), to));
      vec2 p = vec2(dot(d, side), dot(d, cross(to, side))) / wide;
      float r = length(p), edge = 0.05 / max(wide / 0.0346, 0.3);
      vec3 hue = s.moonColor[k].rgb;
      float full = s.moonColor[k].w;
      c += hue * vec3(0.10, 0.13, 0.20) * full * exp(-max(r - 1.0, 0.0) * 1.6) * step(0.0, near);
      if (near > 0.0 && r < 1.0 + edge) {
        vec3 n = vec3(p, sqrt(max(1.0 - r * r, 0.0)));
        float turn = 3.14159 * (1.0 - full);
        float lit = full > 0.99 ? 1.0 : smoothstep(-0.05, 0.10, dot(n, vec3(sin(turn), 0.0, cos(turn))));
        float seas = fbm(p * 2.4 + float(k) * 13.0), marks = fbm(p * 7.0 + 5.0);
        vec3 face = hue * (0.62 + 0.42 * smoothstep(0.36, 0.60, seas) + 0.22 * (marks - 0.5)) * mix(0.80, 1.0, n.z);
        c = mix(c, mix(s.skyTop.rgb * 1.3, face, lit), smoothstep(1.0 + edge, 1.0 - edge, r) * (1.0 - s.sunColor.w));
      }
    }
  } else {
    c += vec3(2.25, 1.75, 1.25) * smoothstep(0.99955, 0.9998, disc) * 14.0 * (1.0 - s.sunColor.w) * step(0.0, s.around.w);  // the shine on things is the sun's already
  }
  if (d.y > 0.01) {
    vec2 u = d.xz / (d.y + 0.12) * 1.5 + s.eye.w * vec2(0.006, 0.003);
    float bent = 0.35 * fbm(u * 2.0);
    float a = fbm(u + bent), b = fbm(u + s.sunDir.xz * 0.16 + bent);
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
