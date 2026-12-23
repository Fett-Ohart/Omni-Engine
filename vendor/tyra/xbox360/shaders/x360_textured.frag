#version 450
// The GS's modulate: 128 (here 1) = the texel unchanged, alpha 128 = opaque.
// The 360 has no alpha test: uCut is the least alpha that is drawn.
layout(location = 0) in vec4 vColor;
layout(location = 1) in vec4 vUV;
layout(location = 2) in vec4 vFog;
layout(location = 0) out vec4 oColor;
layout(set = 0, binding = 0) uniform sampler2D uTex;
layout(push_constant) uniform Push { vec4 cut; } u;

void main() {
  vec4 c = clamp(texture(uTex, vUV.xy / vUV.z) * vColor, 0.0, 1.0);
  if (c.w < u.cut.x) discard;
  oColor = vec4(mix(vFog.xyz, c.xyz, vFog.w), c.w);
}
