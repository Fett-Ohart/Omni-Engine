#version 450
// A picture for the moment between the last one and this one (Scene::between):
// every spot half way along the way it went. No 3D is drawn for it.
layout(set = 0, binding = 0) uniform sampler2D uNow;       // the 3D alone, without what lies on the screen
layout(set = 0, binding = 1) uniform sampler2D uThen;      // and that of the last picture
layout(set = 0, binding = 2) uniform sampler2D uShown;     // this picture as it will be shown
layout(set = 0, binding = 3) uniform sampler2D uDepth;     // 1 = at the eye, 0 = far off
layout(set = 0, binding = 4) uniform sampler2D uDepthThen;
layout(set = 0, binding = 5) uniform sampler2D uWays;      // of bodies that move by themselves
layout(push_constant) uniform P {
  mat4 before;  // from a place on this picture to the one on the last
  vec4 used;    // how much of the depth's images this picture took, and the last
} p;
layout(location = 0) out vec4 outColor;

float deep(vec2 uv) { return texelFetch(uDepth, ivec2(clamp(uv, vec2(0.0), vec2(0.9999)) * p.used.xy), 0).r; }
float deepThen(vec2 uv) { return texelFetch(uDepthThen, ivec2(clamp(uv, vec2(0.0), vec2(0.9999)) * p.used.zw), 0).r; }

// From uv and depth to where that was (xy) and how near (z).
vec3 carried(mat4 m, vec2 uv, float depth) {
  vec4 at = m * vec4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, depth, 1.0);
  if (at.w <= 0.0) return vec3(uv, depth);
  return vec3(at.x / at.w * 0.5 + 0.5, 0.5 - at.y / at.w * 0.5, at.z / at.w);
}
// How wide a drawn outline is (modern_tone.frag), as a part of the picture's
// height: one dot of the 3D, or more than that where there are many.
float inked() { return max(1.0 / 720.0, 1.0 / p.used.y); }
// Which way the spot at uv of this picture lies on the last one. An outline is
// drawn just beside what it belongs to, so the nearest thing round it says.
vec3 way(vec2 uv, out float depth) {
  vec2 at = uv, one = 1.0 / vec2(textureSize(uNow, 0));
  one *= inked() / one.y * 1.25;  // and its soft rim, which is wider where the outline is
  depth = deep(uv);
  for (int k = 0; k < 4; k++) {
    vec2 q = uv + one * (k < 2 ? vec2(k * 2 - 1, 0) : vec2(0, k * 2 - 5));
    float d = deep(q);
    if (d > depth * 1.05) depth = d, at = q;
  }
  vec3 own = texelFetch(uWays, ivec2(clamp(at, vec2(0.0), vec2(0.9999)) * p.used.xy), 0).xyz;
  if (own.z > 0.5) return vec3(own.xy, depth);
  vec3 was = carried(p.before, uv, depth);
  return vec3(was.xy - uv, was.z);
}
bool inside(vec2 uv) { return all(greaterThanEqual(uv, vec2(0.0))) && all(lessThanEqual(uv, vec2(1.0))); }

void main() {
  vec2 full = vec2(textureSize(uShown, 0)), dot1 = 1.0 / full, uv = gl_FragCoord.xy * dot1;
  ivec2 here = ivec2(gl_FragCoord.xy);
  vec3 shown = texelFetch(uShown, here, 0).rgb, now = texelFetch(uNow, here, 0).rgb;
  // Words and pictures on the screen stay where they are.
  if (any(greaterThan(abs(shown - now), vec3(0.006)))) {
    outColor = vec4(shown, 1.0);
    return;
  }
  // Which spot of this picture passed here half way? Ways are tried from here
  // and round about, for what moved in front may lie to the side; the nearest
  // thing whose way really leads through here is what one sees.
  const vec2 ring[9] = vec2[](vec2(0), vec2(1, 0), vec2(-1, 0), vec2(0, 1), vec2(0, -1), vec2(0.7, 0.7), vec2(-0.7, 0.7), vec2(0.7, -0.7), vec2(-0.7, -0.7));
  float best = -1.0, far = 2.0, was = 0.0, d, reach = 0.0;
  float near = max(full.y / 1080.0, 1.0);  // so many dots off is still right
  vec2 at = uv, went = vec2(0.0), farWay = vec2(0.0), first = way(uv, d).xy;
  for (int k = 0; k < 9; k++) {
    vec3 w = k == 0 ? vec3(first, 0.0) : way(uv + ring[k] * reach * dot1, d);
    if (d < far) far = d, farWay = w.xy;
    if (k > 0 && best > 0.0 && dot((w.xy - went) * full, (w.xy - went) * full) < 0.25) continue;  // goes the same way
    vec2 x = uv - w.xy * 0.5;
    w = way(x, d), x = uv - w.xy * 0.5;
    w = way(x, d);
    vec2 off = (x + w.xy * 0.5 - uv) * full;
    if (dot(off, off) < near * near && d > best) best = d, at = x, went = w.xy, was = w.z;
    // Round about, by as much as things move here.
    if (k == 0) reach = clamp(length(first) * full.x * 0.6, 3.0, 32.0 * max(full.y / 720.0, 1.0));
  }
  if (best < 0.0) {
    // Hidden behind something by now: only the last picture still saw it.
    mat4 after = inverse(p.before);
    vec2 y = uv + farWay * 0.5;
    for (int n = 0; n < 3; n++) y = uv + (y - carried(after, y, deepThen(y)).xy) * 0.5;
    outColor = vec4(inside(y) ? textureLod(uThen, y, 0.0).rgb : now, 1.0);
    return;
  }
  vec2 then_ = at + went;
  vec3 a = textureLod(uNow, at, 0.0).rgb, b = textureLod(uThen, then_, 0.0).rgb;
  // The last picture doesn't count where something else stood before it, nor
  // right beside that, where its outline was.
  float hid = 1.0, front = 0.0;
  float beside = max(inked() * full.y * 1.5, 1.7);
  for (int k = 0; k < 9; k++) {
    float z = deepThen(then_ + ring[k] * beside * dot1);
    hid = min(hid, abs(z - was)), front = max(front, z);
  }
  float same = inside(then_) && front < was * 1.25 + 1e-5 ? 1.0 - smoothstep(0.08, 0.20, hid / max(was, 1e-4)) : 0.0;
  if (!inside(at)) same = inside(then_) ? 2.0 : 0.0;
  outColor = vec4(mix(a, b, 0.5 * same), 1.0);
}
