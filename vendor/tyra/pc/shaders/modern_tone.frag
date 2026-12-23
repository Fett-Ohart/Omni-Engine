#version 450
layout(set = 0, binding = 0) uniform sampler2D uScene;  // HDR, with mips
layout(set = 1, binding = 0) uniform sampler2D uCorner;  // shade in corners, sun rays
layout(set = 1, binding = 1) uniform sampler2D uDepth;
layout(push_constant) uniform P {
  vec4 size;  // drawn w h, image w h
  vec4 how;   // corners, rays, ink, across the picture to the sun
  vec4 sun;   // its colour, down the picture to it
  vec4 grade[3];  // rows: what red, green, blue become of the three and 1
  vec4 lens;  // what is sharp (as depth), blur of the rest, flare, height / width
} p;
layout(set = 2, binding = 0, std140) uniform F {
  mat4 before;  // from a place on this picture to where it was on the last
  vec4 how;   // how bright, smear of what moves, seconds, heat
  vec4 more;  // bounced light, the depth nearer than which nothing smears, fires, width / height
  vec4 lens;
  vec4 hot[8];  // where on the picture, half width in heights, depth
} f;
layout(set = 2, binding = 1) uniform sampler2D uBounce;
layout(set = 2, binding = 4) uniform sampler2D uGlow;
float depth(vec2 uv) { return textureLod(uDepth, uv, 0.0).r; }
// The smaller pictures are only drawn in their top left part, whole dots of it,
// and what lies beyond may be anything at all: the last spot to read "by"
// times smaller, in a picture so large. A hair before the middle of the last
// dot: at its middle the card mixes in none of the next one, and none of what
// is not a number is still not a number.
vec2 lastOf(float by, ivec2 full) { return (max(floor(p.size.xy / by), vec2(1.0)) - 0.52) / vec2(full); }
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
// How far out of focus a depth is, 0..1.
float vague(float d) { return min(abs(1.0 - d / p.lens.x), 1.0) * p.lens.y; }
// The picture as through a wide open lens: each spot is spread over a disc.
vec3 blurred(vec2 uv, vec2 part, float mine) {
  const int kTaps = 28;
  float d = depth(uv), wide = p.size.y * 0.014;
  vec3 sum = textureLod(uScene, uv, 0.0).rgb;
  float all = 1.0, turn = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.2832;
  for (int i = 0; i < kTaps; i++) {
    float r = sqrt((float(i) + 0.5) / float(kTaps)), a = float(i) * 2.39996 + turn;
    vec2 at = clamp(uv + vec2(cos(a), sin(a)) * r * wide / p.size.zw, vec2(0.0), lastOf(2.0, textureSize(uScene, 1)));
    float q = depth(at), other = vague(q);
    // What is behind doesn't spill over what is sharp in front of it.
    if (q < d) other = min(other, mine);
    float w = smoothstep(r - 0.12, r + 0.12, other);
    // Bright spots stay bright, without sparkling.
    vec3 c = min(textureLod(uScene, at, 1.0).rgb, vec3(12.0));
    sum += c * w, all += w;
  }
  return sum / all;
}
// Pale discs and a ring on the line from the sun through the middle.
vec3 flare(vec2 at) {
  vec2 sun = vec2(p.how.w, p.sun.w), part = p.size.xy / p.size.zw;
  float seen = 0.0;
  for (int i = 0; i < 8; i++) {
    float a = float(i) * 0.7854;
    vec2 q = clamp(sun + vec2(cos(a) * p.lens.w, sin(a)) * 0.012, 0.0, 1.0) * part;
    seen += depth(q) < 1e-5 ? 0.125 : 0.0;
  }
  if (seen <= 0.0) return vec3(0.0);
  vec2 wide = vec2(1.0 / p.lens.w, 1.0), from = (sun - 0.5) * wide, here = (at - 0.5) * wide;
  vec3 sum = vec3(0.0);
  const vec4 kGhost[5] = vec4[](vec4(-0.35, 0.035, 0.9, 0.55), vec4(-0.62, 0.070, 0.5, 0.35), vec4(-0.95, 0.022, 0.7, 0.9), vec4(-1.30, 0.110, 0.2, 0.22), vec4(0.45, 0.026, 0.6, 0.45));
  for (int i = 0; i < 5; i++) {
    float r = length(here - from * kGhost[i].x) / kGhost[i].y;
    float disc = smoothstep(1.0, 0.80, r) * (0.35 + 0.65 * smoothstep(0.3, 1.0, r));
    sum += mix(vec3(1.0, 0.62, 0.30), vec3(0.45, 0.80, 1.0), kGhost[i].z) * disc * kGhost[i].w;
  }
  float halo = length(here - from) / 0.34;
  sum += vec3(1.0, 0.75, 0.5) * smoothstep(0.07, 0.0, abs(halo - 1.0)) * 0.10;
  return sum * seen * p.lens.z * p.sun.rgb;
}
// Hot air bends what is seen through it.
vec2 trembles(vec2 at, vec2 part) {
  vec2 sum = vec2(0.0);
  float d = depth(at * part), t = f.how.z;
  for (int i = 0; i < int(f.more.z); i++) {
    vec4 h = f.hot[i];
    vec2 q = (at - h.xy) * vec2(f.more.w, -1.0) / h.z;  // up from the fire, in its own widths
    if (q.y < 0.0 || q.y > 6.0 || d > h.w * 1.02) continue;
    float in_ = smoothstep(1.0 + q.y * 0.25, 0.2, abs(q.x)) * smoothstep(0.0, 0.6, q.y) * smoothstep(6.0, 2.0, q.y);
    sum += vec2(sin(q.y * 5.0 - t * 9.0 + sin(q.x * 4.0 + t * 3.0)), 0.5 * sin(q.y * 7.0 - t * 11.0 + q.x * 3.0)) * in_ * h.z * 0.045;
  }
  if (f.how.w > 0.0 && d > 1e-5) {
    float away = f.lens.z / d, in_ = smoothstep(45.0, 160.0, away) * f.how.w;
    sum += vec2(sin(at.y * 420.0 - t * 5.0 + sin(at.x * 60.0 + t)), 0.6 * sin(at.y * 300.0 - t * 7.0 + at.x * 90.0)) * in_ * 0.0011;
  }
  return sum * vec2(1.0 / f.more.w, 1.0);
}
// The picture smeared along the way each spot has gone since the last one.
float smear = 0.0;  // how much of that there was
vec3 smeared(vec2 at, vec2 part, vec3 c) {
  float d = depth(at * part);
  if (d > f.more.y) return c;
  vec4 was = f.before * vec4(at.x * 2.0 - 1.0, 1.0 - at.y * 2.0, d, 1.0);
  if (was.w <= 0.0) return c;
  vec2 way = (at - vec2(was.x / was.w * 0.5 + 0.5, 0.5 - was.y / was.w * 0.5)) * f.how.y * smoothstep(1.0, 0.6, d / f.more.y);
  float l = length(way * vec2(f.more.w, 1.0));
  if (l < 0.0015) return c;
  way *= min(1.0, 0.045 / l), smear = smoothstep(0.002, 0.010, l);
  float all = 1.0, turn = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
  for (int i = 0; i < 10; i++) {
    vec2 q = at + way * ((float(i) + 0.5 + turn) / 10.0 - 0.5);
    if (q.x < 0.0 || q.y < 0.0 || q.x > 1.0 || q.y > 1.0 || depth(q * part) > f.more.y) continue;
    c += min(textureLod(uScene, min(q * part, part - 1.0 / p.size.zw), 0.0).rgb, vec3(12.0)), all += 1.0;
  }
  return c / all;
}
void main() {
  // The scene may fill only the top left part of its image.
  vec2 part = p.size.xy / p.size.zw, uv = vUV * part;
  if (f.more.z > 0.0 || f.how.w > 0.0) uv = clamp(vUV + trembles(vUV, part), vec2(0.0), 1.0 - 1.0 / p.size.xy) * part;
  if (part.x < 1.0 || part.y < 1.0) uv = min(uv, lastOf(1.0, textureSize(uScene, 0)));
  vec4 seen = textureLod(uScene, uv, 0.0);
  vec3 c = seen.rgb;
  float soft = 0.0;
  if (p.lens.y > 0.0) {
    soft = vague(depth(uv));
    c = blurred(uv, part, soft);
  } else if (f.how.y > 0.0) {
    c = smeared(uv / part, part, c);
  }
  if (f.more.x > 0.0) {
    // It takes on the colour of what it falls on, which is guessed from the
    // picture: that colour without its light.
    vec3 comes = textureLod(uBounce, min(uv, lastOf(4.0, textureSize(uBounce, 0))), 0.0).rgb * f.more.x;
    float most = max(c.r, max(c.g, c.b));
    c += comes * (c / (most + 0.05)) * 1.6 * smoothstep(1.1, 0.25, most);
  }
  vec4 corner = textureLod(uCorner, min(uv, lastOf(2.0, textureSize(uCorner, 0))), 0.0);
  // Shade in corners is blue, like the sky that still reaches them.
  // Thin hair (kHairy in modern_mesh.glsl) is all corners, and has its own shade.
  float hairy = smoothstep(0.20, 0.30, seen.a) * step(seen.a, 0.5);
  c *= mix(vec3(1.0), mix(vec3(0.26, 0.31, 0.44), vec3(1.0), corner.r), p.how.x * (1.0 - 0.5 * min(p.how.z, 1.0)) * (1.0 - 0.8 * hairy));
  if (p.how.z > 0.0 && seen.a > 0.5 && soft < 1.0) {
    // Depth here is 1 / distance, which runs straight over any flat thing: a
    // bend in it is an edge.
    float d = depth(uv);
    vec2 px = max(p.size.y / 720.0, 1.0) / p.size.zw;
    vec2 end = lastOf(1.0, textureSize(uScene, 0));
    float bend = abs(depth(uv - vec2(px.x, 0)) + depth(vec2(min(uv.x + px.x, end.x), uv.y)) - 2.0 * d) +
                 abs(depth(uv - vec2(0, px.y)) + depth(vec2(uv.x, min(uv.y + px.y, end.y))) - 2.0 * d);
    float line = smoothstep(0.025, 0.09, bend / max(d, 1e-6));
    line *= smoothstep(0.0011, 0.0035, d) * p.how.z;  // gone by 90 m
    // None along somebody's hair.
    for (int i = 0; i < 4; i++) {
      float other = textureLod(uScene, min(uv + vec2(i < 2 ? px.x : 0.0, i < 2 ? 0.0 : px.y) * (i % 2 == 0 ? 1.0 : -1.0), end), 0.0).a;
      if (other > 0.2 && other < 0.5) line = 0.0;
    }
    line *= clamp(seen.a * 2.0 - 1.0, 0.0, 1.0);  // and in fog
    line *= (1.0 - min(soft * 3.0, 1.0)) * (1.0 - smear);
    c *= mix(vec3(1.0), vec3(0.12, 0.09, 0.10), line);
  }
  // modern_glow.frag
  c = mix(c, textureLod(uGlow, min(uv, lastOf(4.0, textureSize(uGlow, 0))), 0.0).rgb, 0.10);
  c += p.sun.rgb * corner.g * p.how.y;
  // What the air caught: modern_air.frag.
  c += p.sun.rgb * corner.b * corner.b * 16.0 + vec3(1.0, 0.60, 0.26) * corner.a * corner.a * 4.0;
  if (p.lens.z > 0.0) c += flare(vUV);
  c *= 0.92 * f.how.x;
  c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
  c = clamp(c, 0.0, 1.0);
  c = pow(c, vec3(1.0 / 2.2));
  // The darkest places keep a little blue: never black.
  c += vec3(0.030, 0.036, 0.055) * pow(1.0 - c, vec3(3.0));
  c = mix(vec3(dot(c, vec3(0.299, 0.587, 0.114))), c, 1.06);
  vec4 one = vec4(clamp(c, 0.0, 1.0), 1.0);
  c = clamp(vec3(dot(p.grade[0], one), dot(p.grade[1], one), dot(p.grade[2], one)), 0.0, 1.0);
  vec2 q = vUV - 0.5;
  c *= 1.0 - dot(q, q) * 0.28;
  // For modern_steady.frag: 1 where smoke or a spark is.
  outColor = vec4(c, f.lens.w < 0.5 ? 1.0 : step(0.002, seen.a) * step(seen.a, 0.2));
}
