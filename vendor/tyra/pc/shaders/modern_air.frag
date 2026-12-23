#version 450
#extension GL_GOOGLE_include_directive : require
#define OWN_PUSH
#define SCENE_SET 1
#include "modern_common.glsl"
// At a quarter of the size, as it changes slowly over the picture: the light
// that the air on the way to a spot catches, from the sun (red) and from lamps
// (green), and how near the spot is (blue) for modern_soften.frag, which
// smooths the speckles.
layout(set = 0, binding = 0) uniform sampler2D uDepth;
layout(push_constant) uniform P {
  vec4 size;  // drawn w h, image w h
  vec4 lens;  // tan of half the view, across and up; near edge; shade in corners 0..1
  vec4 sun;   // where it is on the picture, 0..1; its strength; how much air catches light
} p;
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
// Light caught on the way from the eye to a spot, as square roots of a quarter:
// eyes see small steps in the dark best, and the picture has only 256.
vec2 caught(vec2 uv, float d, float turn) {
  if (p.sun.w <= 0.0) return vec2(0.0);
  vec4 q = s.invViewProj * vec4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, max(d, p.lens.z / 110.0), 1.0);
  vec3 way = q.xyz / q.w - s.eye.xyz;
  float far = length(way);
  way /= far, far = min(far, 80.0);
  // Drops of mist throw light on, more than back or aside.
  float c = dot(way, s.sunDir.xyz), on = 0.16 / pow(1.36 - 1.2 * c, 1.5) + 0.05;
  // Even clear air holds a little mist, close to the ground and at a low sun.
  float thick = s.skyHorizon.w * s.skyHorizon.w * 0.12, haze = 0.007 * smoothstep(0.75, 0.15, s.sunDir.y) * (1.0 + 0.7 * min(s.airy.x, 2.0) + 0.2 * max(s.airy.x - 2.0, 0.0));
  if (thick + haze < 1e-6) return vec2(0.0);
  float through = 1.0, sun = 0.0, warm = 0.0, last = 0.0;
  const int kSteps = 12;
  for (int i = 0; i < kSteps; i++) {
    float t = (float(i) + turn) / float(kSteps), to = far * t * t, end = far * pow(float(i + 1) / float(kSteps), 2.0);
    vec3 w = s.eye.xyz + way * to;
    float high = max(w.y - s.sunDir.w, 0.0), some = thick * exp(-high / 36.0) + haze * exp(-high / 14.0);
    float part = some * (end - last) * through;
    through *= exp(-some * (end - last)), last = end;
    float open = 1.0 - darkness(w);
    int k = to < s.cascade.x ? 0 : to < s.cascade.y ? 1 : 2;
    if (open > 0.01 && s.world.z > 0.0) {
      vec4 at = s.shadow[k] * vec4(w, 1.0);
      sun += part * open * (to < s.cascade.z ? texture(uShadow, vec4(at.xy * 0.5 + 0.5, float(k), at.z)) : 1.0) * clouded(w);
    }
    ivec2 square = ivec2(floor((w.xz - s.lampAt.xy) / 8.0));
    if (s.cloudColor.w < 0.5 || any(lessThan(square, ivec2(0))) || any(greaterThanEqual(square, ivec2(64)))) continue;
    uint here = uint(square.y * 64 + square.x) * 2u, first = lampMap.of[here], count = min(lampMap.of[here + 1u], 12u);
    for (uint n = first; n < first + count; n++) {
      Lamp l = all.lamp[lampMap.of[n]];
      vec3 to_ = l.at.xyz - w;
      float d2 = dot(to_, to_), reach = l.at.w * mix(1.0, s.darkMore.y, open), fade = clamp(1.0 - d2 / max(reach * reach, 0.0001), 0.0, 1.0);
      warm += part * dot(l.color.rgb, vec3(0.4, 0.5, 0.1)) * fade * fade / (0.25 + d2 * 0.35);
    }
  }
  return sqrt(clamp(vec2(sun * on, warm * 0.5) * p.sun.w * 0.25, 0.0, 1.0));
}
void main() {
  float d = textureLod(uDepth, clamp(vUV * p.size.xy, vec2(0.5), p.size.xy - 0.5) / p.size.zw, 0.0).r;
  // One of sixteen turns, the same in every 4x4 square.
  vec2 cell = mod(floor(gl_FragCoord.xy), 4.0);
  float turn = fract((cell.x * 4.0 + cell.y) * 0.4375 + cell.y * 0.1875);
  // Beyond 80 m nothing more is added, so all of that is one distance.
  outColor = vec4(caught(vUV, d, turn), max(d, p.lens.z / 80.0), 1.0);
}
