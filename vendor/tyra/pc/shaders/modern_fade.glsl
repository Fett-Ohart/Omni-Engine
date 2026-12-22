// Between two levels of detail both are drawn, each in its own share of the
// dots, so neither appears at once. `part`: 1 = all, 0..1 = that share,
// below 0 = the share the other one leaves out.
void fade(float part) {
  if (part > 0.999) return;
  float at = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
  if (part >= 0.0 ? at >= part : at < 1.0 + part) discard;
}
