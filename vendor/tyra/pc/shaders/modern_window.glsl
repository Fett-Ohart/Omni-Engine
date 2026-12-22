// A window by day (Surface::room): glass, and behind it a room that is worked
// out here, not built. Every ray is followed to the wall, floor or ceiling it
// would meet, so the room shifts as one walks past.

// The room: metres, with the middle of the window at 0, z going in.
const vec3 kRoomLow = vec3(-1.7, -1.25, 0.0), kRoomHigh = vec3(1.7, 1.15, 2.7);

vec3 roomBehind(vec2 at, float id, vec3 dir) {
  vec3 pick = vec3(hash(vec2(id, 3.1)), hash(vec2(id, 7.7)), hash(vec2(id, 11.3)));
  // Curtains, drawn a little to each side, just behind the glass.
  if (pick.x < 0.7) {
    float x = at.x + dir.x / max(dir.z, 0.05) * 0.05, open = mix(0.16, 0.27, pick.y);
    open += 0.05 * smoothstep(-0.5, 0.4, at.y);
    if (abs(x) > open) {
      vec3 cloth = pick.z < 0.4 ? vec3(0.62, 0.55, 0.42) : pick.z < 0.7 ? vec3(0.45, 0.13, 0.09) : vec3(0.16, 0.27, 0.22);
      return cloth * (0.34 + 0.12 * sin(x * 75.0 + sin(at.y * 4.0)));
    }
  }
  vec3 from = vec3(at, 0.0), d = dir + vec3(1e-4) * step(abs(dir), vec3(1e-4));
  vec3 t = max((kRoomLow - from) / d, (kRoomHigh - from) / d);
  float way = min(t.x, min(t.y, t.z));
  vec3 q = from + d * way, n, c;
  if (way == t.y) {
    n = vec3(0.0, -sign(d.y), 0.0);
    c = d.y < 0.0 ? vec3(0.23, 0.13, 0.07) * (0.75 + 0.45 * hash(vec2(floor(q.x * 5.0), id)))                  // boards
                  : mix(vec3(0.40, 0.34, 0.25), vec3(0.12, 0.07, 0.04), step(0.72, fract(q.z * 1.4 + pick.y)));  // beams
  } else {
    bool back = way == t.z;
    n = back ? vec3(0.0, 0.0, -1.0) : vec3(-sign(d.x), 0.0, 0.0);
    float x = back ? q.x : q.z - 1.35;
    c = mix(vec3(0.52, 0.44, 0.32), vec3(0.20, 0.115, 0.06), step(q.y, -0.55));
    // Something along the wall: a cupboard, or a shelf with things on it.
    float mid = (pick.z - 0.5) * 1.6;
    if (back && pick.y < 0.5 && abs(x - mid) < 0.5 && q.y < 0.55) {
      c = vec3(0.17, 0.09, 0.045) * (abs(abs(x - mid) - 0.24) < 0.20 && abs(q.y - 0.0) < 0.42 ? 1.5 : 1.0);
    } else if (back && pick.y >= 0.5 && abs(x - mid) < 0.65 && abs(q.y - 0.25) < 0.17) {
      float k = floor((x - mid) * 8.0), tall = 0.06 + 0.22 * hash(vec2(k, id));
      if (q.y < 0.12) c = vec3(0.16, 0.09, 0.045);
      else if (q.y < 0.12 + tall) c = mix(vec3(0.42, 0.14, 0.08), vec3(0.12, 0.26, 0.30), hash(vec2(id, k))) * 0.9;
    }
  }
  // Day comes in at the window and is all the light there is.
  float far = length(q), into = q.z / far, onto = max(dot(n, -q) / far, 0.0);
  return c * (0.10 + 1.5 * into * onto / (0.7 + far * far));
}

vec3 window(vec3 glows, vec3 n, vec3 view) {
  float id = floor(abs(vUV.x) / 16.0 + 0.5) * sign(vUV.x);
  vec2 at = vec2(vUV.x - id * 16.0, vUV.y);
  float dark = darkness(vWorld), sun = max(dot(n, s.sunDir.xyz), 0.0);
  vec3 day = (s.skyTop.rgb * 0.62 + kDaySky * s.world.z) * 1.1;
  day = mix(day, vec3(dot(day, vec3(0.3, 0.6, 0.1))) * vec3(1.10, 1.0, 0.86), 0.7) + s.sunColor.rgb * (0.10 + 0.25 * sun);
  // Which way the window's own right and up lie, however the house is turned.
  vec3 px = dFdx(vWorld), py = dFdy(vWorld);
  vec2 ux = dFdx(vUV), uy = dFdy(vUV);
  float det = ux.x * uy.y - uy.x * ux.y;
  vec3 c;
  if (id < 0.0) {
    c = glows * 0.16 * day;
  } else {
    vec3 right = normalize((px * uy.y - py * ux.y) * sign(det) + 1e-6), up = normalize((py * ux.x - px * uy.x) * sign(det) + 1e-6);
    c = roomBehind(at, id, normalize(vec3(dot(-view, right), dot(-view, up), max(dot(view, n), 0.02)))) * day;
  }
  // Old glass: each pane hangs a little askew, and none is quite flat.
  vec3 q = vWorld * 2.3;
  vec3 bent = normalize(n + 0.030 * (vec3(hash(vec2(id, 1.0)), hash(vec2(id, 2.0)), hash(vec2(id, 5.0))) - 0.5) + 0.012 * sin(q.yzx * 3.0 + q.zxy));
  vec3 r = reflect(-view, bent);
  vec3 seen = mix(kDayGround * 1.2, sky(vec3(r.x, abs(r.y), r.z)), smoothstep(-0.05, 0.12, r.y)) * mix(1.0, 0.03, dark);
  if (r.y > 0.02) seen *= 0.80 + 0.45 * fbm(r.xz / (r.y + 0.25) * 1.6 + s.eye.w * 0.01);
  seen = around(vWorld, r, 0.05, seen, 25.0, 60.0);
  float f = 0.13 + 0.87 * pow(1.0 - clamp(dot(bent, view), 0.0, 1.0), 5.0), flash = pow(max(dot(r, s.sunDir.xyz), 0.0), 500.0) * 7.0;
  if (flash > 0.01) flash *= sunlight(vWorld, n);
  return c * (1.0 - f) + seen * f + s.sunColor.rgb * flash;
}
