// A card of a few painted leaves; clear between them.
// Or, with Surface::leaf, a photograph: what of it lies behind the point.
bool photographed() { return !SPOTLESS && p.more.w > 0.5; }
vec4 leafPhoto(vec2 uv) {
  vec4 c = textureGrad(uGlow, fract(uv), dFdx(uv), dFdy(uv));
  // Smaller copies of it are clearer on average, and a far crown would thin out.
  c.a *= 1.0 + 0.28 * max(textureQueryLod(uGlow, uv).x, 0.0);
  return c;
}
bool leafHole(vec2 uv) {
  vec2 cell = floor(uv);          // which card: its whole-number part
  if (photographed()) return (SEASON.z > 0.0 && hash(cell + 3.3) < SEASON.z * 1.01) || leafPhoto(uv).a < 0.42;
  vec2 q = fract(uv) * 2.0 - 1.0;
  float a = atan(q.y, q.x) + hash(cell) * 6.28;
  float r = length(q);
  if (SEASON.z > 0.0 && hash(cell + 3.3) < SEASON.z * 1.01) return true;  // fallen
  return r > 0.52 + 0.40 * abs(cos(a * 3.5)) * (0.7 + 0.3 * hash(cell + 7.0));
}

// A flat stand-in for a far tree, see pc_modern_stand.hpp. uv: across the card
// (below 0 marks it) and down; `turned`: which way whoever looks stands, in the
// tree's own directions, as a number of sides, and the tree's own turn.
const float kSides = 8.0;
struct Far { vec4 color; vec3 face; float leaf; };
Far farTree(vec2 uv, vec3 turned) {
  vec2 q = vec2(clamp(-uv.x - 1.0, 0.0, 1.0), clamp(uv.y, 0.0, 1.0)), size = vec2(1.0 / kSides, 0.5);
  vec2 dx = dFdx(q) * size, dy = dFdy(q) * size;
  // Between two sides each has its share of the dots.
  float dots = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy) + 17.0, vec2(0.06711056, 0.00583715))));
  float side = mod(floor(turned.x + dots), kSides);
  vec2 at = (vec2(side, 0.0) + q) * size;
  Far f;
  f.color = textureGrad(uTex, at, dx, dy);
  vec4 k = textureGrad(uNormal, at, dx, dy);
  if (k.a > 0.5 && SEASON.z > 0.0 && hash(floor(q * 26.0) + side * 31.0) < SEASON.z * 1.01) {  // fallen
    at.y += 0.5;
    f.color = textureGrad(uTex, at, dx, dy), k = textureGrad(uNormal, at, dx, dy);
  }
  if (f.color.a < 0.4) discard;
  vec3 n = k.xyz * 2.0 - 1.0;
  f.face = normalize(vec3(n.x * turned.z + n.z * turned.y, n.y, n.z * turned.z - n.x * turned.y) + vec3(0.0, 1e-4, 0.0));
  f.leaf = k.a;
  return f;
}
