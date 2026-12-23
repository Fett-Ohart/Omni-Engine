#include "modern_style.glsl"
#ifndef SCENE_SET
#define SCENE_SET 0
#endif
layout(set = SCENE_SET, binding = 0, std140) uniform SceneBlock {
  mat4 viewProj;
  mat4 invViewProj;
  mat4 shadow[3];
  vec4 eye;        // xyz, time
  vec4 sunDir;     // xyz towards the sun, height of the water
  vec4 sunColor;   // w: how clouded the sky is, 0..1
  vec4 skyTop;     // w: shift of the ground picture, metres
  vec4 skyHorizon; // w: how thick the fog is, 0..1
  vec4 cascade;    // far edge of each shadow map, in metres from the eye
  vec4 player;     // xyz, grass radius
  vec4 world;      // ground size in metres, blades a side, daylight 0..1, stars 0..1
  vec4 cloudColor; // lit side; w = lamps in use
  vec4 discDir;    // the sun or moon seen in the sky; w = 1 for the moon
  vec4 lampAt;     // xy: corner of the lamp map's first square
  // Where daylight doesn't come: caves, rooms. Balls, and how dark each is.
  vec4 dark[16];   // xyz, reach in metres
  vec4 darkHow[4]; // 0..1, four to a vector
  vec4 darkMore;   // x = balls in use, y = how far lamps shine outside them, 0..1,
                   // z = how wet everything is, 0..1, w = how much of the light of the shade is taken away
  // How cel shaded each kind is: built things, people, land and plants, sky.
  vec4 cel;
  vec4 season;       // spring, autumn, leaves fallen, snow lying
  vec4 roof[8];      // x, z, half width, half depth
  vec4 roofMore[8];  // cosine and sine of its turn, height, 1 = in use
  // What mirrors and water show (pc_modern_mirror.hpp).
  vec4 clip;        // in a mirror's picture: the plane it stops at
  vec4 mirrorSize[3];  // each picture: from gl_FragCoord to a place in it, and the last one used
  vec4 mirrorMore;  // x = the water's picture or -1, y = waves, z = its smallest mip,
                    // w = how gusty the wind is on the water
  vec4 moon[2];      // where in the sky, how wide in radians (half)
  vec4 moonColor[2]; // w: 0 = new .. 1 = full
  vec4 moonLight;    // of the second one: it throws no shadows; w = moons in the sky
  vec4 night;        // x = how full of stars, 0..1; y = how much brighter the shade is,
                     // z = how much the land gives back its own colour
  vec4 wind;       // which way and how hard it blows, and how far it has blown
  vec4 sea;        // modern_sea.glsl: a spot on the line where it begins, and the way out from there
  vec4 seaMore;    // x = how high its waves stand, metres; yz = which way they run,
                   // w = Scene::clearView
  vec4 around;     // where the picture of all that lies round was taken; w = how much it counts,
                   // 0..1, or -1 while drawing that picture
  vec4 paint;      // of the sky: clouds in heaps, in streaks, a rainbow, northern lights
  vec4 waterAt;    // how high the water of each of the pictures in mirrorSize stands
  vec4 hulls;      // x = boats in use; y = how muddy the ground is, z = how parched, 0..1 each
  vec4 hull[32];   // eight to a boat: three rows from the world to its own place; stern, bow,
                   // its widest, ribs a metre; how wide at eight ribs, and how high its rim is there
  // Scene::other, a sky of another world. All 0 but the first for the sky of old.
  vec4 other;      // what the light of the shade is multiplied by, w = how much of all this
  vec4 veins;      // bands of a second colour in it, w = how many
  vec4 odd;        // clouds: whirls, plates, pillars; w = the far planet
  vec4 ring;       // its colour, w = how plain
  vec4 deep;       // the water's own colour, w = how much of it
  vec4 glow;       // light that lives in it, w = how bright
  vec4 charge;     // light inside the pillars, w = how much
  vec4 leaves[3];  // colours of leaves; w of the first = how many trees have them
  vec4 mid;        // what the sky has half way up beside a plain mix; w = how wide the ring is
  vec4 sand;       // its colour, w = how far it has it
  vec4 natural;    // Scene::natural, and what grass is multiplied by
  vec4 airy;       // x = Scene::airy
  vec4 storm;      // Scene::storm, rain, banks; w = how bright the lightning is
  vec4 gap;        // where light falls through torn clouds, w = how much
  vec4 flash;      // where the lightning is
  vec4 under;      // the eye is under water: how much, 0..1, how high that water stands, how far one sees in it
} s;
// Drawing what a mirror shows, not what the eye sees.
layout(constant_id = 0) const bool kMirrored = false;
// Which material a pipeline is for (pc_modern.hpp), or -1 for any: one made for
// its own leaves out what the others need, and that is most of the shader.
layout(constant_id = 1) const int kMaterial = -1;
// What is known to be missing, so that no dot has to ask (trimmed() in
// pc_modern_vk.cpp): 1 = mud and wet, 64 = dust, 2 = seasons, 4 = Scene::natural
// and airy, 8 = dirt on this body, photographs on this thing, 16 = thin hair;
// 32 = there is thin hair, for certain; 128 = drawn() is 0 for it, 256 = it is 1.
layout(constant_id = 2) const int kLeft = 0;
#define MUDDY ((kLeft & 1) != 0 ? 0.0 : s.hulls.y)
#define PARCHED ((kLeft & 64) != 0 ? 0.0 : s.hulls.z)
#define WET ((kLeft & 1) != 0 ? 0.0 : s.darkMore.z)
#define SEASON ((kLeft & 2) != 0 ? vec4(0.0) : s.season)
#define NATURAL ((kLeft & 4) != 0 ? vec4(0.0, s.natural.yzw) : s.natural)
#define AIRY ((kLeft & 4) != 0 ? vec4(0.0) : s.airy)
#define STORM ((kLeft & 1) != 0 ? vec4(0.0) : s.storm)
#define GAP ((kLeft & 1) != 0 ? vec4(0.0) : s.gap)
#define UNDER (kMirrored || (kLeft & 1) != 0 ? vec4(0.0) : s.under)
#define SPOTLESS ((kLeft & 8) != 0)
layout(set = SCENE_SET, binding = 1) uniform sampler2DArrayShadow uShadow;
layout(set = SCENE_SET, binding = 2) uniform sampler2D uGround;
layout(set = SCENE_SET, binding = 3, std430) readonly buffer Skins { mat4 joint[]; } skins;
// Every lamp: xyz and reach in metres, then its colour. The map says which of
// them reach a square of the world: src/pc_modern_lamps.hpp.
struct Lamp { vec4 at, color; };
layout(set = SCENE_SET, binding = 4, std430) readonly buffer Lamps { Lamp lamp[]; } all;
layout(set = SCENE_SET, binding = 5, std430) readonly buffer LampMap { uint of[]; } lampMap;
layout(set = SCENE_SET, binding = 6, std430) readonly buffer Ripples { vec4 at; float high[]; } ripples;
layout(set = SCENE_SET, binding = 7) uniform sampler2D uMirror0;
layout(set = SCENE_SET, binding = 8) uniform sampler2D uMirror1;
layout(set = SCENE_SET, binding = 9) uniform sampler2D uMirror2;
// hash() of 256 x 256 whole places, repeating: noise() reads the four round a
// spot at once, for a tenth of the work of making them up.
layout(set = SCENE_SET, binding = 10) uniform sampler2D uHash;
// fbm() made up beforehand, 64 cells a side, repeating (makePatches()).
layout(set = SCENE_SET, binding = 11) uniform sampler2D uPatches;
// The shadows of the lamps that matter most, six sides each.
layout(set = SCENE_SET, binding = 12) uniform sampler2DArrayShadow uLampShade;
// What lies round the player, for curved shiny things (Scene::around).
layout(set = SCENE_SET, binding = 13) uniform samplerCube uAround;
const float kLampNear = 0.08, kLampEdge = 1.03;  // src/pc_modern_lamp_shade.hpp
#ifndef OWN_PUSH
layout(push_constant) uniform P {
  int skin;      // first joint, or -1
  int cascade;   // shadow map being drawn, or -1
  int material;
  float wind;
  vec4 look;  // roughness, metal, sheen, light through
  vec4 more;  // bumps, brush, moss, glowing
  vec4 tint;  // w: 1 = has a normal picture, + 2 = makes way for the player (Draw::aside)
  vec4 air;   // Material::Fur: Draw::air, w = how far through its waves
} p;
#define MATERIAL (kMaterial >= 0 ? kMaterial : p.material)
#endif

