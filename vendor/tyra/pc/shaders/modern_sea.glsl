// The sea: how high its waves stand at a spot (Scene::sea). src/pc_modern_sea.hpp
// has the same sums for the processor; change both, or things won't float on
// the waves one sees.
// `deep` = metres of still water there, `steep` = how fast it gets deeper. `away` = metres from the eye: short
// waves are left out where the mesh or the picture is too coarse for them,
// `fine` times as far as the mesh can show them.
bool seaHere() { return s.seaMore.x > 0.0; }
float seaOut(vec2 xz) { return dot(xz - s.sea.xy, s.sea.zw); }  // metres past its line
float seaDeep(vec2 xz) {
  vec2 off = abs(xz - s.player.xz);
  float known = 1.0 - smoothstep(0.38, 0.45, max(off.x, off.y) / s.world.x);  // as far as the ground picture goes
  return known > 0.0 ? mix(30.0, s.sunDir.w - ground(xz).x, known) : 30.0;
}
float seaSteep(vec2 xz, float deep) { return length(vec2(seaDeep(xz + vec2(1.5, 0.0)), seaDeep(xz + vec2(0.0, 1.5))) - deep) / 1.5; }
float seaWave(vec2 xz, vec2 way, float len, float t, float shift) {
  float k = 6.2831853 / len;
  return exp(1.4 * (sin(dot(xz, way) * k - sqrt(9.81 * k) * t + shift) - 1.0)) - 0.42;
}
// x = metres over the still water, y = how near a breaking crest, 0..1
vec2 seaHigh(vec2 xz, float deep, float steep, float away, float fine) {
  float open = smoothstep(0.0, 60.0, seaOut(xz)), h = s.seaMore.x, t = s.eye.w;
  if (h * open <= 0.0) return vec2(0.0);
  vec2 a = s.seaMore.yz, side = vec2(-a.y, a.x);
  // They come in sets, and no two places have the same one.
  float sets = 0.75 + 0.25 * sin(dot(xz, side) * 0.019 + dot(xz, a) * 0.023 - t * 0.11);
  float up = 0.0;
  up += 0.62 * seaWave(xz, a, 34.0, t, 0.0) * smoothstep(1.0, 6.0, deep) * smoothstep(300.0 * fine, 170.0 * fine, away);
  up += 0.36 * seaWave(xz, normalize(a + side * 0.55), 19.0, t, 1.7) * smoothstep(0.7, 3.5, deep) * smoothstep(170.0 * fine, 90.0 * fine, away);
  up += 0.20 * seaWave(xz, normalize(a - side * 0.42), 11.3, t, 4.1) * smoothstep(0.4, 2.2, deep) * smoothstep(100.0 * fine, 55.0 * fine, away);
  up += 0.11 * seaWave(xz, normalize(a + side * 1.3), 6.7, t, 2.9) * smoothstep(0.3, 1.5, deep) * smoothstep(60.0 * fine, 32.0 * fine, away);
  up *= sets;
  // Where it gets shallow they turn to the shore, crowd together and stand up:
  // on a slope their phase goes with the root of the depth.
  float phase = 15.0 * sqrt(max(deep, 0.0) + 0.1) + 0.9 * t + 1.1 * sin(dot(xz, side) * 0.031) + 0.8 * sin(dot(xz, side) * 0.083 + 2.0);
  // Against a steep bank they only slap.
  float near = smoothstep(4.0, 1.6, deep) * smoothstep(0.22, 0.09, steep) * smoothstep(200.0 * fine, 110.0 * fine, away), tall = min(0.16 + 0.62 * max(deep, 0.0), 0.62) * near;
  float crest = pow(0.5 + 0.5 * sin(phase + 0.7 * sin(phase)), 3.0);
  up += tall * (crest - 0.3);
  return vec2(up * h * open, crest * near * smoothstep(2.0, 0.9, deep) * open);
}
