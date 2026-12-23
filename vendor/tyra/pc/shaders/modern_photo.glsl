// Land made of photographs (Surface::photographed): grass (uTex), rock
// (uNormal), earth (uRough) and gravel (uGlow). Alpha says how high a dot
// stands, so where two meet, stones look out of the grass and earth fills the
// gaps, instead of one fading into the other.
vec4 photo(sampler2D from, vec2 at, float away) {
  // Two sizes and two directions, in patches, so that the eye finds no pattern.
  float k = smoothstep(0.35, 0.65, noise(at * 0.37 + 3.0));
  vec2 turned = mat2(0.80, 0.60, -0.60, 0.80) * at * 0.71 + 0.37;
  vec4 c = k <= 0.0 ? texture(from, at) : k >= 1.0 ? texture(from, turned) : mix(texture(from, at), texture(from, turned), k);
  if (away <= 0.0) return c;
  // Far off its fine dots are gone: the same picture, larger, keeps it alive.
  vec4 wide = texture(from, turned * 0.13);
  float mean = max(dot(textureLod(from, vec2(0.5), 20.0).rgb, vec3(0.333)), 0.05);
  return vec4(mix(c.rgb, c.rgb * dot(wide.rgb, vec3(0.333)) / mean, away * 0.8), mix(c.a, wide.a, away));
}
// Snow that lies there all year: soft drifts over whatever is below, whose
// bumps it covers. `land` = the way the land faces without them.
vec3 snowed(vec3 w, vec3 c, inout vec3 n, vec3 land, float lies, float away) {
  if (lies <= 0.0) return c;
  float drift = patchy(w.xz * 0.09), soft = noise(w.xz * vec2(1.3, 0.8)), grain = noise(w.xz * 31.0);
  n = normalize(mix(n, land, lies));
  if (away < 1.0) {  // ripples from the wind
    vec2 at = w.xz * vec2(1.3, 0.8);
    vec2 up = vec2(noise(at + vec2(0.15, 0.0)), noise(at + vec2(0.0, 0.15))) - soft;
    n = normalize(n - vec3(up.x, 0.0, up.y) * 0.55 * lies * (1.0 - away));
  }
  return mix(c, kSnow * (0.84 + 0.14 * drift + 0.08 * (soft - 0.5) + 0.07 * (grain - 0.5) * (1.0 - away)), lies);
}
vec3 photoLand(vec3 w, inout vec3 n, vec3 paint_, inout Stuff m) {
  vec3 land = n;
  float dist = distance(w, s.eye.xyz), away = smoothstep(18.0, 90.0, dist);
  float mid = patchy(w.xz * 0.21), small = patchy(w.xz * 1.1), big = patchy(w.xz * 0.028);
  // How much of each: grass, rock, earth, gravel.
  bool zoned = p.more.z < 0.0;  // Surface::zoned: the corners know better
  float over = zoned ? vUV.x : w.y - s.sunDir.w;
  vec3 green = grassTint(w.xz);
  if (zoned) green *= vHair / max(NATURAL.yzw, vec3(0.05));
  float steep = smoothstep(0.84, 0.70, n.y + (small - 0.5) * 0.16 + (mid - 0.5) * 0.10);
  vec4 part;
  part.y = max(steep, smoothstep(0.30, 0.70, paint_.g + (mid - 0.5) * 0.5));
  part.w = smoothstep(0.75, 0.15, over + (mid - 0.5) * 0.9) * (1.0 - steep);
  float bare = max(paint_.r, paint_.b);
  part.z = smoothstep(0.34, 0.66, bare + (mid - 0.5) * 0.55 + (small - 0.5) * 0.30);
  part.z *= (1.0 - part.w) * (1.0 - part.y);
  part.x = max(1.0 - part.y - part.z - part.w, 0.0);
  vec4 grass = vec4(0.0), rock = grass, earth = grass, gravel = grass;
  if (part.x > 0.004) {
    grass = photo(uTex, w.xz * 0.42, away);
    // The blades standing on it have the colour of the meadow, so it has some of it too.
    vec3 blades = green;
    grass.rgb = mix(grass.rgb, blades * dot(grass.rgb, vec3(0.3, 0.6, 0.1)) / 0.36, 0.55 + 0.25 * away) * mix(0.86, 1.12, big);
  }
  if (part.y > 0.004) {
    vec3 k = pow(abs(n), vec3(6.0));
    k /= k.x + k.y + k.z;
    vec3 q = vec3(w.x, -w.y, w.z) * 0.24;
    if (k.x > 0.03) rock += photo(uNormal, q.zy, away) * k.x;
    if (k.z > 0.03) rock += photo(uNormal, q.xy, away) * k.z;
    if (k.y > 0.03) rock += photo(uNormal, q.xz, away) * k.y;
    // So far off that one would see it repeat, only its colour is left.
    if (dist > 400.0) rock = mix(rock, textureLod(uNormal, vec2(0.5), 20.0), smoothstep(400.0, 1400.0, dist) * 0.85);
    // Beds of paler and darker stone, and moss where it lies flat or damp.
    rock.rgb *= mix(vec3(0.80, 0.80, 0.82), vec3(1.14, 1.10, 1.03), noise(vec2(w.y * 0.22 + mid, big * 3.0)));
    float moss = smoothstep(0.66, 0.90, n.y + (rock.a - 0.5) * 0.30 + (mid - 0.5) * 0.35);
    rock.rgb = mix(rock.rgb, green * (0.45 + 0.7 * rock.a), moss * 0.75);
  }
  if (part.z > 0.004) {
    earth = photo(uRough, w.xz * 0.46, away);
    earth.rgb *= mix(vec3(1.0), vec3(0.78, 0.74, 0.70), smoothstep(0.55, 0.30, mid));
  }
  if (part.w > 0.004) {
    gravel = photo(uGlow, w.xz * 0.55, away);
    // Sand between the stones, more of it away from the water.
    vec3 sand = mix(vec3(0.56, 0.49, 0.39), s.sand.rgb, s.sand.w * 0.6) * (0.85 + 0.3 * small);
    gravel.rgb = mix(gravel.rgb, sand, smoothstep(0.55, 0.30, gravel.a + (mid - 0.5) * 0.9) * 0.85);
  }
  // Whoever stands higher wins.
  vec4 high = part * 1.0 + vec4(grass.a, rock.a, earth.a, gravel.a) * 0.45 * step(vec4(0.004), part);
  float top = max(max(high.x, high.y), max(high.z, high.w)) - 0.18;
  vec4 much = max(high - top, 0.0) * step(vec4(0.004), part);
  much /= max(dot(much, vec4(1.0)), 1e-4);
  vec3 c = grass.rgb * much.x + rock.rgb * much.y + earth.rgb * much.z + gravel.rgb * much.w;
  float stands = dot(vec4(grass.a * 0.05, rock.a * 0.16, earth.a * 0.05, gravel.a * 0.05), much);
  // The bumps, from how that height changes across the screen.
  if (away < 1.0) {
    vec3 dx = dFdxFine(w), dy = dFdyFine(w), a = cross(dy, n), b = cross(n, dx);
    float det = dot(dx, a);
    vec3 slope = sign(det) * (dFdxFine(stands) * a + dFdyFine(stands) * b);
    vec3 bent = abs(det) * n - slope * (1.0 - away);
    if (dot(bent, bent) > 1e-20) {
      bent = normalize(bent);
      // Never more than some 50 degrees: at a rim of two photographs it would tear.
      n = normalize(mix(n, bent, smoothstep(0.1, 0.65, dot(bent, n))));
    }
  }
  // Hollows get less of the sky.
  c *= mix(0.62, 1.08, smoothstep(0.1, 0.75, dot(vec4(grass.a, rock.a, earth.a, gravel.a), much)));
  // Snow on the heights: it stays off what is steep, and reaches down in gullies.
  if (p.more.z > 0.0) {
    float lies = smoothstep(0.0, 1.0, (w.y - p.more.z) / (0.55 * p.more.z) + (patchy(w.xz * 0.013) - 0.5) * 1.1) * smoothstep(0.56, 0.72, land.y + (noise(w.xz * 0.05) - 0.5) * 0.16);
    c = snowed(w, c, n, land, lies, away);
  }
  if (zoned && vUV.y > 0.0) {
    float lies = smoothstep(0.25, 0.75, vUV.y + (patchy(w.xz * 0.05) - 0.5) * 0.5 * (1.0 - abs(vUV.y * 2.0 - 1.0))) * smoothstep(0.50, 0.70, land.y + (noise(w.xz * 0.05) - 0.5) * 0.16);
    c = snowed(w, c, n, land, lies, away);
  }
  // Wet where the water reaches, dark and shining.
  float wet = smoothstep(0.30, 0.02, over + (small - 0.5) * 0.20);
  c *= mix(1.0, 0.52, wet);
  m.rough = mix(1.0, 0.42, wet * step(0.0, over));
  return linear(c) * underfoot(w);
}
