#version 450
// At half size, from the depth: how shut in a place is (red), and how much sky
// lies between it and the sun on the picture (green), and how near it is (blue).
// Speckled, to be smoothed by modern_soften.frag.
layout(set = 0, binding = 0) uniform sampler2D uDepth;
layout(set = 2, binding = 0) uniform sampler2D uFew;  // modern_fewer.frag
layout(push_constant) uniform P {
  vec4 size;  // drawn w h, image w h
  vec4 lens;  // tan of half the view, across and up; near edge; shade in corners 0..1
  vec4 sun;   // where it is on the picture, 0..1; its strength; how much air catches light
  vec4 few;   // further off than so many dots, look in uFew; its w h
} p;
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
float depth(vec2 uv) { return textureLod(uDepth, clamp(uv * p.size.xy, vec2(0.5), p.size.xy - 0.5) / p.size.zw, 0.0).r; }
vec3 place(vec2 uv, float d) {
  float z = p.lens.z / max(d, 1e-7);
  return vec3((uv.x * 2.0 - 1.0) * p.lens.x * z, (1.0 - uv.y * 2.0) * p.lens.y * z, -z);
}
void main() {
  vec2 px = 1.0 / p.size.xy;
  float d = depth(vUV);
  // One of sixteen turns, the same in every 4x4 square.
  vec2 cell = mod(floor(gl_FragCoord.xy), 4.0);
  float turn = fract((cell.x * 4.0 + cell.y) * 0.4375 + cell.y * 0.1875);
  float rays = 0.0;
  if (p.sun.z > 0.0) {
    vec2 to = p.sun.xy - vUV;
    to *= min(1.0, 0.55 / max(length(to), 1e-4));
    float sum = 0.0;
    for (int i = 0; i < 14; i++) {
      float t = (float(i) + turn) / 14.0;
      vec2 at = vUV + to * t;
      float in_ = step(0.0, min(min(at.x, at.y), min(1.0 - at.x, 1.0 - at.y)));
      sum += step(depth(at), 1e-5) * in_ * (1.0 - t * 0.5);
    }
    float near = 1.0 - smoothstep(0.0, 0.95, distance(p.sun.xy, vUV));
    rays = sum / 10.5 * near * near * p.sun.z;
  }
  if (d < 1e-5 || p.lens.w <= 0.0) {  // sky, or nobody will show it
    outColor = vec4(1.0, rays, d, 1.0);
    return;
  }
  vec3 at = place(vUV, d);
  // The surface's way, from whichever neighbours lie on it too.
  float dl = depth(vUV - vec2(px.x, 0)), dr = depth(vUV + vec2(px.x, 0)), du = depth(vUV - vec2(0, px.y)), dd = depth(vUV + vec2(0, px.y));
  vec3 a = abs(dl - d) < abs(dr - d) ? at - place(vUV - vec2(px.x, 0), dl) : place(vUV + vec2(px.x, 0), dr) - at;
  vec3 b = abs(du - d) < abs(dd - d) ? place(vUV - vec2(0, px.y), du) - at : at - place(vUV + vec2(0, px.y), dd);
  vec3 n = normalize(cross(a, b));
  float z = -at.z, reach = clamp(0.40 + z * 0.018, 0.4, 3.5);
  float wide = min(reach / (z * p.lens.y) * 0.5, 0.16);  // in picture heights
  float shut = 0.0;
  const int kTaps = 12;
  for (int i = 0; i < kTaps; i++) {
    float r = (float(i) + 0.5) / float(kTaps), w = float(i) * 2.3999632 + turn * 6.2832;
    vec2 uv = vUV + vec2(cos(w) * p.size.y / p.size.x, sin(w)) * r * wide;
    float q;
    if (r * wide * p.size.y > p.few.x) {
      // Its place is that of the dot it was taken from, or flat ground seen
      // from the side would shade itself.
      ivec2 cell = ivec2(clamp(floor(uv * p.size.xy / 4.0), vec2(0.0), p.few.yz - 1.0));
      q = texelFetch(uFew, cell, 0).r;
      uv = (min(vec2(cell) * 4.0 + 2.0, p.size.xy - 1.0) + 0.5) / p.size.xy;
    } else {
      q = depth(uv);
    }
    if (q < 1e-5) continue;
    vec3 v = place(uv, q) - at;
    float far = dot(v, v), up = dot(v, n);
    float in_ = max(1.0 - far / (reach * reach), 0.0);
    shut += in_ * in_ * max(up - 0.012 * z * 0.25 - 0.012, 0.0) / (sqrt(far) + 0.02);
  }
  outColor = vec4(clamp(1.0 - shut * 2.6 / float(kTaps), 0.0, 1.0), rays, d, 1.0);
}
