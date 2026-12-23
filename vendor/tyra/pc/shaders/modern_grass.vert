#version 450
#extension GL_GOOGLE_include_directive : require
#include "modern_common.glsl"
// Grass with no vertex data: blade gl_InstanceIndex stands in a square patch
// that follows the player, on a grid fixed to the world so nothing slides.
layout(location = 0) centroid out vec3 vWorld;
layout(location = 1) centroid out vec3 vNormal;
layout(location = 2) centroid out vec4 vColor;
void main() {
  // The ring: how far it reaches, blades a side, and where it begins.
  float radius = p.look.x, inner = p.look.z;
  int side = int(p.look.y);
  float step = 2.0 * radius / float(side);
  // Blades come in square patches, so whole patches can be left out.
  int patchSide = p.skin, across = side / patchSide;
  int which = gl_InstanceIndex / (patchSide * patchSide), in_ = gl_InstanceIndex % (patchSide * patchSide);
  vec2 cell = floor(s.player.xz / step) +
              vec2(which % across, which / across) * float(patchSide) +
              vec2(in_ % patchSide, in_ / patchSide) - float(side / 2);
  int blade = p.material == 2 ? gl_VertexIndex / 3 : 0;  // of a tuft
  float r1 = hash(cell + float(blade) * 5.7), r2 = hash(cell + 17.3 + float(blade) * 3.1), r3 = hash(cell + 41.7 + float(blade) * 9.2);
  vec2 xz = (cell + vec2(hash(cell), hash(cell + 17.3))) * step;
  vec4 g = ground(xz);
  float off_ = distance(xz, s.player.xz), away = off_ / radius;
  float patches = smoothstep(0.25, 0.6, fbm(xz * 0.11));
  // Meadow grass stands knee high here and there; the rest is short turf.
  float meadow = smoothstep(0.56, 0.70, fbm(xz * 0.075 + 19.0));
  float grow = smoothstep(1.0, 0.72, away) * (inner > 0.0 ? smoothstep(inner * 0.72, inner * 0.98, off_) : 1.0);
  // In a real meadow each blade begins somewhere else: grown all at the same
  // distance they are a wave that runs ahead of whoever walks.
  if (s.natural.x > 0.0) {
    float r4 = hash(cell + 73.1), from = inner > 0.0 ? mix(0.30, 0.98, r4) : mix(0.42, 0.98, r4);
    float own = 1.0 - smoothstep(from * 0.80, from, away);
    if (inner > 0.0) {
      float begins = inner * mix(0.40, 0.92, hash(cell + 88.3));
      own *= smoothstep(begins, begins * 1.25, off_);
    }
    grow = mix(grow, own, s.natural.x);
  }
  float size = g.y * grow;
  if (s.hulls.y > 0.0) size *= 1.0 - 0.75 * mired(xz, g.z);  // trodden into the mud
  // None right against the camera, where one blade would fill the view.
  size *= smoothstep(0.8, 2.0, distance(s.eye.xyz, vec3(xz.x, g.x + 0.2, xz.y)));
  // Blades stick out of the snow, fewer and shorter the deeper it lies.
  float under = s.season.w > 0.0 ? snowOn(vec3(xz.x, g.x + 0.02, xz.y), vec3(0.0, 1.0, 0.0)) : 0.0;
  if (size < 0.10 || hash(cell + 41.7) > g.y * 1.2 || r1 < under * mix(0.55, 0.50, s.natural.x)) {
    gl_Position = vec4(0, 0, -1, 1);
    vWorld = vNormal = vec3(0);
    vColor = vec4(0);
    return;
  }
  float tall = (0.09 + 0.12 * r3) * (0.7 + 0.6 * patches) + meadow * (0.20 + 0.32 * r3);
  tall *= size;
  tall *= mix(1.0, mix(0.55, 0.92, s.natural.x), under);
  tall *= 1.0 - 0.25 * s.season.z;
  float wide = 0.0075 + 0.005 * r1 + meadow * 0.006 + off_ * 0.0006;
  if (inner > 0.0) {
    wide = 0.035 + off_ * 0.0011;
    tall *= 1.25;
    xz += (vec2(r1, r2) - 0.5) * step * 0.9;
  }
  // Seven corners: two quads and a tip.
  int k = gl_VertexIndex;
  const int order[15] = int[15](0, 1, 2, 2, 1, 3, 2, 3, 4, 4, 3, 5, 4, 5, 6);
  // Far ones have three corners a blade: one tall triangle.
  int c = p.material >= 1 ? (k % 3 == 2 ? 6 : k % 3) : order[k];
  float up = float(c / 2) / 3.0;
  float sideways = c == 6 ? 0.0 : (c % 2 == 0 ? -1.0 : 1.0) * (1.0 - up * 0.6);
  float angle = r2 * 6.283;
  vec2 dir = vec2(cos(angle), sin(angle));
  float t = s.eye.w, wind = gust(xz);
  // In a storm nothing stands up any more, not even between two gusts.
  float storm = smoothstep(0.9, 1.8, length(s.wind.xy));
  vec2 lean = s.wind.xy * (0.12 + 0.36 * storm + 0.75 * wind + 0.10 * sin(t * 4.0 + r1 * 20.0) * wind);
  vec2 bend = dir.yx * (0.25 + 0.45 * r3) * (1.0 - 0.6 * storm) + lean;
  // Blades lean away from whoever walks through them.
  vec2 off = xz - s.player.xz;
  // In natural land only right at the feet, so that one stands in it, not on it.
  float push = smoothstep(mix(0.75, 0.42, s.natural.x), 0.1, length(off)) * mix(1.0, 0.65, s.natural.x);
  bend += normalize(off + 0.001) * push * 1.3;
  vec3 w = vec3(xz.x, g.x - 0.02, xz.y);
  // Flowers grow in company: a thin stem with a small wide head.
  float bloom = smoothstep(0.52, 0.66, noise(xz * 0.23 + 7.0)) * smoothstep(0.30, 0.55, noise(xz * 0.03 + 31.0));
  bool flower = inner <= 0.0 && r1 > 1.0 - 0.055 * bloom * (1.0 + 2.2 * s.season.x) * (1.0 - s.season.y) * (1.0 - s.season.z);
  if (flower) {
    wide = c >= 4 ? 0.022 : 0.004;
    tall = max(tall * 1.2, 0.16 + 0.10 * r3);
    if (c == 2 || c == 3) up = 0.80;
    if (c == 4 || c == 5) up = 0.92;
  }
  // By and by a straight blade with three corners, each at its own distance,
  // before the whole patch has only those.
  float plain = s.natural.x > 0.0 && inner <= 0.0 && !flower ? s.natural.x * smoothstep(0.8, 1.0, away / mix(0.24, 0.46, hash(cell + 61.9))) : 0.0;
  if (c != 6) sideways *= mix(1.0, (1.0 - up) / (1.0 - up * 0.6), plain);
  w.xz += dir * sideways * wide * (p.material >= 1 && inner <= 0.0 ? mix(1.0, 1.2, s.natural.x) : mix(1.0, 1.2, plain)) + bend * mix(up * up, up, plain) * tall;
  w.y += up * tall * (1.0 - 0.45 * push) * (1.0 - 0.22 * wind) / sqrt(1.0 + 0.9 * dot(lean, lean) * up);  // bent over, not drawn out
  float e = 0.8;
  vec3 gn = normalize(vec3(g.x - ground(xz + vec2(e, 0)).x, e,
                           g.x - ground(xz + vec2(0, e)).x));
  vWorld = w;
  // Lit as the ground is, or a field turns to noise.
  vNormal = normalize(gn + 0.12 * (1.0 - drawn()) * vec3(dir.y, 0, -dir.x) * sideways);
  // The ground's own colour at the root, lighter to the tip.
  float flat_ = drawn();
  vec3 tint = grassTint(xz) * mix(0.90 + 0.22 * r3, 1.0, flat_ * 0.85);
  vec3 tip = tint * mix(vec3(1.32, 1.26, 1.10), vec3(1.12, 1.08, 1.0), s.natural.x) + (vec3(0.035, 0.03, 0.0) + meadow * vec3(0.05, 0.03, 0.0)) * (1.0 - s.natural.x);
  tip = mix(tip, tint * 1.10, flat_ * 0.7);
  vColor = vec4(mix(tint * mix(0.80, 0.96, flat_), tip * (1.0 + 0.14 * mix(wind, smoothstep(0.45, 0.55, wind), flat_)), up), mix(up, 0.7, flat_));
  vColor.rgb = mix(vColor.rgb, kSnow, under * mix(vec2(0.75, 0.25), vec2(0.70, 0.35), s.natural.x)[up > 0.5 ? 1 : 0]);
  // Dry stalks look out of it.
  if (s.natural.x > 0.0) vColor.rgb = mix(vColor.rgb, vec3(0.62, 0.52, 0.34) * (0.75 + 0.4 * r3), under * up * 0.45 * s.natural.x);
  if (flower && c >= 4) {
    float kind = noise(xz * 0.05 + 3.0);
    vColor.rgb = kind > 0.6 ? vec3(0.95, 0.93, 0.88) : kind > 0.4 ? vec3(0.96, 0.76, 0.22) : vec3(0.56, 0.52, 0.92);
  }
  gl_Position = s.viewProj * vec4(w, 1.0);
}
