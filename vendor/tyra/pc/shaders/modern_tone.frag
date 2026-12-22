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
float depth(vec2 uv) { return textureLod(uDepth, uv, 0.0).r; }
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
    vec2 at = clamp(uv + vec2(cos(a), sin(a)) * r * wide / p.size.zw, vec2(0.0), part - 1.0 / p.size.zw);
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
void main() {
  // The scene may fill only the top left part of its image.
  vec2 part = p.size.xy / p.size.zw, uv = vUV * part;
  vec4 seen = textureLod(uScene, uv, 0.0);
  vec3 c = seen.rgb;
  float soft = 0.0;
  if (p.lens.y > 0.0) {
    soft = vague(depth(uv));
    c = blurred(uv, part, soft);
  }
  vec2 corner = textureLod(uCorner, uv, 0.0).rg;
  // Shade in corners is blue, like the sky that still reaches them.
  c *= mix(vec3(1.0), mix(vec3(0.26, 0.31, 0.44), vec3(1.0), corner.r), p.how.x * (1.0 - 0.5 * min(p.how.z, 1.0)));
  if (p.how.z > 0.0 && seen.a > 0.5 && soft < 1.0) {
    // Depth here is 1 / distance, which runs straight over any flat thing: a
    // bend in it is an edge.
    float d = depth(uv);
    vec2 px = max(p.size.y / 720.0, 1.0) / p.size.zw;
    float bend = abs(depth(uv - vec2(px.x, 0)) + depth(uv + vec2(px.x, 0)) - 2.0 * d) +
                 abs(depth(uv - vec2(0, px.y)) + depth(uv + vec2(0, px.y)) - 2.0 * d);
    float line = smoothstep(0.025, 0.09, bend / max(d, 1e-6));
    line *= smoothstep(0.0011, 0.0035, d) * p.how.z;  // gone by 90 m
    line *= clamp(seen.a * 2.0 - 1.0, 0.0, 1.0);  // and in fog
    line *= 1.0 - min(soft * 3.0, 1.0);
    c *= mix(vec3(1.0), vec3(0.12, 0.09, 0.10), line);
  }
  vec3 glow = vec3(0.0);
  for (int i = 2; i < 6; i++) {
    vec2 px = 0.5 / vec2(textureSize(uScene, i));
    for (int k = 0; k < 4; k++) {
      vec2 at = uv + px * vec2(k % 2 == 0 ? -1 : 1, k < 2 ? -1 : 1);
      glow += textureLod(uScene, min(at, max(part - px * 2.0, px)), float(i)).rgb;
    }
  }
  c = mix(c, glow / 16.0, 0.10);
  c += p.sun.rgb * corner.g * p.how.y;
  if (p.lens.z > 0.0) c += flare(vUV);
  c *= 0.92;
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
  outColor = vec4(c, 1.0);
}
