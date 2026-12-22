// Between two levels of detail both are drawn, each in its own share of the
// dots, so neither appears at once. `part`: 1 = all, 0..1 = that share,
// below 0 = the share the other one leaves out.
float grain() { return fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715)))); }
void fade(float part) {
  if (part > 0.999) return;
  float at = grain();
  if (part >= 0.0 ? at >= part : at < 1.0 + part) discard;
}
// Leaves between the eye and the player, or right before the eye, thin out so
// that nobody plays a bush (Scene::clearView). A little of them stays.
void clearView(vec3 w) {
  float wide = s.seaMore.w;
  if (wide <= 0.0 || kMirrored || s.around.w < 0.0) return;
  vec3 way = s.player.xyz + vec3(0.0, 1.0, 0.0) - s.eye.xyz, at = w - s.eye.xyz;
  float along = dot(at, way) / max(dot(way, way), 0.01);
  if (along > 1.0) return;
  float beside = length(at - way * along) / (wide * max(along, 0.05));
  float hides = (1.0 - smoothstep(0.8, 1.1, beside)) * (1.0 - smoothstep(0.80, 0.95, along)) * step(0.0, along);
  hides = max(hides, 1.0 - smoothstep(0.5, 1.0, length(at)));
  if (hides > 0.0 && grain() >= 1.0 - 0.94 * hides) discard;
}
