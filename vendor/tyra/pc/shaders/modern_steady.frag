#version 450
#extension GL_GOOGLE_include_directive : require
// Scaling up over time (Scene::steady): each picture is drawn from a slightly
// other spot, and what the ones before it saw is carried along to where it is
// now. A few small pictures together so hold as much as a large one.
layout(set = 0, binding = 0) uniform sampler2D uSmall;  // in the top left corner of its image
layout(set = 1, binding = 0) uniform sampler2D uLast;   // what came of it last time, full size
layout(set = 1, binding = 1) uniform sampler2D uDepth;
layout(set = 2, binding = 2) uniform sampler2D uWays;  // of bodies that move by themselves
layout(push_constant) uniform P {
  vec4 size;    // small w h, output w h
  mat4 before;  // from a place on this picture to the one on the last
  vec4 shift;   // this picture's shift in small dots; 1 = there is a last picture
} p;
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

vec3 split(vec3 c) { return vec3(dot(c, vec3(0.25, 0.5, 0.25)), 0.5 * (c.r - c.b), dot(c, vec3(-0.25, 0.5, -0.25))); }
vec3 joined(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }

// Sharper than the card's own: Catmull and Rom's curve through 16 dots.
vec3 last(vec2 uv) {
  vec2 full = p.size.zw, at = uv * full, mid = floor(at - 0.5) + 0.5, f = at - mid;
  vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
  vec2 w12 = w1 + w2, a = (mid - 1.0) / full, b = (mid + w2 / w12) / full, c = (mid + 2.0) / full;
  vec4 sum = vec4(textureLod(uLast, b, 0.0).rgb, 1.0) * w12.x * w12.y;
  sum += vec4(textureLod(uLast, vec2(a.x, b.y), 0.0).rgb, 1.0) * w0.x * w12.y;
  sum += vec4(textureLod(uLast, vec2(c.x, b.y), 0.0).rgb, 1.0) * w3.x * w12.y;
  sum += vec4(textureLod(uLast, vec2(b.x, a.y), 0.0).rgb, 1.0) * w12.x * w0.y;
  sum += vec4(textureLod(uLast, vec2(b.x, c.y), 0.0).rgb, 1.0) * w12.x * w3.y;
  return max(sum.rgb / sum.w, vec3(0.0));
}

void main() {
  vec2 uv = gl_FragCoord.xy / p.size.zw, at = uv * p.size.xy + p.shift.xy;
  ivec2 mid = ivec2(floor(at)), end = ivec2(p.size.xy) - 1;
  // How sharp the new picture's dots are laid out: as wide as the output's
  // while there is a past to fill the gaps, wider without one.
  float ratio = p.size.z / p.size.x;
  vec3 sum = vec3(0.0), wide = vec3(0.0), mean = vec3(0.0), square = vec3(0.0), lo = vec3(1e9), hi = vec3(-1e9);
  float all = 0.0, allWide = 0.0, best = 0.0, near = 0.0, loose = 0.0;  // loose: smoke and sparks
  ivec2 nearest = mid;
  for (int j = -1; j <= 1; j++)
    for (int i = -1; i <= 1; i++) {
      ivec2 q = clamp(mid + ivec2(i, j), ivec2(0), end);
      vec4 dot4 = texelFetch(uSmall, q, 0);
      vec3 c = split(dot4.rgb);
      loose = max(loose, dot4.a);
      vec2 off = vec2(q) + 0.5 - at;
      float d = dot(off, off), w = exp(-d * ratio * ratio * 1.6), v = exp(-d * 2.0);
      sum += c * w, all += w, wide += c * v, allWide += v, best = max(best, w);
      mean += c, square += c * c, lo = min(lo, c), hi = max(hi, c);
      // The nearest of them says how it moves, or edges tear.
      float depth = texelFetch(uDepth, q, 0).r;
      if (depth > near) near = depth, nearest = q;
    }
  wide /= allWide;
  vec4 was = p.before * vec4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, near, 1.0);
  vec2 from = was.w > 0.0 ? vec2(was.x / was.w * 0.5 + 0.5, 0.5 - was.y / was.w * 0.5) : vec2(-1.0);
  vec3 own = texelFetch(uWays, clamp(nearest, ivec2(0), end), 0).xyz;
  if (own.z > 0.5) from = uv + own.xy;
  if (p.shift.z < 0.5 || any(lessThan(from, vec2(0.0))) || any(greaterThan(from, vec2(1.0)))) {
    outColor = vec4(joined(wide), near);
    return;
  }
  mean /= 9.0;
  vec3 spread = sqrt(max(square / 9.0 - mean * mean, vec3(0.0)));
  vec3 past = split(last(from));
  // What the present can't have looked like is not carried on.
  vec3 low = max(lo, mean - spread * 1.4), high = min(hi, mean + spread * 1.4);
  low = min(low, wide), high = max(high, wide);
  vec3 kept = clamp(past, low, high);
  float gone = clamp(length(kept - past) * 6.0, 0.0, 1.0);
  float way = length((from - uv) * p.size.zw);
  // A dot that fell right here counts for more than one from half a dot away.
  float now = mix(0.03, 0.16, best) + 0.04 * min(way * 0.1, 1.0);
  vec3 fresh = mix(wide, sum / max(all, 1e-5), smoothstep(0.02, 0.4, all));
  // Where the past was wrong the present takes over, soft as it is.
  // Something nearer stood there: this place has only just come out from behind.
  float then_ = own.z > 0.5 ? near : was.z / was.w;
  float bare = smoothstep(1.15, 1.4, textureLod(uLast, from, 0.0).a / max(then_, 1e-6)) * step(1e-6, then_);
  gone = max(max(gone, loose), bare);
  now = mix(now, 0.5 + 0.5 * bare, gone), fresh = mix(fresh, wide, gone);
  outColor = vec4(max(joined(mix(kept, fresh, now)), vec3(0.0)), near);  // and how near it is, for the next one
}
