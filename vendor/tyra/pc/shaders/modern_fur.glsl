// Hair (Material::Fur). Shared by modern_mesh.vert and modern_ways.vert.
const float kHairWide = 0.0036;  // metres from one hair, or rather lock, to the next
// Where a spot of the skin is at `h` of the hair's length: straight out at
// first, then more and more the way it is combed. Wet hair lies flat.
vec3 furAt(vec3 w, vec3 n, vec3 comb, float h, float len, float worn) {
  float wet = worn < 0.0 ? fract(-worn) : 0.0, lies = mix(0.75, 1.5, wet);
  vec3 along = comb - n * dot(comb, n);
  // Nothing goes far on a breeze that is a finger long.
  along += 0.18 * vec3(sin(s.eye.w * 2.1 + w.y * 9.0), 0.0, cos(s.eye.w * 1.7 + w.y * 7.0)) * min(length(s.wind.xy), 2.0);
  return w + (n * h * (1.0 - 0.35 * h * lies) * mix(1.0, 0.45, wet) + along * h * h * lies) * len;
}