float hash(vec2 v) {
  vec3 q = fract(vec3(v.xyx) * 0.1031);
  q += dot(q, q.yzx + 33.33);
  return fract((q.x + q.y) * q.z);
}
float noise(vec2 v) {
  vec2 i = floor(v), f = fract(v);
  f = f * f * (3.0 - 2.0 * f);
  vec4 q = textureGather(uHash, (i + 1.0) / 256.0);  // below left and right, above right and left
  return mix(mix(q.w, q.z, f.x), mix(q.x, q.y, f.x), f.y);
}
float fbm(vec2 v) {
  float a = 0.5, r = 0.0;
  for (int i = 0; i < 4; i++) {
    r += a * noise(v);
    v = mat2(1.6, 1.2, -1.2, 1.6) * v;
    a *= 0.5;
  }
  return r;
}
// The same kind of pattern as fbm(), looked up: a fraction of the work, and it
// goes plain where it gets too fine to see. For colours. What needs a slope
// (waves) or is seen very large (clouds) takes fbm().
float patchy(vec2 v) { return texture(uPatches, v / 64.0).r; }
float patchyLod(vec2 v) { return textureLod(uPatches, v / 64.0, 0.0).r; }
vec4 ground(vec2 xz) { return textureLod(uGround, (xz + s.skyTop.w) / s.world.x, 0.0); }
// Never below 0: at a triangle's rim, values can run past its corners.
vec3 linear(vec3 c) { return pow(max(c, 0.0), vec3(2.2)); }

