// Hair (Material::Fur). Shared by modern_mesh.vert and modern_ways.vert.
// Surface::fine reaches the shader in the Push's last number.
#define FINE(tint) ((kLeft & 48) != 0 ? (kLeft & 32) != 0 : (tint).w > 3.5)
const float kHairThin = 0.0023;  // the same for Surface::fine
const float kHairWide = 0.0036;  // metres from one hair, or rather lock, to the next
// Where a spot of the skin is at `h` of the hair's length: straight out at
// first, then more and more the way it is combed. Wet hair lies flat.
// fine: Surface::fine, hair as thin as an animal's, which bends over evenly.
// body: where whoever wears it stands. air: Draw::air, and how far through its
// waves it is, 0 to 2 pi.
vec3 furAt(vec3 w, vec3 n, vec3 comb, float h, float len, float worn, bool fine, vec3 body, vec4 air) {
  float wet = worn < 0.0 ? fract(-worn) : 0.0, lies = mix(0.75, 1.5, wet);
  vec3 along = comb - n * dot(comb, n);
  if (fine) along = normalize(along + n * 1e-4);
  float up = fine ? 0.55 * mix(1.0, 0.45, wet) : (1.0 - 0.35 * h * lies) * mix(1.0, 0.45, wet), over = fine ? 0.55 + 0.75 * h : h * lies;
  vec3 off = n * up + along * over;
  float blows = length(air.xyz);
  if (blows > 0.005) {
    vec3 way = air.xyz / blows, at = w - body;
    // Short hair hardly gives, and neither does wet hair, which sticks together.
    float gives = smoothstep(0.002, 0.030, len) * mix(1.0, 0.10, wet);
    // Waves run over the coat with the wind, and the tips tremble in it.
    float waves = sin(dot(at, way) * 11.0 - air.w + 1.4 * sin(at.y * 7.0 + at.x * 5.0 - at.z * 4.0));
    float tips = sin(dot(at, vec3(47.0, 39.0, 43.0)) - air.w * 3.0);
    float push = 1.5 * gives * blows / (1.0 + 0.30 * blows) * (1.0 + 0.55 * waves + 0.18 * tips * h);
    float into = -dot(way, n);  // 1 = the wind blows straight at the skin here
    float was = length(off);
    off += (way + n * into) * push * (0.25 + 1.35 * h);        // along the skin with the wind
    off += n * push * h * (into > 0.0 ? -0.45 * into : -0.40 * into);  // pressed flat, or lifted in the lee
    off += n * push * h * 0.45 * max(0.0, -dot(along, way));       // against the way it lies: it stands up
    off += n * max(0.0, 0.16 - dot(off, n));                      // never into the skin
    off *= was / max(length(off), 1e-4);                           // hair doesn't stretch
  }
  return w + off * h * len;
}
// Which way it lies there, on the standing body: the corners' green and blue.
vec3 combed(vec4 color) {
  vec2 q = color.gb * 2.0 - 1.0;
  return vec3(q.x, -sqrt(max(1.0 - dot(q, q), 0.0)), q.y);
}
