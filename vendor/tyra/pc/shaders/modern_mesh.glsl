// What modern_mesh.frag and modern_hair.frag (with HAIR) have in common.
#include "modern_common.glsl"
#include "modern_sea.glsl"
#include "modern_fade.glsl"
layout(set = 1, binding = 0) uniform sampler2D uTex;
layout(set = 1, binding = 1) uniform sampler2D uNormal;
layout(set = 1, binding = 2) uniform sampler2D uRough;
layout(set = 1, binding = 3) uniform sampler2D uGlow;
#include "modern_leaf.glsl"
#include "modern_fur.glsl"
layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec2 vUV;
layout(location = 3) in vec4 vColor;
layout(location = 4) in vec3 vRest;
layout(location = 5) in vec3 vHair;
layout(location = 0) out vec4 outColor;
// What outColor.a is where thin hair grows: modern_tone.frag looks for it.
const float kHairy = 0.35;

// The world as a mirror or the water shows it, `shift` screens beside the spot
// being drawn. lod: how blurred.
vec3 mirrored(int which, vec2 shift, float lod) {
  vec4 size = s.mirrorSize[which];
  vec2 uv = clamp(gl_FragCoord.xy * size.xy + shift * size.zw, vec2(0.002), size.zw);
  lod = min(lod, s.mirrorMore.z);
  return which == 0 ? textureLod(uMirror0, uv, lod).rgb : which == 1 ? textureLod(uMirror1, uv, lod).rgb : textureLod(uMirror2, uv, lod).rgb;
}
// Rings on the water (pc_modern_ripples.hpp): how it slopes here, x and z.
float ringAt(ivec2 c) { return ripples.high[c.y * 256 + c.x]; }
vec2 ringSlope(ivec2 c) { return vec2(ringAt(c + ivec2(1, 0)) - ringAt(c - ivec2(1, 0)), ringAt(c + ivec2(0, 1)) - ringAt(c - ivec2(0, 1))); }
vec2 rings(vec2 xz) {
  if (ripples.at.w < 0.5) return vec2(0.0);
  vec2 q = (xz - ripples.at.xy) / ripples.at.z;
  if (min(q.x, q.y) < 2.0 || max(q.x, q.y) > 252.0) return vec2(0.0);
  ivec2 c = ivec2(floor(q));
  vec2 f = q - vec2(c);
  f = f * f * (3.0 - 2.0 * f);
  return mix(mix(ringSlope(c), ringSlope(c + ivec2(1, 0)), f.x), mix(ringSlope(c + ivec2(0, 1)), ringSlope(c + ivec2(1, 1)), f.x), f.y) / (2.0 * ripples.at.z);
}
// A repeating picture at two sizes, so that the eye finds no pattern.
vec3 paint(sampler2D from, vec2 at, float mixed) {
  vec3 a = texture(from, at).rgb, b = a;
  if (mixed > 0.0) b = texture(from, mat2(0.80, 0.60, -0.60, 0.80) * at * 0.37 + 0.31).rgb;
  // Drawn things have plain colour, with little more than a hint of the picture.
  return mix(mix(a, b, mixed) * 2.0, vec3(1.0), drawn() * 0.80);
}
// The land's paint: turf (uTex), rock (uNormal) and earth (uRough).
vec3 terrain(vec3 w, inout vec3 n, float path, float bare) {
  float big = patchy(w.xz * 0.035), away = distance(w, s.eye.xyz);
  // Only the one of the two that is wanted, unless it is half and half.
  float flat_ = drawn(), small = flat_ < 1.0 ? patchy(w.xz * 0.9) : 0.0;
  if (flat_ > 0.0) small = mix(small, 0.5 + 0.5 * (patchy(w.xz * 0.35) - 0.5), flat_);
  float blend = smoothstep(0.35, 0.65, noise(w.xz * 0.11));
  float steep = smoothstep(0.82, 0.68, n.y + (small - 0.5) * 0.14);
  steep = max(steep, smoothstep(0.35, 0.65, bare + (small - 0.5) * 0.35));
  // Every look at a picture costs, most of all at land that lies flat before
  // the eye. So each kind of ground is only made where some of it shows.
  vec3 grass = vec3(0.0), rock = vec3(0.0);
  if (steep < 1.0 || path > 0.0) {
    grass = grassTint(w.xz) * mix(paint(uTex, w.xz * 0.5, blend * 0.6), vec3(1.0), smoothstep(60.0, 260.0, away) * 0.6);
    if (away > 8.0) grass *= 1.0 + 0.16 * gust(w.xz) * smoothstep(8.0, 40.0, away);
  }
  if (steep > 0.0) {
    // What a side has less than a fiftieth of isn't missed.
    vec3 k = pow(abs(n), vec3(5.0));
    k = max(k / (k.x + k.y + k.z) - 0.02, 0.0);
    k /= k.x + k.y + k.z;
    // Bigger blocks far away, or a mountain turns to gravel.
    float size = away > 220.0 ? 0.035 : 0.16;
    float near = smoothstep(160.0, 220.0, away) * (away > 220.0 ? 0.0 : 1.0);
    vec3 p = vec3(w.x, -w.y, w.z);
    vec3 face = vec3(0.0);
    if (k.x > 0.0) face += paint(uNormal, p.zy * size, 0.25) * k.x;
    if (k.z > 0.0) face += paint(uNormal, p.xy * size, 0.25) * k.z;
    if (k.y > 0.0) face += paint(uNormal, p.xz * size, 0.25) * k.y;
    if (near > 0.0) face = mix(face, paint(uNormal, (k.x > k.z ? p.zy : p.xy) * 0.035, 0.25), near);
    vec3 layer = mix(vec3(0.44, 0.41, 0.36), vec3(0.60, 0.55, 0.46), noise(vec2(w.y * 0.30 + small * 1.4, big * 3.0)));
    rock = layer * face;
    // Moss and turf on whatever lies flat enough.
    rock = mix(rock, grassTint(w.xz) * 0.92, smoothstep(0.62, 0.80, n.y + (face.g - 1.0) * 0.18) * 0.65);
  }
  vec3 c = mix(grass, rock, steep);
  c = mix(c, vec3(0.86, 0.89, 0.93),
          smoothstep(88.0, 104.0, w.y + small * 14.0) * smoothstep(0.55, 0.75, n.y));
  float over = w.y - s.sunDir.w, out_ = seaHere() ? seaOut(w.xz) : 0.0, reach = out_ > 0.0 ? 0.9 * smoothstep(0.0, 60.0, out_) : 0.0;
  float sandy = smoothstep(0.60, 0.0, over - reach + (small - 0.5) * 0.5), soft = mix(0.15, 0.03, drawn());
  // Most land is far from both: neither a path nor a shore. The picture of
  // earth moves a path's rim by 0.12 at most.
  if (MUDDY <= 0.0 && sandy <= 0.0 && path + (small - 0.5) * 0.35 + 0.12 <= 0.5 - soft) return c;
  vec3 earth = paint(uRough, w.xz * 0.5, blend * 0.5);
  vec3 dirt = mix(vec3(0.47, 0.37, 0.24), vec3(0.60, 0.50, 0.35), small) * earth;
  vec3 sand = mix(vec3(0.64, 0.57, 0.41), vec3(0.74, 0.67, 0.50), small) * mix(earth, vec3(1.0), 0.5);
  if (s.sand.w > 0.0) sand = mix(sand, s.sand.rgb * dot(sand, vec3(0.45, 0.50, 0.33)) / 0.80 * mix(1.0, 0.90 + 0.22 * big, 0.8), s.sand.w * (out_ > 0.0 ? 1.0 : 0.25));  // the banks of rivers take little of it
  if (out_ > 0.0) {  // a beach reaches higher, and stays wet as far as the waves come
    sand *= mix(vec3(0.74, 0.72, 0.71), vec3(1.10, 1.08, 1.02), smoothstep(0.08, 0.32, over / max(s.seaMore.x, 0.5) + (small - 0.5) * 0.12));
    over -= reach;
  }
  // A river's bank is dark where the water keeps it wet, in patches, or by
  // moonlight all of it would shine like a road.
  else sand *= mix(vec3(0.58, 0.56, 0.53), vec3(1.0), smoothstep(0.05, 0.55, over + (small - 0.5) * 0.45));
  c = mix(c, sand, sandy);
  float way = smoothstep(0.5 - soft, 0.5 + soft, path + (small - 0.5) * 0.35 + (earth.g - 1.0) * 0.12);
  // Old flagstones along the busier stretches, sunk in and grown over.
  if (PARCHED > 0.0) dirt = mix(dirt, vec3(0.70, 0.61, 0.46) * (0.80 + 0.35 * small) * earth, PARCHED * 0.6);  // pale dust
  // Rain that has lain long enough: earth turns to mud, and the grass beside it gives way.
  float mud = MUDDY > 0.0 ? mired(w.xz, path) * (1.0 - steep) * smoothstep(0.1, 0.4, over) : 0.0;
  if (MUDDY > 0.0) {
    // Lumps and hollows that feet and wheels have left.
    vec2 lump = vec2(noise(w.xz * 5.3 + 1.0), noise(w.xz * 5.3 + 19.0)) - 0.5;
    float wheel = noise(w.xz * vec2(2.1, 1.9) + 3.0), deep = mix(0.70, 1.32, wheel * 0.6 + small * 0.4) * mix(earth.g, 1.0, 0.3) * (1.0 + 0.5 * (lump.x + lump.y));
    n = normalize(n + vec3(lump.x, 0.0, lump.y) * 0.42 * max(mud, way * MUDDY));
    dirt = mix(dirt, vec3(0.375, 0.285, 0.185) * deep, MUDDY * 0.85);
    if (mud > 0.0) c = mix(c, vec3(0.375, 0.290, 0.180) * deep, smoothstep(0.25, 0.80, mud + (small - 0.5) * 0.9) * 0.85);
  }
  float laid = way > 0.0 && away < 140.0 ? smoothstep(0.46, 0.56, noise(w.xz * 0.045 + 5.0)) * smoothstep(0.45, 0.8, path) : 0.0;
  if (laid > 0.0) {
    vec2 q = w.xz * vec2(1.25, 1.6) + 0.35 * vec2(noise(w.xz * 1.3), noise(w.xz * 1.3 + 9.0)), cell = floor(q);
    float one = 9.0, two = 9.0;
    vec2 mine = vec2(0.0);
    for (int j = -1; j <= 1; j++)
      for (int i = -1; i <= 1; i++) {
        vec2 k = cell + vec2(i, j), d = q - k - 0.2 - 0.6 * vec2(hash(k), hash(k + 7.7));
        float far = dot(d, d);
        if (far < one) two = one, one = far, mine = k;
        else two = min(two, far);
      }
    float gap = sqrt(two) - sqrt(one), kept = step(0.22, hash(mine + 3.3) + (laid - 1.0));
    float stone = smoothstep(0.07, 0.13, gap + (small - 0.5) * 0.05) * kept * smoothstep(140.0, 90.0, away);
    vec3 slab = mix(vec3(0.52, 0.48, 0.41), vec3(0.68, 0.62, 0.51), hash(mine)) * mix(vec3(1.0), paint(uNormal, w.xz * 0.35, 0.3), 0.55);
    // Dark along the lower edge, light on the upper: it stands up a little.
    slab *= 0.82 + 0.30 * smoothstep(0.10, 0.30, gap);
    dirt = mix(mix(dirt * 0.86, grass, laid * 0.55), slab, stone);
  }
  return mix(c, dirt, way);
}