vec3 sky(vec3 d) {
  float h = max(d.y, 0.0);
  float up = pow(h, 0.45);
  vec3 c = mix(s.skyHorizon.rgb, s.skyTop.rgb, up) + s.mid.rgb * 4.0 * up * (1.0 - up);
  float sun = max(dot(d, s.sunDir.xyz), 0.0);
  c += s.sunColor.rgb * (0.10 * pow(sun, 8.0) + 0.25 * pow(sun, 90.0));
  if (GAP.w > 0.0) {
    float to = max(dot(d, GAP.xyz), 0.0), to4 = to * to * to * to;
    c += s.cloudColor.rgb * GAP.w * (0.22 * to4 + 0.9 * pow(to4, 12.0));
  }
  return c;
}
// Beams that fall out of that gap, spreading towards the land.
float shafts(vec3 d) {
  if (GAP.w <= 0.0) return 0.0;
  vec3 side = normalize(vec3(-GAP.z, 0.0, GAP.x));
  float x = dot(d, side), below = GAP.y - d.y;
  if (dot(d, GAP.xyz) < 0.6 || below < -0.03) return 0.0;
  float way = (x + 0.10 * below) / (0.22 + below), t = s.eye.w * 0.03;
  float rays = smoothstep(0.35, 0.80, noise(vec2(way * 9.0 + t, 3.0 + t * 0.4))) * 0.65 + smoothstep(0.40, 0.85, noise(vec2(way * 23.0 - t, 9.0))) * 0.35;
  return GAP.w * rays * smoothstep(-0.03, 0.05, below) * exp(-below * 4.5) * exp(-way * way * 1.6);
}
// Rings where drops land: how the water slopes there, x and z.
vec2 rainRings(vec2 xz, float away) {
  vec2 slope = vec2(0.0);
  float seen = STORM.y * smoothstep(34.0, 6.0, away);
  if (seen <= 0.0) return slope;
  for (int k = 0; k < 3; k++) {
    vec2 q = xz * (1.9 + 0.7 * float(k)) + float(k) * 13.7, cell = floor(q);
    float h = hash(cell + float(k) * 5.0), t = s.eye.w * 1.25 + h * 7.0, age = fract(t), turn = floor(t);
    vec2 at = q - cell - 0.32 - 0.36 * vec2(hash(cell + turn * 0.37), hash(cell + turn * 0.71 + 9.0));
    float r = length(at), off = (r - age * 0.32) * 26.0;
    slope += at / max(r, 0.01) * sin(off * 1.6) * exp(-off * off * 0.35) * (1.0 - age) * (1.0 - age) * smoothstep(0.34, 0.28, r);
  }
  return slope * 0.55 * seen;
}

// The shade of drifting clouds, where the sun's light passes their height.
float clouded(vec3 w) {
  vec2 at = w.xz + s.sunDir.xz * (420.0 - w.y) / max(s.sunDir.y, 0.25);
  float n = noise(at * 0.0031 + s.eye.w * vec2(0.010, 0.006)) * 0.68 + noise(at * 0.0093 + s.eye.w * vec2(0.014, 0.004)) * 0.32;
  return mix(1.0, mix(0.34, 1.0, smoothstep(0.66, 0.52, n)), (1.0 - s.sunColor.w) * s.world.z);
}
// Bands of wind running over the grass: 0 still, 1 a gust.
float gust(vec2 xz) {
  vec2 at = xz - s.wind.zw;
  float wide = noise(at * 0.045), fine = noise(at * vec2(0.16, 0.13));
  return smoothstep(0.35, 0.85, wide * 0.65 + fine * 0.35);
}
// The same without its fine half, for what stands high over the ground.
float gustHigh(vec2 xz) { return smoothstep(0.30, 0.80, noise((xz - s.wind.zw) * 0.045)); }
// How far the cel shading is past soft: flat colour, tones with an edge.
float celNow = s.cel.z;  // land and plants, unless a shader says otherwise
float drawn() { return (kLeft & 128) != 0 ? 0.0 : (kLeft & 256) != 0 ? 1.0 : smoothstep(0.55, 1.0, celNow); }
vec3 grassTint(vec2 xz) {
  float big = patchyLod(xz * 0.021), mid = noise(xz * 0.27);
  float k = clamp(big * 1.15 - 0.08 + (mid - 0.5) * 0.35, 0.0, 1.0);
  // Drawn: three greens, in patches with an edge.
  k = mix(k, 0.30 + 0.28 * smoothstep(0.40, 0.42, k) + 0.28 * smoothstep(0.56, 0.58, k), drawn());
  vec3 c = mix(kGrassDeep, kGrassBright, k);
  c *= mix(vec3(1.0), kSpringGrass, SEASON.x);
  c = mix(c, kStraw * (0.75 + 0.55 * k), max(max(SEASON.y * 0.70, SEASON.z * 0.62), PARCHED * 0.42 * smoothstep(0.25, 0.75, mid + big * 0.4)));
  return c * NATURAL.yzw;
}
// Where a soaked field gives way under whoever walks there, 0..1: beside paths
// first, and in patches. Only to be asked while there is mud.
float mired(vec2 xz, float path) {
  float low = fbm(xz * 0.085 + 41.0);
  return MUDDY * smoothstep(0.66 - 0.10 * MUDDY, 0.74, low + 0.30 * smoothstep(0.02, 0.45, path));
}
// Out in the open, not under one of the roofs.
bool outside(vec3 w);
// What the one who walks here takes from the light that comes from all over:
// darkest at the feet, gone an arm's length away or when jumping. Without it
// a body in open land looks pasted on. Only for land and grass.
float underfoot(vec3 w) {
  vec3 d = w - s.player.xyz;
  float away = dot(d.xz, d.xz), high = max(-d.y - 0.05, 0.0);
  return 1.0 - NATURAL.x * (0.52 * exp(-away * 7.0) + 0.24 * exp(-away * 1.6)) * exp(-high * high * 5.0);
}
bool outside(vec3 w) {
  for (int i = 0; i < 8 && s.roofMore[i].w > 0.0; i++) {
    vec2 d = w.xz - s.roof[i].xy, t = s.roofMore[i].xy;
    vec2 q = abs(vec2(d.x * t.x - d.y * t.y, d.x * t.y + d.y * t.x));
    if (q.x < s.roof[i].z && q.y < s.roof[i].w && w.y < s.roofMore[i].z) return false;
  }
  return true;
}
float darkness(vec3 w);
// How much snow lies here, 0..1: first on what is flat, later on slopes too.
float snowOn(vec3 w, vec3 n) {
  float deep = SEASON.w;
  if (deep <= 0.0 || n.y < 0.2) return 0.0;
  float uneven = (noise(w.xz * 1.9) - 0.5) * 0.22 + (noise(w.xz * 0.31) - 0.5) * 0.30;
  // On the shoulders of stones it breaks up into clumps.
  if (n.y < 0.93) uneven += ((noise(w.xz * 7.3 + w.y * 2.1) - 0.5) * 0.34 + (noise(w.xz * 19.0 + w.y * 7.0) - 0.5) * 0.18) * NATURAL.x;
  // With next to none left even the best spots are bare, so the last of it goes bit by bit.
  float from = mix(1.05, 0.42, deep) + 0.34 * (1.0 - smoothstep(0.0, 0.16, deep));
  float lies = smoothstep(from, from + mix(0.22, 0.10, drawn()), n.y + uneven * (1.0 - deep * 0.55));
  if (lies <= 0.0 || !outside(w)) return 0.0;
  return lies * (1.0 - darkness(w));
}

