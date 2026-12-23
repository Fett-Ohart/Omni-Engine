// Hair (Material::Fur). Shared by modern_mesh.vert and modern_ways.vert.
// Surface::fine reaches the shader in the Push's last number.
#define FINE(tint) ((tint).w > 3.5)
const float kHairThin = 0.0023;  // the same for Surface::fine
const float kHairWide = 0.0036;  // metres from one hair, or rather lock, to the next
// Where a spot of the skin is at `h` of the hair's length: straight out at
// first, then more and more the way it is combed. Wet hair lies flat.
// fine: Surface::fine, hair as thin as an animal's, which bends over evenly.
vec3 furAt(vec3 w, vec3 n, vec3 comb, float h, float len, float worn, bool fine) {
  float wet = worn < 0.0 ? fract(-worn) : 0.0, lies = mix(0.75, 1.5, wet);
  vec3 along = comb - n * dot(comb, n);
  if (fine) along = normalize(along + n * 1e-4);
  // Nothing goes far on a breeze that is a finger long.
  along += 0.18 * vec3(sin(s.eye.w * 2.1 + w.y * 9.0), 0.0, cos(s.eye.w * 1.7 + w.y * 7.0)) * min(length(s.wind.xy), 2.0);
  if (fine) return w + (n * h * 0.55 * mix(1.0, 0.45, wet) + along * h * (0.55 + 0.75 * h)) * len;
  return w + (n * h * (1.0 - 0.35 * h * lies) * mix(1.0, 0.45, wet) + along * h * h * lies) * len;
}
// Which way it lies there, on the standing body: the corners' green and blue.
vec3 combed(vec4 color) {
  vec2 q = color.gb * 2.0 - 1.0;
  return vec3(q.x, -sqrt(max(1.0 - dot(q, q), 0.0)), q.y);
}