#include "modern_photo.glsl"

// The normal picture's bumps, without tangents in the mesh: the directions the
// picture runs in are worked out from how it changes across the screen.
vec3 bumped(vec3 n, vec3 w, vec2 uv) {
  vec3 dx = dFdx(w), dy = dFdy(w);
  vec2 ux = dFdx(uv), uy = dFdy(uv);
  vec3 a = cross(dy, n), b = cross(n, dx);
  vec3 t = a * ux.x + b * uy.x, u = a * ux.y + b * uy.y;
  float big = max(dot(t, t), dot(u, u));
  if (big < 1e-20) return n;
  vec3 k = texture(uNormal, uv).xyz * 2.0 - 1.0;
  k.xy *= p.more.x;
  // glTF's green points up the picture, against the way v counts.
  return normalize(mat3(t * inversesqrt(big), -u * inversesqrt(big), n) * k);
}

// How deep a paw presses, 0..1: the ball, and four toes in front of it.
float paw(vec2 q) {
  float d = 1.0 - smoothstep(0.55, 1.0, length((q + vec2(0.0, 0.30)) / vec2(0.52, 0.46)));
  for (int k = 0; k < 4; k++) {
    float side = float(k) - 1.5;
    d = max(d, 1.0 - smoothstep(0.45, 1.0, length((q - vec2(side * 0.36, 0.52 - 0.14 * side * side)) / vec2(0.17, 0.25))));
  }
  return d;
}

// Flat things that lie or fly any way round.
vec4 flatThing(vec2 q, float opacity, int look, float seed, vec3 view) {
  // The directions the card's own two ways run in, as in bumped().
  vec3 dx = dFdx(vWorld), dy = dFdy(vWorld);
  vec2 qx = dFdx(q), qy = dFdy(q);
  float turned = qx.x * qy.y - qx.y * qy.x;
  vec3 t = (dx * qy.y - dy * qx.y) / turned, u = (dy * qx.x - dx * qy.x) / turned, n = normalize(cross(t, u));
  if (dot(n, view) < 0.0) n = -n;
  vec3 c = linear(vColor.rgb);
  float a = 0.0, r = length(q), through = 0.0;
  if (look == 5) {
    float e = 0.06, in_ = paw(q), rim = paw(q * 0.86) * (1.0 - in_);
    vec2 slope = vec2(paw(q + vec2(e, 0.0)) - paw(q - vec2(e, 0.0)), paw(q + vec2(0.0, e)) - paw(q - vec2(0.0, e)));
    n = normalize(n + (normalize(t) * slope.x + normalize(u) * slope.y) * 1.6);
    c *= 1.0 - 0.60 * in_ + 0.12 * rim;  // less of the sky gets down there
    a = max(in_, rim * 0.6);
  } else if (look == 6) {
    a = smoothstep(0.16, 0.0, abs(r - 0.84)) + 0.55 * smoothstep(0.12, 0.0, abs(r - 0.50));
  } else if (look == 7) {
    float wide = 0.46 * pow(max(1.0 - q.y * q.y, 0.0), 0.8) * (1.0 - 0.25 * q.y);
    a = step(abs(q.x), wide) + step(abs(q.x), 0.05) * step(q.y, -0.7);
    c *= 0.80 + 0.35 * smoothstep(0.03, 0.10, abs(q.x)) * (0.75 + 0.5 * fract(abs(q.x) * 3.0 - q.y * 3.0 + seed));
    through = 0.7;
  } else {
    // Two lobes from the body outwards, dark along the edge.
    float up = length((q - vec2(0.05, 0.38)) / vec2(0.92, 0.58)), down = length((q - vec2(-0.20, -0.42)) / vec2(0.70, 0.55)), w = min(up, down);
    a = step(w, 1.0);
    c *= mix(1.0, 0.12, smoothstep(0.70, 0.86, w));
    c = mix(c, vec3(0.9), 0.7 * smoothstep(0.16, 0.10, length(q - vec2(0.42, 0.52))));
    through = 0.6;
  }
  a = clamp(a, 0.0, 1.0) * opacity;
  if (a < 0.01) discard;
  c = shade(c, n, vWorld, sunlight(vWorld, n), Stuff(look == 6 ? 0.2 : 0.9, 0.0, 0.0, through));
  return vec4(air(c, vWorld) * a, a);
}

// One frame of a moving picture and the next, see Card::Sheet: `grid` and
// `frame` hold what card() put together.
vec4 sheet(vec2 q, float grid, float hides, float frame, vec3 view) {
  float whole = floor(grid), opacity = clamp((grid - whole - 0.05) / 0.9, 0.0, 1.0), at = abs(frame) - 1.0;
  vec2 many = vec2(mod(whole, 64.0), floor(whole / 64.0)), uv = vec2(q.x, -q.y) * 0.5 + 0.5;
  float first = floor(at + 0.001), next = mod(first + 1.0, many.x * many.y);
  first = mod(first, many.x * many.y);
  vec4 t = mix(texture(uTex, (vec2(mod(first, many.x), floor(first / many.x)) + uv) / many),
               texture(uTex, (vec2(mod(next, many.x), floor(next / many.x)) + uv) / many), clamp(at - floor(at + 0.001), 0.0, 1.0));
  // Below nought: a colour to use in place of the picture's, whitest where the
  // green is strongest, which is where fire is hottest.
  vec3 c = vColor.r < 0.0 ? (linear(max(-vColor.rgb - 0.01, 0.0)) * (0.35 * t.r + 0.9 * t.g) + 0.55 * pow(t.g, 5.0)) * t.r : linear(t.rgb) * linear(vColor.rgb);
  if (frame > 0.0) {
    float strong = max(t.r, max(t.g, t.b)) * t.a;
    c *= t.a;
    if (strong * opacity < 0.004) discard;
    // Not so bright that the picture's own colours burn out: by day the eye has
    // the sun to compare it with, so there it takes more.
    return vec4(c * opacity * mix(1.25, 2.3, s.world.z), clamp((hides - 0.05) / 0.9, 0.0, 1.0) * smoothstep(0.02, 0.75, strong) * opacity);
  }
  float a = t.a * opacity;
  if (a < 0.004) discard;
  vec3 n = normalize(view + vec3(0.0, 1.0, 0.0));
  c = shade(c, n, vWorld, sunlight(vWorld, n), Stuff(0.6, 0.0, 0.0, 0.45));
  return vec4(air(c, vWorld) * a, a);
}

