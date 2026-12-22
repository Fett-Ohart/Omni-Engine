#version 450
#extension GL_GOOGLE_include_directive : require
#define OWN_PUSH
#define SCENE_SET 1
#include "modern_common.glsl"
// At half size, from the depth: how shut in a place is (red), and how much sky
// lies between it and the sun on the picture (green). Then the light that the
// air on the way there catches, from the sun (blue) and from lamps (alpha).
// Speckled, to be smoothed by modern_soften.frag.
layout(set = 0, binding = 0) uniform sampler2D uDepth;
layout(push_constant) uniform P {
  vec4 size;  // drawn w h, image w h
  vec4 lens;  // tan of half the view, across and up; near edge; shade in corners 0..1
  vec4 sun;   // where it is on the picture, 0..1; its strength; how much air catches light
} p;
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
float depth(vec2 uv) { return textureLod(uDepth, clamp(uv, vec2(0.0), vec2(1.0)) * p.size.xy / p.size.zw, 0.0).r; }
vec3 place(vec2 uv, float d) {
  float z = p.lens.z / max(d, 1e-7);
  return vec3((uv.x * 2.0 - 1.0) * p.lens.x * z, (1.0 - uv.y * 2.0) * p.lens.y * z, -z);
}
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
  float thick = s.skyHorizon.w * s.skyHorizon.w * 0.12, haze = 0.007 * smoothstep(0.75, 0.15, s.sunDir.y);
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
  vec2 px = 1.0 / p.size.xy;
  float d = depth(vUV);
  // One of sixteen turns, the same in every 4x4 square.
  vec2 cell = mod(floor(gl_FragCoord.xy), 4.0);
  float turn = fract((cell.x * 4.0 + cell.y) * 0.4375 + cell.y * 0.1875);
  float rays = 0.0;
  vec2 air_ = caught(vUV, d, turn);
  if (p.sun.z > 0.0) {
    vec2 to = p.sun.xy - vUV;
    to *= min(1.0, 0.55 / max(length(to), 1e-4));
    float sum = 0.0;
    for (int i = 0; i < 14; i++) {
      float t = (float(i) + turn) / 14.0;
      vec2 at = vUV + to * t;
      float in_ = step(0.0, min(min(at.x, at.y), min(1.0 - at.x, 1.0 - at.y)));
      sum += step(depth(at), 1e-5) * in_ * (1.0 - t * 0.5);
    }
    float near = 1.0 - smoothstep(0.0, 0.95, distance(p.sun.xy, vUV));
    rays = sum / 10.5 * near * near * p.sun.z;
  }
  if (d < 1e-5 || p.lens.w <= 0.0) {  // sky, or nobody will show it
    outColor = vec4(1.0, rays, air_);
    return;
  }
  vec3 at = place(vUV, d);
  // The surface's way, from whichever neighbours lie on it too.
  float dl = depth(vUV - vec2(px.x, 0)), dr = depth(vUV + vec2(px.x, 0)), du = depth(vUV - vec2(0, px.y)), dd = depth(vUV + vec2(0, px.y));
  vec3 a = abs(dl - d) < abs(dr - d) ? at - place(vUV - vec2(px.x, 0), dl) : place(vUV + vec2(px.x, 0), dr) - at;
  vec3 b = abs(du - d) < abs(dd - d) ? place(vUV - vec2(0, px.y), du) - at : at - place(vUV + vec2(0, px.y), dd);
  vec3 n = normalize(cross(a, b));
  float z = -at.z, reach = clamp(0.40 + z * 0.018, 0.4, 3.5);
  float wide = min(reach / (z * p.lens.y) * 0.5, 0.16);  // in picture heights
  float shut = 0.0;
  const int kTaps = 12;
  for (int i = 0; i < kTaps; i++) {
    float r = (float(i) + 0.5) / float(kTaps), w = float(i) * 2.3999632 + turn * 6.2832;
    vec2 uv = vUV + vec2(cos(w) * p.size.y / p.size.x, sin(w)) * r * wide;
    float q = depth(uv);
    if (q < 1e-5) continue;
    vec3 v = place(uv, q) - at;
    float far = dot(v, v), up = dot(v, n);
    float in_ = max(1.0 - far / (reach * reach), 0.0);
    shut += in_ * in_ * max(up - 0.012 * z * 0.25 - 0.012, 0.0) / (sqrt(far) + 0.02);
  }
  outColor = vec4(clamp(1.0 - shut * 2.6 / float(kTaps), 0.0, 1.0), rays, air_);
}
