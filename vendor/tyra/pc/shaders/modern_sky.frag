#version 450
#extension GL_GOOGLE_include_directive : require
#include "modern_common.glsl"
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

// 0 = all of the sky; on large pictures the slow part, what drifts, has one of
// its own, smaller: 1 = draws that, 2 = takes it from there.
layout(set = 1, binding = 0) uniform sampler2D uDrift;
const int kAll = 0, kDrift = 1, kFrom = 2;

// A painted sky (Scene::heaps and the rest).
//
// Heaps are drawn on the wall that stands round the horizon: across = the way
// round, in `kRound` steps, so that the ends meet; up = the height.
const float kRound = 48.0;
float ringHash(vec2 c, float many) { return hash(vec2(mod(c.x, many), c.y)); }
float ringNoise(vec2 v, float many) {
  vec2 i = floor(v), f = fract(v);
  f = f * f * (3.0 - 2.0 * f);
  return mix(mix(ringHash(i, many), ringHash(i + vec2(1, 0), many), f.x), mix(ringHash(i + vec2(0, 1), many), ringHash(i + vec2(1, 1), many), f.x), f.y);
}
// Round puffs, close together: 1 in the middle of one, less towards its rim.
float puffs(vec2 v, float many) {
  vec2 i = floor(v), f = fract(v);
  float near = 9.0;
  for (int y = -1; y <= 1; y++)
    for (int x = -1; x <= 1; x++) {
      vec2 o = vec2(x, y), c = i + o;
      vec2 at = o + 0.15 + 0.7 * vec2(ringHash(c, many), ringHash(c + vec2(0, 57), many)) - f;
      near = min(near, dot(at, at));
    }
  return 1.0 - sqrt(near);
}
// How far inside a heap that spot is: 0 = at its edge.
float heap(vec2 v, float k) {
  float big = ringNoise(vec2(v.x * 0.25, 3.5), kRound * 0.25), mid = ringNoise(vec2(v.x, 8.5), kRound);
  float top = mix(-0.45, 1.75, smoothstep(0.66 - 0.45 * k, 1.02 - 0.25 * k, big)) * (0.70 + 0.6 * mid);
  float round_ = 0.62 * puffs(v, kRound) + 0.26 * puffs(v * 2.0 + vec2(0, 9), kRound * 2.0) + 0.11 * puffs(v * 5.0 + vec2(0, 31), kRound * 5.0);
  return top - v.y * 0.42 + (round_ - 0.45) * 1.05;
}
vec4 heaps(vec3 d, float warm) {
  float k = s.paint.x;
  vec2 v = vec2((atan(d.x, d.z) / 6.2831853 + 0.5) * kRound + s.eye.w * 0.004, d.y * 11.0);
  float in_ = heap(v, k);
  if (in_ < -0.06) return vec4(0.0);
  // Towards the sun, on the wall: what is lower there lets the light through.
  vec2 to = vec2(sign(s.sunDir.x * d.z - s.sunDir.z * d.x) * length(cross(vec3(d.x, 0.0, d.z), vec3(s.sunDir.x, 0.0, s.sunDir.z))), 0.35 + s.sunDir.y);
  float lit = in_ - heap(v + normalize(to) * 0.24, k);
  float tone = clamp(0.33 + lit * 3.6 + 0.10 * v.y, 0.0, 1.0);
  tone = mix(tone, 0.30 * smoothstep(0.30, 0.34, tone) + 0.42 * smoothstep(0.56, 0.60, tone) + 0.28 * smoothstep(0.80, 0.83, tone), drawn() * 0.8);
  vec3 shade = mix(s.skyHorizon.rgb * 0.80, s.cloudColor.rgb * vec3(0.46, 0.55, 0.78), 0.62), light = s.cloudColor.rgb * (0.94 + vec3(0.42, 0.18, -0.08) * warm);
  vec3 c = mix(shade, light, tone);
  // The rim against the light glows, and the feet stand in the haze.
  c += s.sunColor.rgb * 0.22 * smoothstep(0.16, 0.0, in_) * warm;
  c = mix(c, s.skyHorizon.rgb, 0.80 * exp(-max(d.y, 0.0) * 18.0));
  return vec4(c, smoothstep(mix(-0.05, -0.012, drawn()), mix(0.10, 0.012, drawn()), in_) * smoothstep(0.0, 0.03, d.y));
}
vec4 streaks(vec3 d, float warm) {
  vec2 u = d.xz / (d.y + 0.16) * 0.8;
  vec2 way = length(s.wind.xy) > 0.01 ? normalize(s.wind.xy) : vec2(0.94, 0.34);
  vec2 v = vec2(dot(u, way), dot(u, vec2(-way.y, way.x)));
  v += 0.35 * vec2(fbm(v * 0.7 + 3.0), fbm(v * 0.9 + 11.0));  // they sweep round
  float where = smoothstep(0.62 - 0.30 * s.paint.y, 0.80 - 0.22 * s.paint.y, fbm(v * 0.55 + 31.0) * 1.12);
  float hair = fbm(vec2(v.x * 0.8 - s.eye.w * 0.003, v.y * 6.5)) * 0.65 + fbm(vec2(v.x * 2.2, v.y * 19.0) + 5.0) * 0.35;
  float a = where * smoothstep(0.36, 0.72, hair);
  a = mix(a, 0.75 * smoothstep(0.16, 0.26, a), drawn() * 0.5);
  return vec4(s.cloudColor.rgb * (1.06 + vec3(0.36, 0.06, 0.02) * warm), 0.75 * a * smoothstep(0.03, 0.22, d.y));
}
vec3 rainbow(vec3 d) {
  float off = degrees(acos(clamp(dot(d, -normalize(s.discDir.xyz)), -1.0, 1.0)));
  vec3 c = vec3(0.0);
  for (int k = 0; k < 2; k++) {  // the bow, and a faint one round it the other way about
    float t = k == 0 ? (off - 39.6) / 3.2 : (54.5 - off) / 4.6;  // 0 = violet inside, 1 = red outside
    if (t < -0.15 || t > 1.15) continue;
    vec3 hue = clamp(vec3(1.6 - abs(t - 0.98) * 3.6 + 0.35 * smoothstep(0.20, 0.0, t), 1.35 - abs(t - 0.52) * 3.4, 1.35 - abs(t - 0.16) * 3.8), 0.0, 1.0);
    c += hue * smoothstep(-0.15, 0.10, t) * smoothstep(1.15, 0.92, t) * (k == 0 ? 1.0 : 0.28);
  }
  return (c + 0.05 * smoothstep(39.8, 36.0, off)) * s.skyHorizon.rgb * 0.55;  // lighter within
}
// Three curtains one behind the other, each hanging from a line that wanders
// along the northern sky: sharp at the foot, drawn out upwards in rays.
vec3 aurora(vec3 d) {
  float round_ = atan(d.x, -d.z), high = asin(clamp(d.y, 0.0, 1.0)), t = s.eye.w;  // round_ 0 = north
  float side = smoothstep(2.1, 0.9, abs(round_));
  if (side <= 0.0) return vec3(0.0);
  vec3 c = vec3(0.0);
  for (int k = 0; k < 3; k++) {
    float n = float(k), x = round_ + 0.34 * (noise(vec2(round_ * 3.1 + n * 9.0, t * 0.021)) - 0.5);
    float foot = 0.13 + 0.15 * n + 0.30 * (noise(vec2(x * 1.5 + n * 23.0, t * 0.013 + 3.0)) - 0.5) + 0.05 * (noise(vec2(x * 7.0 + n * 5.0, t * 0.05)) - 0.5);
    float up = high - foot, tall = 0.16 + 0.34 * noise(vec2(x * 2.6 + n * 31.0, 7.0 + t * 0.02));
    if (up < -0.03) continue;
    float rays = 0.40 + 0.60 * noise(vec2(x * 26.0 + n * 13.0, t * 0.16)) * (0.55 + 0.9 * noise(vec2(x * 71.0, n + t * 0.27)));
    float there = smoothstep(0.30, 0.62, noise(vec2(x * 1.3 + n * 41.0, 1.0 + t * 0.017)));
    float fade = up / tall, light = smoothstep(-0.022, 0.012, up) * exp(-max(fade, 0.0) * 2.1) * rays * there;
    vec3 hue = mix(vec3(0.16, 1.0, 0.50), vec3(0.10, 0.62, 0.72), smoothstep(0.1, 0.8, fade));
    hue = mix(hue, vec3(0.52, 0.22, 0.86), smoothstep(0.6, 2.0, fade));
    c += (hue + vec3(0.30, 0.25, 0.18) * smoothstep(0.03, 0.0, abs(up - 0.004))) * light * (1.0 - 0.22 * n);
  }
  return c * 0.62 * side;
}
vec4 over(vec4 c, vec3 with_, float a) { return vec4(mix(c.rgb, with_, a), c.w * (1.0 - a)); }
// Clouds and northern lights: what they add, and how much of the sky behind
// them is left (w).
vec4 drift(vec3 d) {
  vec4 c = vec4(0.0, 0.0, 0.0, 1.0);
  // Low light colours the clouds on its side of the sky.
  float warm = pow(max(dot(normalize(vec3(d.x, 0.0, d.z) + 1e-5), normalize(vec3(s.discDir.x, 0.0, s.discDir.z) + 1e-5)) * 0.5 + 0.5, 0.0), 3.0) * smoothstep(0.42, 0.06, s.discDir.y) * (1.0 - s.discDir.w) * (1.0 - 0.8 * s.sunColor.w);
  if (s.paint.w > 0.0) c.rgb += aurora(d) * s.paint.w * (1.0 - s.sunColor.w);
  if (s.paint.y > 0.0 && d.y > 0.03) {
    vec4 high = streaks(d, warm);
    c = over(c, high.rgb, high.a * (1.0 - s.sunColor.w));
  }
  if (s.paint.x > 0.0 && d.y > 0.0 && d.y < 0.42) {
    vec4 tall = heaps(d, warm);
    c = over(c, tall.rgb, tall.a);
  }
  if (d.y > 0.01) {
    vec2 u = d.xz / (d.y + 0.12) * 1.5 + s.eye.w * vec2(0.006, 0.003);
    float bent = 0.35 * fbm(u * 2.0);
    float a = fbm(u + bent), b = fbm(u + s.sunDir.xz * 0.16 + bent);
    float cover = smoothstep(mix(0.51, 0.05, s.sunColor.w), mix(0.70, 0.40, s.sunColor.w), a) * smoothstep(0.01, 0.16, d.y);
    cover *= 1.0 - s.paint.x * smoothstep(0.42, 0.12, d.y) * (1.0 - s.sunColor.w);  // room for the heaps
    vec3 cloud = mix(s.cloudColor.rgb * vec3(0.53, 0.61, 0.79), s.cloudColor.rgb,
                     clamp(0.55 + (a - b) * 5.0, 0.0, 1.0));
    // Drawn clouds: an edge, one light tone and one for the shaded side.
    float k = drawn();
    cover = mix(cover, smoothstep(0.30, 0.36, cover) * (0.72 + 0.28 * smoothstep(0.62, 0.68, cover)), k);
    cloud = mix(cloud, mix(s.cloudColor.rgb * vec3(0.70, 0.78, 0.93), s.cloudColor.rgb, smoothstep(-0.012, -0.004, a - b)), k);
    c = over(c, cloud, cover * 0.9);
  }
  return c;
}
void main() {
  celNow = s.cel.w;
  vec2 ndc = vec2(vUV.x * 2.0 - 1.0, 1.0 - vUV.y * 2.0);
  vec4 q = s.invViewProj * vec4(ndc, 0.5, 1.0);
  vec3 d = normalize(q.xyz / q.w - s.eye.xyz);
  if (MATERIAL == kDrift) {
    outColor = d.y > -0.02 ? drift(d) : vec4(0.0, 0.0, 0.0, 1.0);
    return;
  }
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
  vec4 slow = MATERIAL == kFrom ? textureLod(uDrift, min(vUV * p.look.xy, p.look.zw), 0.0) : drift(d);
  c = c * slow.w + slow.rgb;
  if (s.paint.z > 0.0 && d.y > 0.0) c += rainbow(d) * s.paint.z * smoothstep(0.0, 0.06, d.y);
  // Up through the fog; the ground's own is in air().
  if (s.skyHorizon.w > 0.0) c = mix(c, fogColour(d), fog(4000.0, d.y * 4000.0));
  outColor = vec4(c, 0.0);
}