// Colour times how much it covers, and how much it covers.
vec4 haze(vec2 q, float opacity, float which, bool shining, vec3 view) {
  float r = length(q), a = 0.0, light = 1.0, seed;
  // Between a triangle's corners a whole number may come out a hair too small.
  int look = int(which + 0.004);
  if (look == 9) return sheet(q, opacity, which - 9.0, vNormal.z, view);
  seed = max(which - float(look), 0.0) * 40.0;
  if (look == 10) {
    float off = abs(q.x), core = 1.0 - smoothstep(0.05, 0.16, off), glow = pow(max(1.0 - off, 0.0), 3.0) * 0.30;
    float end = 1.0 - smoothstep(0.90, 1.0, abs(q.y));
    vec3 c = mix(linear(vColor.rgb), vec3(1.0), core * 0.85) * (core + glow) * end * opacity;
    if (max(c.r, max(c.g, c.b)) < 0.003) discard;
    return vec4(c * mix(9.0, 6.0, s.world.z), 0.0);
  }
  if (look > 4 && look != 20) return flatThing(q, opacity, look, seed, view);
  if (look == 20) {  // a veil: threads side by side that swing together, part and cross
    float t = s.eye.w * 0.30, x = q.x * 1.5 - t;
    float y = q.y + 0.34 * sin(x * 1.7 + seed) + 0.5 * (fbm(vec2(x * 0.8, seed)) - 0.5);
    y *= mix(1.0, 1.9, smoothstep(-0.2, 0.9, q.x * sin(seed * 3.0)));  // drawn together at one end
    float wavy = y + 0.10 * sin(x * 3.1 + y * 4.0 + seed);
    float broad = noise(vec2(x * 0.7 + seed, wavy * 5.0)), fine = noise(vec2(x * 0.5 - seed, wavy * 21.0));
    float threads = 0.10 + pow(broad, 2.0) * 0.75 + pow(fine, 3.0) * (0.35 + broad) + pow(noise(vec2(x * 0.4, wavy * 47.0 + seed)), 4.0) * 0.8;
    a = threads * smoothstep(1.0, 0.35, abs(q.x)) * smoothstep(0.85, 0.05, abs(y)) * smoothstep(1.0, 0.75, abs(q.y));
  } else if (look == 0) {  // a drop: darker at the rim, so it shows in front of white too
    a = (1.0 - smoothstep(0.75, 1.0, r)) * mix(0.95, 0.6, r);
    light = mix(1.0, 0.45, smoothstep(0.3, 0.9, r));
  } else if (look == 1) {  // a puff with a ragged, slowly turning edge
    float turn = s.eye.w * 0.25 + seed;
    vec2 t = mat2(cos(turn), sin(turn), -sin(turn), cos(turn)) * q;
    float lumps = fbm(t * 1.7 + seed);
    a = smoothstep(1.0, 0.15, r + (0.5 - lumps) * 0.75) * (1.0 - smoothstep(0.8, 1.0, r));
    light = 0.82 + 0.36 * lumps;
  } else if (look == 2) {  // a flame: wide below, licking up
    vec2 t = vec2(q.x * mix(1.5, 2.6, q.y * 0.5 + 0.5) + 0.25 * sin(q.y * 4.0 + seed + s.eye.w * 7.0) * (q.y * 0.5 + 0.5), q.y * 0.95 + 0.05);
    a = 1.0 - smoothstep(0.35, 0.95, length(t));
    light = 0.7 + 0.9 * a;
  } else if (look == 3) {
    a = 0.4 * pow(max(1.0 - r, 0.0), 2.0) + 1.0 - smoothstep(0.18, 0.42, r);
  } else {  // a bubble: its skin, and a glint
    a = smoothstep(0.55, 0.9, r) * (1.0 - smoothstep(0.92, 1.0, r)) * 0.8 + 0.06 * step(r, 0.92) + 1.0 - smoothstep(0.05, 0.2, length(q - vec2(-0.35, 0.38)));
  }
  a = clamp(a, 0.0, 1.0) * opacity;
  if (a < 0.002) discard;
  vec3 c = linear(vColor.rgb) * light;
  if (shining) return vec4(c * a * mix(4.0, 2.2, s.world.z), 0.02);
  vec3 n = normalize(view + vec3(0.0, 1.0, 0.0));
  c = shade(c, n, vWorld, sunlight(vWorld, n), Stuff(1.0, 0.0, 0.0, 0.35));
  return vec4(air(c, vWorld) * a, a);
}

// Water that runs, see Material::Stream.
vec4 stream(vec3 n, vec3 view) {
  float rim = vColor.r, wild = vColor.g, depth = vColor.b * 2.0;
  // Everything on it goes with it: `q.y` stays the same for one drop of it.
  vec2 q = vec2(vUV.x, vUV.y - s.eye.w);
  float wide = fbm(vec2(q.x * 1.3 + 7.0, q.y * 1.1)), thin = fbm(vec2(q.x * mix(3.0, 5.5, wild), q.y * 2.3 + wide)), hair = noise(vec2(q.x * 17.0, q.y * 5.0));
  float strands = wide * 0.45 + thin * 0.60 + (hair - 0.5) * 0.16 * wild;
  // It comes down in bunches, not as one curtain.
  float bunch = noise(vec2(q.x * 1.9 + 3.0, q.y * 2.6)) - 0.5;
  strands = mix(strands, 0.5 + (strands - 0.5) * 1.9 + bunch * 0.42, wild);
  float e = 0.06, bx = fbm(vec2((q.x + e) * mix(3.0, 5.5, wild), q.y * 2.3 + wide)) - thin, bz = fbm(vec2(q.x * mix(3.0, 5.5, wild), (q.y + e) * 2.3 + wide)) - thin;
  vec3 across = normalize(cross(vec3(0.0, 1.0, 0.001), abs(n.y) > 0.99 ? vec3(1, 0, 0) : n)), down = cross(n, across);
  n = normalize(n - (across * bx + down * bz) * mix(1.6, 3.2, wild));
  float shadow = sunlight(vWorld, vNormal), dark = darkness(vWorld);
  float day = (mix(0.05, 0.45, s.world.z) + 0.75 * shadow * min(s.sunColor.g * 0.5, 1.0)) * mix(1.0, 0.15, dark);
  vec3 body = mix(vec3(0.22, 0.52, 0.50), vec3(0.05, 0.24, 0.29), smoothstep(0.1, 1.2, depth)) * mix(1.0, 0.62, wild) * day;
  vec3 r = reflect(-view, n);
  r.y = abs(r.y);
  float f = (0.04 + 0.96 * pow(1.0 - abs(dot(n, view)), 5.0)) * (1.0 - 0.75 * wild);
  vec3 c = mix(body, sky(r) * mix(1.0, 0.1, dark), f);
  c += s.sunColor.rgb * pow(max(dot(r, s.sunDir.xyz), 0.0), 180.0) * 1.6 * shadow * (1.0 - 0.7 * wild);
  // White where it is stirred up: a few threads on a brook, nearly all of a fall.
  float from = mix(0.74, 0.24, wild), soft = mix(0.05, 0.42, wild);
  float foam = smoothstep(from, from + soft, strands + 0.10 * rim);
  float drawnFoam = 0.45 * smoothstep(from + 0.02, from + 0.035, strands) + 0.55 * smoothstep(from + soft * 0.75, from + soft * 0.75 + 0.02, strands);
  foam = mix(foam, drawnFoam, drawn() * 0.7);
  // The white is not flat: its strands stand out, and light comes through it.
  float relief = clamp(0.72 + (strands - 0.45) * 0.9 + dot(n, s.sunDir.xyz) * 0.22 * shadow, 0.45, 1.12);
  vec3 onto, back;
  lamps(n, r, vWorld, dark, onto, back);
  vec3 white = mix(vec3(0.66, 0.82, 0.88), vec3(0.95, 0.99, 1.0), smoothstep(0.55, 1.0, relief)) * relief * day * 1.08;
  c = mix(c, white, foam * 0.94) + (onto * 0.5 + back * 0.1) * mix(0.1, 0.8, foam);
  float frays = smoothstep(1.0, mix(0.86, 0.50, wild), rim + (strands - 0.5) * mix(0.2, 1.1, wild));
  float thick = clamp(mix(0.40 + depth * 0.7, 0.50, wild) + foam * 0.55, 0.0, 0.97) * frays * vColor.a;
  return vec4(air(c, vWorld) * thick, thick);
}
// Water in a tub or a pool, see Surface::basin. How high it stands at `q`, in
// metres that go with vUV; `kind` as there.
float basinHigh(vec2 q, int kind) {
  float t = s.eye.w, run = t * 0.42 * p.look.y;
  if (kind == 2) {  // what a river has, as small as a tub: it runs along v
    vec2 a = vec2(q.x, q.y - run), b = vec2(q.x, q.y - run * 1.5);
    return fbm(vec2(a.x * 5.5, a.y * 2.6) + 3.0) + 0.45 * fbm(vec2(b.x * 13.0, b.y * 6.0) + 9.0);
  }
  vec2 drift = vec2(run * 0.35, run * 0.22);
  float h = 0.34 * (fbm(q * 3.2 + drift) + 0.5 * fbm(q * 7.5 - drift * 1.4));
  if (kind == 3) h += 0.9 * fbm(q * 9.0 + vec2(0.0, run * 1.8)) + 0.4 * noise(q * 26.0 - vec2(run * 3.0, 0.0));
  return h;
}
vec4 basin(vec3 n, vec3 view) {
  int kind = int(p.look.w + 0.5);
  vec2 q = vUV;
  float waves = p.look.x, clear_ = p.look.z, t = s.eye.w, e = 0.012;
  float h = basinHigh(q, kind);
  vec2 slope = vec2(basinHigh(q + vec2(e, 0.0), kind) - h, basinHigh(q + vec2(0.0, e), kind) - h) / e;
  slope *= 0.075 * waves / (1.0 + distance(vWorld, s.eye.xyz) * 0.05);
  vec3 across = normalize(cross(vec3(0.0, 1.0, 0.001), abs(n.y) > 0.99 ? vec3(1, 0, 0) : n)), down = cross(n, across);
  vec2 ring = rings(vWorld.xz);
  n = normalize(n - across * slope.x - down * slope.y - vec3(ring.x, 0.0, ring.y));
  vec3 own = p.tint.rgb;
  // Deeper in the troughs, and light comes through the crests.
  float lift = clamp((h - (kind == 2 ? 0.72 : kind == 3 ? 0.95 : 0.25)) * (kind == 2 ? 1.5 : 1.1) * min(waves, 1.5), -0.5, 0.7);
  vec3 body = own * (1.0 + 0.75 * lift) + vec3(0.02) * max(lift, 0.0);
  float foam = 0.0;
  if (kind == 2) {  // threads of foam that are drawn out along it
    float run = t * 0.42 * p.look.y;
    float thread = 1.0 - abs(fbm(vec2(q.x * 7.0 + 0.8 * h, (q.y - run) * 2.2)) * 2.0 - 0.95);
    foam = smoothstep(0.90, 0.99, thread) * smoothstep(0.55, 0.95, h) * 0.55 * min(waves, 1.6);
  } else if (kind == 3) {  // bubbles come up, grow, and burst
    for (int k = 0; k < 2; k++) {
      vec2 g = q * (k == 0 ? 9.0 : 17.0) + float(k) * 5.3, cell = floor(g);
      float dice = hash(cell + 11.0), life = fract(t * (0.5 + 0.7 * dice) * max(p.look.y, 0.05) + dice * 7.0);
      vec2 mid = vec2(0.3) + 0.4 * vec2(hash(cell + 3.7), hash(cell + 27.1));
      float r = length(g - cell - mid), size = 0.27 * sqrt(life);
      float there = step(0.35, hash(cell + 51.0)) * smoothstep(1.0, 0.93, life);
      foam = max(foam, there * (0.80 * smoothstep(0.05, 0.0, abs(r - size)) + 0.22 * step(r, size)));
    }
  }
  float dark = darkness(vWorld);
  vec3 c = shade(mix(body, vec3(0.86, 0.92, 0.93), foam), n, vWorld, sunlight(vWorld, vNormal), Stuff(mix(0.10, 0.7, foam), 0.0, 0.0, 0.0));
  vec3 r = reflect(-view, n);
  r.y = abs(r.y);
  float f = 0.03 + 0.97 * pow(1.0 - clamp(dot(n, view), 0.0, 1.0), 5.0);
  c = mix(c, sky(r) * mix(1.0, 0.12, dark), f * 0.6 * (1.0 - foam));
  if (kind == 4) {  // shines from below, in clouds and threads that drift
    vec2 under = q * 3.0 + n.xz * 0.8, drift = vec2(t * 0.10, t * 0.16) * p.look.y;
    float wide = fbm(under * 0.9 + drift), threads = 1.0 - abs(fbm(under * 2.1 - drift + wide * 2.0) * 2.0 - 0.95);
    c += own * (0.35 + 1.5 * smoothstep(0.35, 0.75, wide) + 1.9 * smoothstep(0.80, 0.98, threads)) * mix(1.5, 1.0, s.world.z);
  }
  float thick = clamp(mix(0.98, 0.25, clear_) + 0.5 * f + foam, 0.0, 0.98) * vColor.a;
  return vec4(air(c, vWorld) * thick, thick);
}

