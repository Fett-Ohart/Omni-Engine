// A card of a few painted leaves; clear between them.
bool leafHole(vec2 uv) {
  vec2 cell = floor(uv);          // which card: its whole-number part
  vec2 q = fract(uv) * 2.0 - 1.0;
  float a = atan(q.y, q.x) + hash(cell) * 6.28;
  float r = length(q);
  if (s.season.z > 0.0 && hash(cell + 3.3) < s.season.z * 1.01) return true;  // fallen
  return r > 0.52 + 0.40 * abs(cos(a * 3.5)) * (0.7 + 0.3 * hash(cell + 7.0));
}