// How much of the sun arrives here, 0..1, by the shadow map `c`.
float arrives(int c, vec3 w, vec3 n) {
  vec4 q = s.shadow[c] * vec4(w + n * (0.04 + 0.12 * float(c)), 1.0);
  vec2 uv = q.xy * 0.5 + 0.5;
  float z = q.z - 0.0006 * float(c + 1), step_ = 1.2 / 2048.0, sum = 0.0;
  for (int k = 0; k < 4; k++) sum += texture(uShadow, vec4(uv + vec2((k & 1) * 2 - 1, (k & 2) - 1) * step_, float(c), z));
  // Where the four corners agree there is no edge of a shadow, and most of a
  // picture is that. Beside one, the five between them too.
#ifdef HAIR
  return sum * 0.25;  // so many layers, one behind the other, are soft enough
#endif
  if (sum < 0.001 || sum > 3.999) return sum * 0.25;
  sum += texture(uShadow, vec4(uv, float(c), z));
  for (int k = -1; k <= 1; k += 2) sum += texture(uShadow, vec4(uv + vec2(k, 0) * step_, float(c), z)) + texture(uShadow, vec4(uv + vec2(0, k) * step_, float(c), z));
  return sum / 9.0;
}
// Waves gather the sunlight into bright threads that wander over whatever lies
// below them, softer the deeper it lies (Scene::under).
float gathered(vec3 w) {
  float low = UNDER.y - w.y;
  if (UNDER.x <= 0.0 || low <= 0.0) return 1.0;
  vec2 q = w.xz + s.sunDir.xz / max(s.sunDir.y, 0.35) * low * 0.75, flow = s.eye.w * vec2(0.16, 0.11);
  vec2 bent = q + (vec2(patchy(q * 0.5 + flow), patchy(q * 0.5 + 9.0 - flow)) - 0.5) * 1.6;
  float a = 1.0 - abs(patchy(bent * 0.85 + flow * 1.7) * 2.0 - 1.0), b = 1.0 - abs(patchy(bent * 1.15 + 23.0 - flow * 1.3) * 2.0 - 1.0);
  float thread = pow(clamp(min(a, b) * 1.12, 0.0, 1.0), 7.0);
  float sharp = smoothstep(0.0, 0.5, low) * exp(-low * 0.10);
  return mix(1.0, (0.62 + 2.6 * thread * sharp) * exp(-low * 0.05), UNDER.x);
}
float sunlight(vec3 w, vec3 n) {
  float dist = distance(w, s.eye.xyz);
  int c = dist < s.cascade.x ? 0 : dist < s.cascade.y ? 1 : 2;
  // The shadow maps lie round the real eye; from a mirror's, take the closest
  // that holds the spot.
  if (kMirrored)
    for (c = 0; c < 3; c++) {
      vec2 at = abs((s.shadow[c] * vec4(w, 1.0)).xy);
      if (max(at.x, at.y) < 0.97) break;
    }
  if (dist > s.cascade.z || c > 2) return clouded(w) * gathered(w);
  float lit = arrives(c, w, n);
  // From one map to the next without a line, which would run ahead of whoever
  // walks: the coarser one begins well before the finer one ends.
#ifndef HAIR
  if (!kMirrored && c < 2) {
    float end = c == 0 ? s.cascade.x : s.cascade.y, over = smoothstep(0.84, 0.99, dist / end);
    if (over > 0.0) lit = mix(lit, arrives(c + 1, w, n), over);
  }
#endif
  if (lit <= 0.0 && dist < s.cascade.z * 0.85) return 0.0;
  return mix(lit, 1.0, smoothstep(s.cascade.z * 0.85, s.cascade.z, dist)) * clouded(w) * gathered(w);
}