// Whether one looks at a spot of the water through the opening of a boat.
bool inHull(vec3 w) {
  for (int k = 0; k < int(s.hulls.x) * 8; k += 8) {
    vec4 at = vec4(w, 1.0), size = s.hull[k + 3];
    vec3 to = vec3(dot(s.hull[k], at), dot(s.hull[k + 1], at), dot(s.hull[k + 2], at));
    // Nothing but water within the hull can be seen that way: the rest is behind its planks.
    if (abs(to.x) > size.z || to.z < size.x || to.z > size.y) continue;
    at.xyz = s.eye.xyz;
    vec3 from = vec3(dot(s.hull[k], at), dot(s.hull[k + 1], at), dot(s.hull[k + 2], at));
    vec3 on = to;
    float wide = 0.0, part = 0.0;
    for (int i = 0; i < 4; i++) {  // where the look crosses the rim, which rises towards the ends
      float z = clamp((on.z - size.x) * size.w, 0.0, 6.999);
      int a = int(z), b = a + 1;
      float high = mix(s.hull[k + 6 + (a >> 2)][a & 3], s.hull[k + 6 + (b >> 2)][b & 3], fract(z));
      wide = mix(s.hull[k + 4 + (a >> 2)][a & 3], s.hull[k + 4 + (b >> 2)][b & 3], fract(z));
      part = (high - to.y) / max(from.y - to.y, 0.001);
      on = mix(to, from, clamp(part, 0.0, 1.0));
    }
    if (part <= 1.0 && abs(on.x) < wide && on.z > size.x && on.z < size.y) return true;
  }
  return false;
}
#include "modern_window.glsl"
// One layer of hair: which lock this dot is of, and where between its root (0)
// and its tip (1). Dots with none are left out.
vec3 lock(out vec2 at) {
  vec2 q = vUV * vHair.y, cell = floor(q), best = cell;
  float near = 9.0, tall = 1.0;
  for (int j = -1; j <= 1; j++)
    for (int i = -1; i <= 1; i++) {
      vec2 k = cell + vec2(i, j), d = q - k - 0.2 - 0.6 * vec2(hash(k), hash(k + 7.7));
      float high = 0.4 + 0.6 * hash(k + 3.1), up = vHair.x / high;
      float r = up > 1.0 ? 9.0 : length(d) / mix(0.85, 0.16, up * up);  // it gets thinner upwards
      if (r < near) near = r, best = k, tall = high;
    }
  // Where a lock is thinner than a dot of the picture there is a soft edge
  // instead, with few loose dots: they would crawl.
  vec2 wide = fwidth(q);
  float soft = clamp(max(wide.x, wide.y) * 0.9, 0.0, 1.0), up = vHair.x;
  float there = mix(step(near, 1.0), 0.95 * (1.0 - up) * (1.0 - up * 0.5), smoothstep(0.45, 0.9, soft));
  if (vHair.z < 0.04 || there <= mix(0.5, grain(), 0.35)) discard;
  at = (best + 0.5) / vHair.y;
  return vec3(clamp(vHair.x / tall, 0.0, 1.0), hash(best + 1.9), hash(best + 5.3));
}
// The same for Surface::fine: many thin hairs, each ending in a point. How much
// of the dot one covers comes back in `there`; from further off they melt
// into a soft coat, since every layer covers about half of each dot then.
// They gather in tufts, long ones more than short ones: the higher up, the
// nearer to the tuft's middle, so that one looks down between them.
vec3 thinHair(out vec2 at, out float there, out float along, out float melt) {
  const float kTuft = 8.0;  // hairs across
  vec2 g = vUV * vHair.y / kTuft, own = floor(g), mid = g;
  float nearest = 9.0, tall = 1.0;
  for (int y = -1; y <= 1; y++)
    for (int x = -1; x <= 1; x++) {
      vec2 c = own + vec2(x, y);
      vec3 r = fract(c.xyx * vec3(0.1031, 0.1030, 0.0973));
      r += dot(r, r.yxz + 33.33), r = fract((r.xxy + r.yzz) * r.zyx);
      vec2 d = c + 0.5 + (r.xy - 0.5) * 0.9 - g;
      if (dot(d, d) < nearest) nearest = dot(d, d), mid = g + d, tall = r.z;
    }
  float gather = smoothstep(0.03, 0.20, vHair.z);
  vec2 out_ = (g - mid) / (1.0 - 0.62 * gather * vHair.x * sqrt(vHair.x));
  float rim = min(length(out_) * 1.35, 1.0);
  vec2 q = (mid + out_) * kTuft, cell = floor(q);
  vec3 h = fract(cell.xyx * vec3(0.1031, 0.1030, 0.0973));
  h += dot(h, h.yxz + 33.33), h = fract((h.xxy + h.yzz) * h.zyx);
  float up = vHair.x, high = (0.45 + 0.55 * h.z) * mix(1.0, (0.48 + 0.52 * tall) * (1.0 - 0.5 * rim * rim), gather), wide = fwidth(q.x) + fwidth(q.y);
  float r = up > high ? -1.0 : 0.62 * (1.0 - pow(up / high, 1.4));
  there = smoothstep(-0.35 * wide - 0.02, 0.35 * wide + 0.02, r - length(q - cell - 0.5 - (h.xy - 0.5) * 0.5));
  // Its tip lets the light by, so that a coat's outline ends in air.
  there *= 1.0 - 0.6 * smoothstep(0.55, 1.0, up / high);
  if (vHair.z < 0.008 || up > high || there < 0.06) discard;
  at = (cell + 0.5) / vHair.y, along = up / high, melt = smoothstep(0.35, 1.5, wide);
  return vec3(up * (1.0 - 0.45 * gather * rim * rim), h.x, tall);
}
#if defined(HAIR) && !defined(HAIR_SEEN)
// Covers so much of the dot: as many of its samples, and each hair others.
// With one sample for each dot (p.more.x), some dots have it and others not.
void cover(float there, float own) {
  // Every layer rolls another number, or all of them would leave out the same dots.
  float roll = fract(grain() + floor((1.0 - vHair.x) * p.more.y + 0.5) * 0.61803);
  int all_ = int(p.more.x + 0.5), some = int(there * float(all_) + mix(0.05, 0.95, roll));
  if (some <= 0) discard;
  int bits = (1 << min(some, all_)) - 1, turn = int(own * float(all_)) % all_;
  gl_SampleMask[0] = bits << turn | bits >> (all_ - turn);
}
#endif
void main() {
  if (kMirrored && dot(s.clip, vec4(vWorld, 1.0)) < 0.0) discard;
  // Trees sway in the wind, so their trunks count as plants.
  if (p.skin >= 0) celNow = s.cel.y;
  else if ((MATERIAL == 0 && p.wind == 0.0) || MATERIAL == 4 || MATERIAL == 7) celNow = s.cel.x;
  fade(vColor.a);
  if (MATERIAL == 2 || (MATERIAL == 0 && mod(p.tint.w, 4.0) > 1.5)) clearView(vWorld);
  vec3 view = normalize(s.eye.xyz - vWorld);
  if (MATERIAL == 6) {  // one particle, see Card in pc_modern.hpp
    outColor = haze(vUV * 2.0 - 1.0, vNormal.x, vNormal.y, vNormal.z > 0.5, view);
    return;
  }
  vec3 n = normalize(vNormal);
  if (MATERIAL == 9) {
    outColor = stream(gl_FrontFacing ? n : -n, view);
    return;
  }
  if (MATERIAL == 3 && p.look.w > 0.5) {
    outColor = basin(gl_FrontFacing ? n : -n, view);
    return;
  }
  if (MATERIAL == 3) {  // water
    if (inHull(vWorld)) discard;
    if (vColor.g > 0.5 && vColor.r < 0.5) {  // something dark just under the surface, soft towards its rim
      float deep = 0.62 * smoothstep(0.0, 0.8, vColor.b);
      outColor = vec4(air(vec3(0.004, 0.030, 0.045), vWorld) * deep, deep);
      return;
    }
    float t = s.eye.w;
    vec2 q = vWorld.xz;
    float e = 0.08;
    vec2 flow = vec2(t * 0.15, t * 0.7);
    float h0 = fbm(q * 0.55 + flow) + 0.5 * fbm(q * 1.7 - flow * 0.8);
    float hx = fbm((q + vec2(e, 0)) * 0.55 + flow) + 0.5 * fbm((q + vec2(e, 0)) * 1.7 - flow * 0.8);
    float hz = fbm((q + vec2(0, e)) * 0.55 + flow) + 0.5 * fbm((q + vec2(0, e)) * 1.7 - flow * 0.8);
    float fade = 1.0 / (1.0 + distance(vWorld, s.eye.xyz) * 0.02);
    // Gusts run over it in patches: rough where one is, smoother beside it.
    float rough = s.mirrorMore.y * mix(1.0, 0.45 + 1.7 * gust(q), s.mirrorMore.w);
    fade *= 0.16 * rough * mix(1.0, 0.42, NATURAL.x);
    vec2 ring = rings(q);
    float away = distance(q, s.eye.xz), open = 0.0;
    if (STORM.y > 0.0) ring += rainRings(q, away);
    vec2 high = vec2(0.0);
    if (seaHere()) {
      open = smoothstep(0.0, 60.0, seaOut(q));
      if (vColor.b > 0.5 && seaOut(q) < 0.0) discard;  // the sea's own sheet ends where the river begins
      if (open > 0.0) {
        float d = seaDeep(q), x = seaDeep(q + vec2(0.3, 0)), z = seaDeep(q + vec2(0, 0.3));
        float steep = seaSteep(q, d);
        high = seaHigh(q, d, steep, away, 3.0);
        ring += vec2(seaHigh(q + vec2(0.3, 0), x, steep, away, 3.0).x - high.x, seaHigh(q + vec2(0, 0.3), z, steep, away, 3.0).x - high.x) / 0.3;
      }
    }
    n = normalize(vec3((h0 - hx) / e * fade - ring.x, 1.0, (h0 - hz) / e * fade - ring.y));
    if (UNDER.x > 0.0 && s.eye.y < vWorld.y) {
      // From below: straight up one looks out through it, as through a round
      // window that the waves bend; further off it is a mirror for the deep.
      vec3 up = -view, m_ = normalize(vec3(n.x * 2.2, n.y, n.z * 2.2)), out_ = refract(up, -m_, 1.33);
      float window = dot(out_, out_) > 0.0 ? smoothstep(0.0, 0.22, dot(out_, m_)) : 0.0;
      vec3 glass = sky(normalize(vec3(out_.x, max(out_.y, 0.03), out_.z) + vec3(0.0, 0.0001, 0.0))) * vec3(0.72, 0.95, 0.95);
      glass += s.sunColor.rgb * pow(max(dot(normalize(out_ + vec3(0.0, 0.0001, 0.0)), s.sunDir.xyz), 0.0), 90.0) * 2.2 * (1.0 - s.sunColor.w);
      vec3 mirror = vec3(0.035, 0.26, 0.28) * mix(0.12, 0.75, s.world.z) * (0.75 + 0.9 * clamp(length(n.xz) * 3.0, 0.0, 1.0));
      if (s.deep.w > 0.0) mirror = mix(mirror, s.deep.rgb * mix(0.10, 1.2, s.world.z), 0.6 * s.deep.w);
      float solid = mix(1.0, 0.42, window) * UNDER.x;
      outColor = vec4(air(mix(mirror, glass, window), vWorld) * solid, solid);
      return;
    }
    float depth = open > 0.0 ? max(seaDeep(q) + vWorld.y - s.sunDir.w, 0.0) : max(vWorld.y - ground(vWorld.xz).x, 0.0);
    // Past the ground picture the mesh says how deep it is. A rolling one follows in steps, so its rim is not to be trusted.
    vec2 off = abs(vWorld.xz - s.player.xz);
    if (open <= 0.0 && (max(off.x, off.y) > s.world.x * 0.38 || depth > 500.0)) depth = vColor.r * 8.0;
    float shadow = sunlight(vWorld, vec3(0, 1, 0));
    vec3 body = mix(vec3(0.10, 0.42, 0.40), vec3(0.02, 0.13, 0.19), smoothstep(0.2, 2.2, depth));
    if (open > 0.0) {
      body = mix(body, vec3(0.012, 0.075, 0.13), smoothstep(3.0, 13.0, depth) * open);
      // Light falls through a wave's back.
      body = mix(body, vec3(0.08, 0.44, 0.40), clamp(high.x / max(s.seaMore.x, 0.1) * 1.1, 0.0, 0.55) * open);
    }
    // Water of another world: its own blue, clearer near the shore.
    if (s.deep.w > 0.0) body = mix(body, mix(s.deep.rgb * 2.6, s.deep.rgb, smoothstep(0.2, 2.6, depth)), s.deep.w);
    // As in nature: dark and clear, with only a breath of that blue.
    if (NATURAL.x > 0.0) body = mix(body, mix(mix(vec3(0.045, 0.125, 0.115), vec3(0.008, 0.045, 0.055), smoothstep(0.2, 3.0, depth)), s.deep.rgb * mix(1.3, 0.7, smoothstep(0.3, 3.0, depth)), s.deep.w * 0.8), NATURAL.x);
    body *= mix(0.05, 0.45, s.world.z) + 0.75 * shadow * min(s.sunColor.g * 0.5, 1.0);
    vec3 r = reflect(-view, n);
    r.y = abs(r.y);
    float f = 0.03 + 0.97 * pow(1.0 - clamp(dot(n, view), 0.0, 1.0), 5.0);
    vec3 seen = sky(r);
    // Lakes stand at heights of their own, and each may have its picture.
    int which = abs(vWorld.y - s.sunDir.w) < 3.0 ? int(s.mirrorMore.x) : -1;
    for (int k = 0; k < 3; k++)
      if (open <= 0.0 && abs(vWorld.y - s.waterAt[k]) < 0.06) which = k;
    if (which >= 0) {
      // What stands over the water, broken up by the waves: they stretch it
      // towards the eye, and the higher they are the less of it is left.
      vec2 at = mirrorShift(n, vec3(0, 1, 0)) * 0.35;
      seen = vec3(0.0);
      for (int k = -2; k <= 2; k++) seen += mirrored(which, at + vec2(0.0, float(k) * 0.006 * rough), rough * 1.4) * (3.0 - abs(float(k)));
      seen /= 9.0;
      // Clearer than real water, which shows little from above.
      f = 0.06 + 0.94 * pow(1.0 - clamp(dot(n, view), 0.0, 1.0), 3.2);
    }
    f *= 1.0 - 0.55 * s.deep.w * (1.0 - NATURAL.x);  // its own colour shows, whatever stands in the sky
    f *= 1.0 - 0.42 * NATURAL.x;
    if (s.glow.w > 0.0) {
      // What shines drifts below in threads and clouds, seen shifted by the
      // waves over it, and flares where rings and swimmers stir it.
      vec2 under = q + n.xz * 2.2;
      float wide = patchy(under * 0.55 + flow * 0.15), threads = 1.0 - abs(patchy(under * 1.7 - flow * 0.2 + wide * 2.0) * 2.0 - 1.0);
      float lives = smoothstep(0.40, 0.75, wide) * 0.55 + smoothstep(0.80, 0.98, threads) * smoothstep(0.30, 0.60, wide);
      lives = mix(lives, 0.30 * smoothstep(0.22, 0.26, lives) + 0.70 * smoothstep(0.62, 0.68, lives), drawn());
      body += s.glow.rgb * s.glow.w * smoothstep(0.15, 1.6, depth) * (0.10 + lives + min(length(ring) * 2.5, 1.6) * smoothstep(24.0, 10.0, away));
    }
    vec3 c = mix(body, seen, f);
    c += s.sunColor.rgb * pow(max(dot(r, s.sunDir.xyz), 0.0), 350.0) * 3.0 * shadow;
    float foam = smoothstep(0.42, 0.05, depth + (patchy(q * 2.2 + flow) - 0.5) * 0.45);
    if (open > 0.0) {
      // White where a wave breaks, a lace of it left behind, and some on the crests far out.
      float lace = patchy(q * 1.3 + flow * 0.3) * 0.6 + patchy(q * 3.7 - flow * 0.2) * 0.4;
      foam = max(foam * mix(1.0, 0.65, open), smoothstep(0.50, 0.95, high.y + (lace - 0.5) * 1.1));
      foam = max(foam, smoothstep(1.7, 0.2, depth) * smoothstep(0.54, 0.68, lace) * 0.7);
      foam = max(foam, open * smoothstep(0.62, 0.95, high.x / max(s.seaMore.x, 0.1) + (lace - 0.5) * 0.7) * smoothstep(0.35, 0.9, s.seaMore.x) * 0.8);
      foam *= smoothstep(0.0, 0.06, depth);
      // Foam is bubbles, not paint: holes where it is thin, streaks where it is thick.
      float holes = patchy(q * 5.3 - flow * 0.6 + lace) * 0.6 + patchy(q * 11.0 + flow) * 0.4;
      foam *= mix(1.0, smoothstep(0.32, 0.66, holes + foam * 0.16), 0.85 * smoothstep(110.0, 25.0, away));
    }
    // A river's edge is a thin wash, not surf: by night it is barely seen.
    else foam *= mix(0.30, 1.0, s.world.z);
    c = mix(c, vec3(0.85, 0.92, 0.92) * (mix(0.06, 0.45, s.world.z) + 0.7 * shadow * min(s.sunColor.g * 0.5, 1.0)), foam * 0.75);
    float thick = clamp(0.35 + depth * 0.8 + foam, 0.0, 0.97);
    if (NATURAL.x > 0.0 && open <= 0.0) {
      // One sees the ground through it, the less the longer the look goes
      // through water; what the sky throws back lies over that.
      // At a dot whose middle lies on the bank already, `depth` is below 0, and the sum would run off to a blinding white.
      float hides = 1.0 - exp(-max(depth, 0.0) * 0.62 / clamp(view.y, 0.22, 1.0)), wash = smoothstep(0.10, 0.01, depth + (patchy(q * 2.6 + flow * 0.5) - 0.5) * 0.10) * 0.30;
      float all_ = 1.0 - (1.0 - hides) * (1.0 - f) * (1.0 - wash);
      vec3 lit = body * hides * (1.0 - f) + seen * f + s.sunColor.rgb * pow(max(dot(r, s.sunDir.xyz), 0.0), 350.0) * 3.0 * shadow;
      lit = mix(lit, vec3(0.85, 0.92, 0.92) * (mix(0.06, 0.45, s.world.z) + 0.7 * shadow * min(s.sunColor.g * 0.5, 1.0)), wash) / max(all_, 0.02);
      // The last hand's breadth runs out in a ragged line, not where two flat pieces of the land's mesh happen to cut the water.
      all_ *= smoothstep(0.0, 0.10, depth + (patchy(q * 3.1 + flow * 0.3) - 0.5) * 0.08);
      c = mix(c, lit, NATURAL.x), thick = mix(thick, all_, NATURAL.x);
    }
    outColor = vec4(air(c, vWorld) * thick, thick);
    return;
  }
  float flat_ = drawn();
  vec4 base;
  vec3 hair = vec3(0.0);
#ifdef HAIR
  float there = 1.0, strand = 0.0, melt = 0.0;
#ifndef HAIR_SEEN
  gl_SampleMask[0] = -1;
#endif
#endif
#ifdef HAIR
  if (FINE(p.tint)) {
    vec2 root;
    hair = thinHair(root, there, strand, melt);
#ifndef HAIR_SEEN
    cover(there, fract(hair.y * 7.0 + hair.x * 3.0));
#endif
#ifdef HAIR_FIRST
    return;
#endif
    // Hairs thinner than a dot: what sets one apart from the next would only flicker.
    hair.y = mix(hair.y, 0.5, melt * 0.85), hair.x = mix(hair.x, sqrt(hair.x), melt * 0.6);
    base = texture(uTex, vUV);
  } else
#endif
  if (MATERIAL == 10) {
    vec2 root;
    hair = lock(root);
#ifdef HAIR_FIRST
    return;
#endif
    base = mix(textureGrad(uTex, root, dFdx(vUV), dFdy(vUV)), texture(uTex, vUV), 0.35);
    // Dark down between them, light at the tips, no two quite alike.
    base.rgb *= mix(0.66, 1.08, vHair.x) * mix(0.93, 1.06, hair.y);
    n = normalize(n + (vec3(hair.y, hair.z, fract(hair.y * 7.0)) - 0.5) * 0.22);
  } else {
    base = texture(uTex, vUV);
  }
  if (flat_ > 0.0 && MATERIAL == 0) base.rgb = mix(base.rgb, texture(uTex, vUV, 3.0).rgb, p.skin < 0 ? flat_ * 0.7 : 0.0);
  bool dirty = !SPOTLESS && p.skin >= 0 && p.more.z <= -1000.0;
  vec3 albedo = linear(base.rgb * (MATERIAL == 10 && dirty ? vec3(1.0) : min(vColor.rgb, 1.0)) * p.tint.rgb);
  // Its roots are dark and its tips as painted. That is all the shade it has of
  // its own: a second one would turn a grey coat black.
  if (MATERIAL == 10 && FINE(p.tint)) albedo *= mix(0.36, 1.0, pow(hair.x, 0.8)) * (0.86 + 0.28 * hair.y) * (0.88 + 0.24 * hair.z);
#ifdef HAIR
  // Grey and brown hairs are banded: a pale ring under a dark tip. White and black ones aren't.
  if (FINE(p.tint)) {
    float light = dot(albedo, vec3(0.30, 0.59, 0.11)) / max(mix(0.36, 1.0, pow(hair.x, 0.8)), 0.1), much = smoothstep(0.012, 0.05, light) * (1.0 - smoothstep(0.30, 0.55, light)) * smoothstep(0.05, 0.16, vHair.z);
    float ring = smoothstep(0.35, 0.55, strand) * (1.0 - smoothstep(0.70, 0.84, strand)), tip = smoothstep(0.74, 0.92, strand) * mix(step(0.35, fract(hair.y * 5.0 + 0.3)), 0.65, melt);
    much *= 1.0 - 0.6 * melt;
    albedo *= mix(vec3(1.0), mix(mix(vec3(0.92), vec3(1.62, 1.50, 1.30), ring), vec3(0.38, 0.36, 0.36), tip), much);
  }
#endif
  Stuff m = Stuff(1.0, 0.0, 0.0, 0.0);
  vec3 glow = vec3(0.0);
  if (MATERIAL == 1) {
    albedo = linear(terrain(vWorld, n, ground(vWorld.xz).z, ground(vWorld.xz).w));
  } else if (MATERIAL == 5) {
    if (!SPOTLESS && p.more.w > 0.5) albedo = photoLand(vWorld, n, vColor.rgb, m);
    else albedo = linear(terrain(vWorld, n, vColor.r, vColor.g));
  } else if (MATERIAL == 2) {
    vec2 card = floor(vUV);  // each has its own shade
    float leafy = 1.0;
    if (vUV.x < 0.0) {
      Far f = farTree(vUV, vNormal);
      albedo = linear(f.color.rgb * min(vColor.rgb, 1.0));
      n = f.face, leafy = f.leaf, card = floor(vUV * 26.0);
    } else {
      if (leafHole(vUV)) discard;
      // A surface with a normal picture is the far stand-in's, not the leaves'.
      if (photographed()) albedo = linear(leafPhoto(vUV).rgb) * linear(min(vColor.rgb, 1.0));
      else if (mod(p.tint.w, 2.0) > 0.5) albedo = linear(min(vColor.rgb, 1.0));
    }
    m.through = 0.45 * leafy;
    albedo *= mix(1.0, mix(0.85 + 0.3 * hash(card), 1.0, flat_ * 0.8), leafy);
    albedo *= mix(vec3(1.0), vec3(1.02, 1.18, 0.80), SEASON.x * leafy);
    if (s.leaves[0].w > 0.0) {
      // Groves of one colour, a tree of another among them, and some stay green.
      float grove = noise(vWorld.xz * 0.021 + 5.0), tree = noise(vWorld.xz * 0.085 + 31.0), pick = grove * 1.5 + (tree - 0.5) * 0.9 - 0.25;
      vec3 leaf = mix(mix(s.leaves[0].rgb, s.leaves[1].rgb, smoothstep(0.36, 0.42, pick)), s.leaves[2].rgb, smoothstep(0.62, 0.68, pick));
      leaf *= 0.88 + 0.24 * hash(card + 2.2);
      albedo = mix(albedo, leaf * clamp(dot(albedo, vec3(0.25, 0.65, 0.10)) / 0.16, 0.55, 1.5), leafy * smoothstep(0.0, 0.04, tree - mix(0.80, 0.14, s.leaves[0].w)));
    }
    float year = max(SEASON.y, SEASON.z);
    if (year > 0.0) {
      // Trees turn one by one, and on each some leaves before the others.
      float own = noise(vWorld.xz * 0.09 + 11.0), turn = clamp(year * 1.9 - own * 0.6 - hash(card + 5.1) * 0.35, 0.0, 1.0);
      float hue = clamp(noise(vWorld.xz * 0.055) * 1.5 - 0.35 + (hash(card + 8.8) - 0.5) * 0.35, 0.0, 1.0);
      vec3 leaf = mix(mix(kLeafFirst, kLeafThen, smoothstep(0.0, 0.5, hue)), kLeafLast, smoothstep(0.5, 1.0, hue));
      albedo = mix(albedo, linear(leaf) * clamp(dot(albedo, vec3(0.25, 0.65, 0.10)) / 0.16, 0.6, 1.4), turn * leafy);
    }
  } else if (MATERIAL == 4) {
    vec3 c = albedo * mix(5.5, 3.2, s.world.z);
    float glass = p.look.w * smoothstep(0.25, 0.75, s.world.z) * step(1.0, abs(vUV.x));
    if (glass > 0.0) c = mix(c, window(albedo, gl_FrontFacing ? n : -n, view), glass);
    outColor = vec4(air(c, vWorld) + through(c, vWorld), 1.0);
    return;
  } else {
    if (base.a < (MATERIAL == 8 ? 0.004 : 0.4)) discard;
    vec3 orm = texture(uRough, vUV).rgb;
    m = Stuff(clamp(orm.g * p.look.x, 0.05, 1.0), orm.b * p.look.y, p.look.z, p.look.w);
    albedo *= mix(0.55, 1.0, orm.r);
    if (mod(p.tint.w, 2.0) > 0.5 && MATERIAL != 10) n = normalize(mix(bumped(n, vWorld, vUV), n, flat_ * 0.6));
    if (!gl_FrontFacing) n = -n;
    if (p.more.w > 0.0 && MATERIAL != 7 && MATERIAL != 10) glow = linear(texture(uGlow, vUV).rgb * p.tint.rgb) * p.more.w * mix(1.8, 1.0, s.world.z);
    vec3 a = abs(n);
    vec2 q = a.y > 0.6 ? vWorld.xz : a.x > a.z ? vWorld.zy : vWorld.xy;
    // Brush-like unevenness on plain-coloured things, so they aren't flat.
    if (p.more.y > 0.0 && MATERIAL != 10) {
      float uneven = flat_ < 1.0 ? 0.62 + 0.42 * patchy(q * 5.0) + 0.34 * patchy(q * 0.8) : 0.0;
      if (flat_ > 0.0) {  // Drawn: a few patches with an edge to them, like wear painted on.
        float worn = patchy(q * vec2(1.1, 1.9) + 3.0);
        uneven = mix(uneven, 1.03 - 0.10 * smoothstep(0.55, 0.57, worn) - 0.10 * smoothstep(0.64, 0.66, worn), flat_);
      }
      albedo *= mix(1.0, uneven, p.more.y);
    }
    // Mud and water on somebody: it stays with the fur when they move.
    if (dirty) {
      vec3 on = MATERIAL == 10 ? vColor.rgb : vHair;
      float wet = fract(-p.more.z), most = max(on.x, max(on.y, on.z));
      if (most > 0.004) {
        float spot = patchy(vUV * 34.0 + 3.0), fine = patchy(vUV * 110.0 + 9.0);
        float uneven = spot * 0.62 + fine * 0.38;  // about 0.2 to 0.8
        // Soot: a grey breath all over, black where it is thick.
        float soot = on.y * (0.35 + 0.65 * smoothstep(0.75, 0.35, uneven)) * 0.86;
        albedo = mix(albedo, vec3(0.012, 0.011, 0.010), soot);
        // Blood: drops and smears, not a coat of it.
        float drops = patchy(vUV * 62.0 + 27.0) * 0.6 + patchy(vUV * 17.0 + 13.0) * 0.4, blood = smoothstep(0.03, -0.03, drops - on.z * 0.62 - 0.10) * step(0.02, on.z) * 0.86;
        albedo = mix(albedo, mix(vec3(0.085, 0.014, 0.010), vec3(0.150, 0.010, 0.010), fine), blood);
        // Mud: thick up to a ragged line, flecks beyond it, pale once it has dried.
        float lies = max(smoothstep(-0.05, 0.05, on.x * 1.15 - uneven) * 0.92, smoothstep(0.60, 0.64, fine) * smoothstep(0.03, 0.22, on.x) * 0.8) * step(0.004, on.x);
        vec3 earth = linear(mix(vec3(0.47, 0.375, 0.26), vec3(0.34, 0.25, 0.16), smoothstep(0.0, 0.35, wet))) * (0.75 + 0.5 * fine);
        albedo = mix(albedo, earth, lies);
        m = Stuff(mix(mix(m.rough, 0.95, max(lies, soot)), 0.42, blood * (1.0 - lies)), m.metal * (1.0 - max(lies, max(soot, blood))), m.sheen * (1.0 - max(lies, max(soot, blood))), m.through);
      }
      albedo *= 1.0 - 0.48 * wet;
      m = Stuff(mix(m.rough, 0.34, wet * 0.8), m.metal, m.sheen * (1.0 - wet), m.through);
      // Snow: first a few flakes on what faces up, then a ragged cover that
      // creeps over the edges. On fur it sits on the tips.
      if (vRest.z > 0.004) {
        float up = gl_FrontFacing ? normalize(vNormal).y : -1.0;
        float clump = patchy(vUV * 26.0 + 5.0) * 0.55 + patchy(vUV * 90.0 + 1.0) * 0.45, grain = patchy(vUV * 260.0 + 7.0);  // about 0.2 to 0.8
        float lies = smoothstep(0.0, 0.30, up + (clump - 0.5) * 1.5 + (grain - 0.5) * 0.35 - mix(1.02, -0.02, vRest.z)) * smoothstep(0.0, 0.05, vRest.z);
        if (MATERIAL == 10) lies *= smoothstep(0.10, 0.55, vHair.x + 0.40 * vRest.z);
        // Heaps and hollows, or it would look like paint.
        albedo = mix(albedo, linear(kSnow * (0.72 + 0.34 * smoothstep(0.30, 0.65, clump) + 0.16 * (grain - 0.5))), lies * 0.96);
        if (MATERIAL != 10) n = normalize(n + (vec3(clump, grain, patchy(vUV * 120.0 + 31.0)) - 0.5) * 0.7 * lies);
        m = Stuff(mix(m.rough, 1.0, lies), m.metal * (1.0 - lies), m.sheen * (1.0 - lies), m.through * (1.0 - lies));
        glow *= 1.0 - lies;
      }
    } else if (!SPOTLESS && p.skin >= 0 && p.more.z < 0.0) {
      float mud = floor(-p.more.z) * 0.01, wet = fract(-p.more.z), spot = patchy(vUV * 34.0 + 3.0), fine = patchy(vUV * 110.0 + 9.0);
      float up = vRest.x + (spot - 0.5) * 0.9 + (fine - 0.5) * 0.35;
      // Thick up to a ragged line, and flecks for some way above it.
      float thick = smoothstep(mud + 0.03, mud - 0.05, up) * smoothstep(0.0, 0.12, mud);
      float flecks = smoothstep(0.60, 0.64, fine) * smoothstep(mud * 1.9 + 0.1, mud, vRest.x) * smoothstep(0.1, 0.4, mud);
      float lies = max(thick * 0.88, flecks * 0.8);
      albedo = mix(albedo, linear(vec3(0.40, 0.30, 0.19)) * (0.75 + 0.5 * fine), lies);
      albedo *= 1.0 - 0.48 * wet;
      m = Stuff(mix(mix(m.rough, 0.95, lies), 0.34, wet * 0.8), m.metal * (1.0 - lies), m.sheen * (1.0 - max(wet, lies)), m.through);
    }
    // Moss and damp creep up from the ground.
    if (p.more.z > 0.0) {
      float up = vWorld.y - ground(vWorld.xz).x;
      // patchy() stays between 0 and 1, so higher than 1.7 there is none.
      float damp = up > -0.5 && up < 1.75 ? smoothstep(0.9, 0.0, up + (patchy(q * 2.1) - 0.5) * 1.6) * (1.0 - a.y * 0.5) : 0.0;
      if (damp > 0.0) albedo = mix(albedo, vec3(0.055, 0.085, 0.022), damp * 0.7 * p.more.z);
    }
  }
  if (p.skin < 0 && SEASON.w > 0.0) {
    // By the shape of the thing more than by its grain, so that it lies whole.
    float lies = snowOn(vWorld, MATERIAL == 0 ? normalize(mix(n, normalize(vNormal), 0.75 * NATURAL.x)) : n);
    // Branches carry it in caps, with leaves looking out.
    if (MATERIAL == 2 && NATURAL.x > 0.0) lies *= mix(1.0, smoothstep(0.42, 0.62, patchy(vWorld.xz * 1.7 + vWorld.y * 0.9) * 0.7 + patchy(vWorld.xz * 6.0 + vWorld.y * 3.0) * 0.3 + 0.10 * SEASON.w), NATURAL.x);
    // Where people walk it is thin and trodden.
    if (MATERIAL == 5) lies *= 1.0 - 0.55 * smoothstep(0.35, 0.75, vColor.r);
    if (MATERIAL == 1) lies *= 1.0 - 0.55 * smoothstep(0.35, 0.75, ground(vWorld.xz).z);
    albedo = mix(albedo, linear(kSnow * (0.93 + 0.12 * noise(vWorld.xz * 0.35))), lies);
    if (NATURAL.x > 0.0 && lies > 0.0 && distance(vWorld, s.eye.xyz) < 60.0) {
      // It lies in soft heaps, with a rounded rim where it ends.
      vec2 q = vWorld.xz, e = vec2(0.07, 0.0);
      float h0 = noise(q * 1.3) + 0.35 * noise(q * 5.1);
      vec2 up = vec2(noise((q + e) * 1.3) + 0.35 * noise((q + e) * 5.1), noise((q + e.yx) * 1.3) + 0.35 * noise((q + e.yx) * 5.1)) - h0;
      n = normalize(mix(n, vec3(0.0, 1.0, 0.0), 0.35 * lies * (1.0 - lies) * 4.0) - vec3(up.x, 0.0, up.y) * 2.6 * lies * NATURAL.x);
      albedo *= 1.0 - 0.16 * lies * NATURAL.x;
    }
    m = Stuff(mix(m.rough, 1.0, lies), m.metal * (1.0 - lies), m.sheen, m.through * (1.0 - 0.7 * lies));
    glow *= 1.0 - lies;
  }
  // Rain makes everything darker and smoother, and lies in the hollows.
  // Where the earth is soaked, water stands on after it.
  float soaked = MATERIAL == 1 || MATERIAL == 5 ? max(WET, min(MUDDY * 1.6, 1.0)) : WET;
  if (soaked > 0.0 && p.skin < 0 && MATERIAL != 2 && outside(vWorld)) {
    float bare = (1.0 - darkness(vWorld)) * smoothstep(-0.3, 0.6, n.y) * (1.0 - snowOn(vWorld, n)), open = WET * bare;
    float away = distance(vWorld, s.eye.xyz);
    bool stone = NATURAL.x > 0.0 && MATERIAL != 1 && MATERIAL != 5;
    if (stone) {
      // It gets wet and dries in patches, what faces up first.
      vec2 q = abs(n.y) > 0.6 ? vWorld.xz : abs(n.x) > abs(n.z) ? vWorld.zy : vWorld.xy;
      float spot = patchy(q * 1.3 + 5.0) * 0.6 + patchy(q * 6.0) * 0.25 + 0.30 * (1.0 - n.y);
      open = (1.0 - darkness(vWorld)) * smoothstep(-0.6, 0.1, n.y) * (1.0 - snowOn(vWorld, n)) * smoothstep(-0.06, 0.10, WET * 1.35 - spot);
    }
    float soaks = MATERIAL == 1 || MATERIAL == 5 ? 0.30 : 0.45;
    if ((MATERIAL == 1 || MATERIAL == 5) && n.y > 0.97) {
      float path = MATERIAL == 5 ? vColor.r : ground(vWorld.xz).z, low = patchy(vWorld.xz * 0.45 + 17.0);
      float mire = MUDDY > 0.0 ? mired(vWorld.xz, path) : 0.0, lies = max(smoothstep(0.25, 0.7, path), smoothstep(0.45, 0.85, mire) * 0.95);
      float pool = smoothstep(0.56, 0.60, low + 0.10 * path + 0.075 * MUDDY) * lies * smoothstep(0.3, 0.9, soaked * bare) * smoothstep(0.97, 0.99, n.y);
      // Mud itself shines a little, dully.
      float film = max(smoothstep(0.3, 0.8, path), mire) * MUDDY * bare;
      m.rough = mix(m.rough, 0.46, film * 0.8);
      if (pool > 0.0 && STORM.y > 0.0) {
        vec2 ring = rainRings(vWorld.xz, away);
        n = normalize(mix(n, vec3(-ring.x, 1.0, -ring.y), pool)), albedo *= 1.0 - 0.45 * pool, m.rough = mix(m.rough, 0.06, pool);
      } else if (pool > 0.0) n = normalize(mix(n, vec3(0.0, 1.0, 0.0), pool)), albedo *= 1.0 - 0.45 * pool, m.rough = mix(m.rough, 0.06, pool);
    }
    albedo *= 1.0 - soaks * open;
    if (MATERIAL != 1 && MATERIAL != 5) m.rough = mix(m.rough, min(m.rough, stone ? 0.24 : 0.38), open);
    if (stone && STORM.y > 0.0 && open > 0.0 && n.y < 0.86 && away < 26.0) {
      // Water runs down it in threads that wander, with drops hurrying along.
      vec2 flat_dir = normalize(vNormal.xz + 1e-5);
      float side = dot(vWorld.xz, vec2(-flat_dir.y, flat_dir.x)), down = vWorld.y;
      float bend = 0.10 * noise(vec2(side * 3.0, down * 2.2)) + 0.03 * noise(vec2(side * 9.0, down * 9.0));
      float line = (side + bend) * 9.0, which = floor(line), h = hash(vec2(which, 3.0));
      float off = (fract(line) - 0.5) * 2.0, thin = 0.16 + 0.10 * noise(vec2(which, down * 5.0));
      float drop = fract(down * (0.7 + 0.5 * h) + s.eye.w * (0.55 + 0.5 * h) + h * 9.0);
      thin *= 1.0 + 0.9 * smoothstep(0.80, 0.98, drop) * smoothstep(1.0, 0.98, drop);
      float runs = step(0.45, h) * smoothstep(thin, thin * 0.35, abs(off)) * STORM.y * open * smoothstep(26.0, 9.0, away) * smoothstep(0.86, 0.70, n.y);
      n = normalize(n + vec3(-flat_dir.y, 0.0, flat_dir.x) * off / thin * 0.55 * runs);
      m.rough = mix(m.rough, 0.07, runs), albedo *= 1.0 - 0.25 * runs;
    }
    if (stone && open > 0.0 && MATERIAL == 0) {
      // The bright part of a cloudy sky glints on it, sharper where water runs.
      vec3 from = normalize(GAP.xyz + vec3(0.0, 0.55, 0.0) + (GAP.w > 0.0 ? vec3(0.0) : s.sunDir.xyz));
      float to = max(dot(reflect(-view, n), from), 0.0), edge = pow(1.0 - clamp(dot(n, view), 0.0, 1.0), 4.0);
      glow += s.cloudColor.rgb * open * (0.14 * pow(to, 10.0) + (m.rough < 0.12 ? 0.8 : 0.22) * pow(to, 60.0) + 0.08 * edge) * s.world.z;
      albedo *= 1.0 - 0.18 * open;
    }
  }
  if (MATERIAL == 7 && p.more.w < 0.0) {  // a doorway: the other place, as it is
    outColor = vec4(mirrored(int(-p.more.w) - 1, vec2(0.0), 0.0), 0.0);
    return;
  }
  // What faces away from the sun is in its own shade: no need to look it up.
  // Not what light comes through, nor glass, which may flash. And a flat
  // stand-in must not stand in its own shadow: look past it to the sun.
  float shadow = MATERIAL != 8 && m.through <= 0.0 && dot(n, s.sunDir.xyz) < -0.06
                     ? 0.0
                     : sunlight(MATERIAL == 2 && vUV.x < 0.0 ? vWorld + s.sunDir.xyz * 4.0 : vWorld, n);
  // A coat of thin hair is lit from every side, by what its hairs hand on.
  // Dark hair gets more of it: finishing the picture darkens what is dark.
  if ((MATERIAL == 0 || MATERIAL == 10) && FINE(p.tint)) {
    const vec3 kGrey = vec3(0.30, 0.59, 0.11);
    vec3 sky_ = s.skyTop.rgb * 0.62 + mix(kNightSky * s.night.y, kDaySky, s.world.z) * s.other.rgb;
    sky_ = mix(sky_, dot(sky_, kGrey) * vec3(1.06, 1.0, 0.92), 0.85 * s.world.z);  // the ground's warmth is in it too
    glow += albedo * (1.0 + 0.09 / (dot(albedo, kGrey) + 0.09)) * kCoat * sky_ * mix(1.0, 0.03, darkness(vWorld)) * (1.0 - s.darkMore.w);
  }
  // Somebody with the sun behind them: it shines red through their ears.
  if (p.skin >= 0 && vRest.y > 0.02 && MATERIAL != 10) {
    float behind = dot(-view, s.sunDir.xyz) * 0.5 + 0.5, past = max(-dot(n, s.sunDir.xyz), 0.0);
    if (past > 0.0) {
      // The ear itself is no shade to it: look from just past it.
      float sun = sunlight(vWorld + s.sunDir.xyz * 0.12, s.sunDir.xyz) * (1.0 - darkness(vWorld));
      glow += s.sunColor.rgb * mix(albedo, vec3(0.75, 0.17, 0.07), 0.55) * past * behind * behind * sun * vRest.y;
    }
  }
  if (MATERIAL == 7 && p.more.w > 0.0) {  // a mirror with a picture of its own
    vec3 even = normalize(vNormal);
    vec2 at = mirrorShift(n, gl_FrontFacing ? even : -even) * 0.5;
    vec3 seen = mirrored(int(p.more.w) - 1, at, m.rough * 5.0 - 0.25);
    vec3 f0 = mix(vec3(0.05), albedo, m.metal);
    vec3 f = f0 + (1.0 - f0) * pow(1.0 - clamp(dot(n, view), 0.0, 1.0), 5.0);
    vec3 under = m.metal < 1.0 ? air(shade(albedo, n, vWorld, shadow, Stuff(1.0, 0.0, m.sheen, 0.0)), vWorld) * (1.0 - m.metal) : vec3(0.0);
    outColor = vec4(mix(under, seen, f), 0.0);
    return;
  }
  if (MATERIAL == 8) {
    // How much of it hides what is behind; the shine lies on top of that.
    float there = base.a * (1.0 - p.look.w), clean = step(0.001, p.look.w);
    vec3 r = reflect(-view, n);
    float dark = darkness(vWorld), f = clean * (0.06 + 0.94 * pow(1.0 - abs(dot(n, view)), 5.0)) * (1.0 - m.rough);
    vec3 seen = mix(mix(kNightGround, kDayGround, s.world.z) * 1.2, sky(vec3(r.x, abs(r.y), r.z)), smoothstep(-0.05, 0.12, r.y)) * mix(1.0, 0.03, dark);
    // Clouds drift by in it.
    if (r.y > 0.02 && f > 0.0) seen *= 0.80 + 0.45 * fbm(r.xz / (r.y + 0.25) * 1.6 + s.eye.w * 0.01) * s.world.z;
    if (f > 0.0) seen = around(vWorld, r, m.rough, seen);
    // Two panes never hang quite straight: the sun flashes wide and soft.
    float flash = pow(max(dot(r, s.sunDir.xyz), 0.0), mix(900.0, 40.0, m.rough)) * mix(9.0, 0.6, m.rough) * shadow * clean;
    vec3 c = air(shade(albedo, n, vWorld, shadow, Stuff(1.0, 0.0, 0.0, 0.0)) + glow, vWorld) * there * (1.0 - f);
    vec3 onto, back;
    lamps(n, r, vWorld, dark, onto, back);
    c += seen * f + clean * (s.sunColor.rgb * flash + back * 0.12 * (1.0 - m.rough));
    outColor = vec4(c, 1.0 - (1.0 - there) * (1.0 - f));
    return;
  }
  if (m.rough < 0.85) mirrorSpread = 2.0 * max(length(dFdx(n)), length(dFdy(n)));
  // Alpha: may be given an outline (modern_tone.frag).
  outColor = vec4(air(shade(albedo, n, vWorld, shadow, m) + glow, vWorld) + through(glow, vWorld), MATERIAL == 0 && celNow > 0.6 ? 1.0 : 0.0);
  if ((MATERIAL == 0 || MATERIAL == 10) && FINE(p.tint)) outColor.a = kHairy;
  else if (UNDER.x > 0.0) outColor.a *= exp(-distance(vWorld, s.eye.xyz) * 6.0 / max(UNDER.z, 1.0) * UNDER.x);  // no outlines round what is lost in the water
  else
  if (s.skyHorizon.w > 0.0) outColor.a *= 1.0 - 0.5 * fog(distance(vWorld, s.eye.xyz), vWorld.y - s.eye.y);
}