// Light and air shared by everything: a soft two-tone sun (a painted look,
// not a photographed one), sky light from above, a warm bounce from below.
// How much of the daylight is kept out of a spot, 0..1.
float darkness(vec3 w) {
  int n = int(s.darkMore.x);
  if (n == 0) return 0.0;
  float open = 1.0;
  for (int i = 0; i < n; i++) {
    vec3 to = s.dark[i].xyz - w;
    float part = dot(to, to) / (s.dark[i].w * s.dark[i].w);
    if (part < 1.0) open *= 1.0 - s.darkHow[i >> 2][i & 3] * smoothstep(1.0, 0.64, part);
  }
  return 1.0 - open;
}
// How much of a lamp's light gets here, 0..1.
float lampShade(Lamp l, vec3 n, vec3 w) {
  int place = int(l.color.w) - 1;
  vec3 d = w - l.at.xyz, far = abs(d);
  d += n * (0.012 + 0.010 * max(far.x, max(far.y, far.z)));
  far = abs(d);
  int a = far.x >= far.y && far.x >= far.z ? 0 : far.y >= far.z ? 1 : 2;
  float z = far[a], deep = 1.0 - kLampNear / max(z * 0.996, kLampNear);
  vec2 uv = vec2(d[(a + 1) % 3], d[(a + 2) % 3]) / (z * kLampEdge) * 0.5 + 0.5;
  float layer = float(place * 6 + a * 2 + (d[a] < 0.0 ? 1 : 0)), sum = 0.0;
  for (int k = 0; k < 4; k++) {
    vec2 to = vec2(k < 2 ? -0.5 : 0.5, (k & 1) == 0 ? -1.0 : 1.0);
    sum += texture(uLampShade, vec4(uv + (k < 2 ? to : to.yx * vec2(1.0, 0.5)) * 1.6 / 512.0, layer, deep));
  }
  return mix(1.0, sum * 0.25, min(fract(l.color.w) / 0.98, 1.0));
}
// Light from windows and lanterns, at night and in the dark: on a surface that
// faces n, and what it shines back towards r.
void lamps(vec3 n, vec3 r, vec3 w, float dark, out vec3 light, out vec3 shine) {
  light = shine = vec3(0.0);
  if (s.cloudColor.w < 0.5) return;
  ivec2 square = ivec2(floor((w.xz - s.lampAt.xy) / 8.0));
  if (any(lessThan(square, ivec2(0))) || any(greaterThanEqual(square, ivec2(64)))) return;
  uint here = uint(square.y * 64 + square.x) * 2u, first = lampMap.of[here], many = lampMap.of[here + 1u];
  if (many >= 0x80000000u) {  // a crowded square: the list of the block of 2 m this is in
    vec3 at = vec3(w.xz - s.lampAt.xy - vec2(square) * 8.0, w.y - uintBitsToFloat(lampMap.of[first]));
    ivec3 part = clamp(ivec3(at * 0.5), ivec3(0), ivec3(3));
    here = first + 1u + uint(part.z * 16 + part.y * 4 + part.x) * 2u, first = lampMap.of[here], many = lampMap.of[here + 1u];
  }
  for (uint i = first; i < first + many; i++) {
    Lamp l = all.lamp[lampMap.of[i]];
    vec3 to = l.at.xyz - w;
    float d2 = dot(to, to), reach = l.at.w * mix(s.darkMore.y, 1.0, dark);
    float fade = clamp(1.0 - d2 / max(reach * reach, 0.0001), 0.0, 1.0);
    if (fade <= 0.0) continue;
    vec2 face = max(vec2(dot(n, to), dot(r, to)) * inversesqrt(d2 + 0.0001) * 0.7 + 0.3, 0.0);
    if (max(face.x, face.y) <= 0.0) continue;  // turned away: no need to ask for its shadow
    vec3 much = l.color.rgb * (fade * fade / (0.6 + d2 * 0.35));
    if (l.color.w >= 1.0) much *= lampShade(l, n, w);
    light += much * face.x, shine += much * face.y;
  }
}
// How far apart two dots next to each other look in a surface: a small round
// thing shows a lot of the world in a few dots.
float mirrorSpread = 0.0;
// What a shiny surface at `w` shows towards `r`, or `sky_` where that isn't known.
vec3 around(vec3 w, vec3 r, float rough, vec3 sky_, float near, float far) {
  float much = s.around.w * (1.0 - smoothstep(0.55, 0.85, rough));
  if (much <= 0.0) return sky_;
  vec3 from = w - s.around.xyz;
  much *= 1.0 - smoothstep(near, far, length(from));
  if (much <= 0.0) return sky_;
  // Taken at one spot, used at others: as if all stood a room's width away,
  // and the ground where it is.
  float reach = 8.0;
  if (r.y < -0.01) reach = clamp((w.y - s.player.y) / -r.y, 0.3, reach);
  float wide = max(rough * rough * 1.2, mirrorSpread) * float(textureSize(uAround, 0).x) / 1.57;
  return mix(sky_, textureLod(uAround, from + r * reach, log2(max(wide, 1.0))).rgb, much);
}
vec3 around(vec3 w, vec3 r, float rough, vec3 sky_) { return around(w, r, rough, sky_, 12.0, 20.0); }
// What the surface is made of, for shade().
struct Stuff {
  float rough, metal, sheen, through;
};
const Stuff kChalk = Stuff(1.0, 0.0, 0.0, 0.0);

float m_rim(Stuff m) { return m.through > 0.0 ? 0.0 : 1.0; }
vec3 shade(vec3 albedo, vec3 n, vec3 w, float shadow, Stuff m) {
  float dark = darkness(w), open = mix(1.0, 0.03, dark);
  shadow *= open;
  vec3 v = normalize(s.eye.xyz - w);
  float d = dot(n, s.sunDir.xyz), cel = celNow;
  // The edges of cast shadows are drawn as well.
  shadow = mix(shadow, smoothstep(0.30, 0.62, shadow), cel);
  vec2 edge = mix(kEdge, kCelEdge, cel);
  float flat_ = drawn();
  float lit = mix(max(d, 0.0), smoothstep(edge.x, edge.y, d) * mix(1.0, 0.86 + 0.14 * smoothstep(0.55, 0.62, d), cel), mix(kPainted, 1.0, cel)) * shadow;
  // Full cel shading has three plain tones: shade, half light and light.
  float tones = (0.58 * smoothstep(0.07, 0.10, d) + 0.42 * smoothstep(0.40, 0.43, d)) * smoothstep(0.42, 0.52, shadow);
  lit = mix(lit, tones, flat_);
  lit += m.through * max(-d, 0.0) * shadow * (1.0 - flat_);
  float day = s.world.z, up = n.y * 0.5 + 0.5;
  // Drawn shade is flat: what faces down takes one tone, what faces up another.
  up = mix(up, 0.30 + 0.55 * smoothstep(0.38, 0.50, up), cel * 0.6);
  vec3 nightSky = kNightSky * s.night.y, nightGround = kNightGround * s.night.y;
  // The ground gives back its own colour: green, straw or white.
  vec3 ground = kDayGround * mix(vec3(1.0), mix(mix(vec3(0.94, 1.10, 0.76), vec3(1.16, 1.06, 0.72), SEASON.y), vec3(1.45, 1.55, 1.85), SEASON.w), open * s.night.z);
  vec3 ambient = mix(mix(nightGround, ground, day),
                     s.skyTop.rgb * 0.62 + mix(nightSky, kDaySky, day) * s.other.rgb, up);
  if (s.moonLight.w > 1.5) ambient += s.moonLight.rgb * mix(max(dot(n, s.moon[1].xyz), 0.0), smoothstep(0.05, 0.12, dot(n, s.moon[1].xyz)), cel);
  // And one cool colour for all shade, so that it reads as a shape.
  ambient = mix(ambient, mix(nightSky + s.moonLight.rgb * 0.5, kCelShade, day) * s.other.rgb * (0.90 + 0.16 * smoothstep(0.38, 0.42, n.y * 0.5 + 0.5)), flat_);
  ambient *= open * (1.0 - s.darkMore.w);
  float facing = clamp(dot(n, v), 0.0, 1.0);
  float rim = mix(pow(1.0 - facing, 4.0), smoothstep(0.62, 0.74, 1.0 - facing) * 0.55, cel) * (kRim + m.sheen) * (0.35 + 0.65 * shadow);
  rim = mix(rim, smoothstep(0.70, 0.73, 1.0 - facing) * 0.5 * step(0.07, d) * shadow * m_rim(m), flat_);
  vec3 r = reflect(-v, n), fromLamps, shineLamps;
  lamps(n, r, w, dark, fromLamps, shineLamps);
  vec3 c = albedo * (1.0 - m.metal) * (s.sunColor.rgb * lit + ambient + fromLamps) +
           rim * open * albedo * s.skyHorizon.rgb;
  if (m.rough > 0.97) return c;
  // The highlight: a real one in size and place, with a drawn edge.
  vec3 h = normalize(v + s.sunDir.xyz);
  float a = max(m.rough * m.rough, 0.02), nh = max(dot(n, h), 0.0);
  float q = nh * nh * (a * a - 1.0) + 1.0;
  float shine = min(a * a / (3.1416 * q * q), 40.0) * max(d, 0.0) * shadow;
  float peak = min(1.0 / (3.1416 * a * a), 40.0);
  shine = mix(shine, peak * 0.6 * smoothstep(0.25, 0.45, shine / peak) * step(0.0, d) * shadow, kPainted * 0.6);
  vec3 f0 = mix(vec3(0.04), albedo, m.metal);
  vec3 f = f0 + (max(vec3(1.0 - m.rough), f0) - f0) * pow(1.0 - facing, 5.0);
  // What it mirrors: the sky above, the ground's warmth below; blurred to a
  // plain glow as it gets rougher.
  vec3 seen = mix(mix(kNightGround, kDayGround, day) * 1.4, sky(vec3(r.x, abs(r.y), r.z)),
                  smoothstep(-0.25 - m.rough, 0.15 + m.rough, r.y)) * open;
  seen = around(w, r, m.rough, mix(seen, ambient * 1.3, m.rough * m.rough));
  return c + f * (s.sunColor.rgb * shine + seen * mix(0.55, 1.0, m.metal) + shineLamps * (1.0 - m.rough));
}
vec3 shade(vec3 albedo, vec3 n, vec3 w, float shadow, float through) {
  return shade(albedo, n, w, shadow, Stuff(1.0, 0.0, 0.0, through));
}
// How far a surface turned a little from `flat_` moves what is seen in it.
vec2 mirrorShift(vec3 n, vec3 flat_) {
  vec4 q = s.viewProj * vec4(n - flat_, 0.0);
  return vec2(q.x, -q.y);
}
// Fog is thickest at the water and half gone 25 metres up. `rise` = how much
// higher the far end is. Returns how much of it is in the way, 0..1.
float fog(float dist, float rise) {
  const float kHigh = 36.0;
  float most = s.skyHorizon.w * s.skyHorizon.w * 0.12, here = exp(-max(s.eye.y - s.sunDir.w, 0.0) / kHigh);
  float up = clamp(rise / kHigh, -max(s.eye.y - s.sunDir.w, 0.0) / kHigh, 60.0);
  float along = abs(up) < 0.001 ? 1.0 : (1.0 - exp(-up)) / up;
  return 1.0 - exp(-most * here * along * dist);
}
vec3 fogColour(vec3 dir) {
  vec3 c = mix(s.skyHorizon.rgb, s.skyTop.rgb, 0.15);
  c = mix(c, vec3(dot(c, vec3(0.30, 0.59, 0.11))) * vec3(1.03, 1.0, 0.98), 0.55);
  return c + s.sunColor.rgb * 0.10 * pow(max(dot(dir, s.sunDir.xyz), 0.0), 6.0);
}
// Fog in banks (Scene::banks): how much of it is on the way to there, `much`
// if it were even. They lie long and flat and drift with the wind; three looks
// along the way find them.
float banked(float much, vec3 dir, float dist) {
  if (STORM.z <= 0.0 || much <= 0.0) return much;
  float n = 0.0, far = min(dist, 1400.0);
  for (int k = 1; k <= 3; k++) {
    vec3 w = s.eye.xyz + dir * far * float(k * k) / 9.0;
    float high = w.y - s.sunDir.w;
    vec2 q = (w.xz - s.wind.zw * 0.35) * vec2(0.0085, 0.0085) + vec2(high * 0.016, -high * 0.024) + s.eye.w * vec2(0.004, 0.003);
    n += noise(q) * 0.66 + noise(q * 2.7 + 5.0) * 0.34;
  }
  float thick = -log(max(1.0 - much, 1e-4)) * mix(1.0, 0.18 + 2.3 * smoothstep(0.30, 0.72, n / 3.0), STORM.z);
  return 1.0 - exp(-thick);
}
// What shines still shows through fog, as a soft light: what to add for it.
vec3 through(vec3 glow, vec3 w) {
  if (STORM.z <= 0.0 || dot(glow, vec3(1.0)) <= 0.0) return vec3(0.0);
  vec3 d = w - s.eye.xyz;
  float dist = length(d);
  return glow * 0.55 * STORM.z * banked(fog(dist, d.y), d / max(dist, 0.001), dist) * exp(-dist * 0.004);
}
// How much of a layer that thins out upwards, `high` metres to a third, lies
// on the way: metres of it as thick as at the water.
float layer(float from, float rise, float dist, float high) {
  float up = clamp(rise / high, -max(from, 0.0) / high, 60.0);
  return exp(-max(from, 0.0) / high) * (abs(up) < 0.001 ? 1.0 : (1.0 - exp(-up)) / up) * dist;
}
// The air one sees (Scene::airy): not one even veil but depth, thicker low down.
vec3 aired(vec3 c, vec3 w, vec3 dir, float dist, vec3 low) {
  if (dist < 22.0) return c;
  float from = s.eye.y - s.sunDir.w, clear = 1.0 - 22.0 / dist;
  float early = mix(0.35, 1.0, smoothstep(0.62, 0.22, s.sunDir.y));  // dawn and evening
  float wide = layer(from, w.y - s.eye.y, dist, 70.0) * 0.00075 * (0.8 + 0.3 * early);
  // Mist on the water and in the hollows, in drifting banks.
  // More of it: first deeper on the water and far away, not before one's nose.
  float more = max(AIRY.x - 2.0, 0.0) / 3.0;
  float mist = layer(from, w.y - s.eye.y, dist, mix(3.2, 7.0, more)) * 0.016 * early;
  if (mist > 0.01) mist *= 0.35 + 0.95 * smoothstep(0.30, 0.70, noise(w.xz * 0.013 + vec2(s.eye.w * 0.012, 0.0)));
  float sunward = max(dot(dir, s.sunDir.xyz), 0.0);
  vec3 lightIn = s.sunColor.rgb * s.world.z * (1.0 - 0.8 * s.sunColor.w);
  float s2 = sunward * sunward, s8 = s2 * s2 * s2 * s2;
  vec3 glow = lightIn * (0.05 * s2 + 0.13 * s8 * s2);
  float a = (1.0 - exp(-AIRY.x * clear * wide)) * mix(0.66, 0.84, more), b = (1.0 - exp(-AIRY.x * clear * mist)) * mix(0.68, 0.88, more);
  c = mix(c, low * vec3(0.86, 0.86, 0.96) + glow, a);
  return mix(c, low * 1.02 + glow * 1.3, b);
}
// Under water (Scene::under): it takes the red out first and swallows what is
// far, bright towards the surface and dark towards the deep, with the sun
// coming down in shafts.
vec3 drowned(vec3 c, vec3 dir, float dist) {
  float low = max(UNDER.y - s.eye.y, 0.0), way = dir.y > 0.0 ? min(dist, low / max(dir.y, 0.0005)) : dist;
  vec3 hue = s.deep.w > 0.0 ? mix(vec3(0.05, 0.36, 0.38), s.deep.rgb / max(max(s.deep.r, max(s.deep.g, s.deep.b)), 0.01) * 0.40, 0.6 * s.deep.w) : vec3(0.05, 0.36, 0.38);
  float day = mix(0.13, 1.0, s.world.z) * (1.0 - 0.45 * s.sunColor.w);
  vec3 body = hue * day * mix(0.22, 1.0, smoothstep(-0.7, 0.9, dir.y)) * exp(-low * 0.05);
  // Shafts: threads of light on the wall round the way the sun comes from.
  vec3 sun = normalize(vec3(s.sunDir.x * 0.75, max(s.sunDir.y, 0.25), s.sunDir.z * 0.75)), side = normalize(cross(sun, vec3(0.31, 0.17, 0.93))), other = cross(sun, side);
  float to = dot(dir, sun), round = atan(dot(dir, side), dot(dir, other)), t = s.eye.w * 0.25;
  float ray = patchy(vec2(sin(round) * 5.0 + t, cos(round) * 5.0 - t * 0.6)) * 0.6 + patchy(vec2(sin(round) * 11.0 - t, cos(round) * 11.0 + 30.0)) * 0.4;
  body += s.sunColor.rgb * vec3(0.10, 0.20, 0.17) * day * (0.10 + 1.5 * smoothstep(0.48, 0.80, ray)) * pow(clamp(to * 0.5 + 0.5, 0.0, 1.0), 5.0) * exp(-low * 0.06) * (1.0 - exp(-way * 0.09));
  float clear = max(UNDER.z, 1.0);
  vec3 left = exp(-way * vec3(4.6, 2.5, 2.2) / clear);
  return mix(c, c * left + body * (1.0 - left), UNDER.x);
}
// Air between the eye and a thing: it takes the red out first, so far hills
// turn blue, and glows towards the sun. A thin mist lies in the low places.
vec3 air(vec3 c, vec3 w) {
  vec3 d = w - s.eye.xyz;
  float dist = length(d), clouds = s.sunColor.w;
  vec3 dir = d / max(dist, 0.001);
  if (UNDER.x >= 1.0) return drowned(c, dir, dist);
  vec3 left = exp(-dist * vec3(0.00062, 0.00078, 0.00100) * (1.0 + 1.6 * clouds) * (1.0 - 0.60 * NATURAL.x));
  vec3 low = sky(normalize(vec3(dir.x, 0.04, dir.z)));
  vec3 blue = mix(low, s.skyTop.rgb * 0.95 + low * 0.16, 0.80 * (1.0 - clouds) * s.world.z);
  c = c * left + blue * (1.0 - left);
  float thick = 0.0011 * exp(-max(min(w.y, s.eye.y) - s.sunDir.w, 0.0) / 14.0);
  float mist = 1.0 - exp(-max(dist - 25.0, 0.0) * thick);
  c = mix(c, low, mist * 0.6);
  if (AIRY.x > 0.0) c = aired(c, w, dir, dist, low);
  if (GAP.w > 0.0) {
    // A curtain of rain hangs before what is far, and the beams stand before it.
    c = mix(c, s.skyHorizon.rgb * 0.95, 0.55 * STORM.y * smoothstep(60.0, 900.0, dist));
    c += s.cloudColor.rgb * 0.85 * shafts(dir) * smoothstep(120.0, 700.0, dist);
  }
  if (s.skyHorizon.w > 0.0) c = mix(c, fogColour(dir), banked(fog(dist, d.y), dir, dist));
  return UNDER.x > 0.0 ? drowned(c, dir, dist) : c;
}
