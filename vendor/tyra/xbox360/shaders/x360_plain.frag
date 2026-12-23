#version 450
// No texture: the colour as it is (0..255), alpha 128 = opaque.
layout(location = 0) in vec4 vColor;
layout(location = 1) in vec4 vUV;
layout(location = 2) in vec4 vFog;
layout(location = 0) out vec4 oColor;
layout(push_constant) uniform Push { vec4 cut; } u;

void main() {
  float a = clamp(vColor.w, 0.0, 1.0);
  if (a < u.cut.x) discard;
  oColor = vec4(mix(vFog.xyz, vColor.xyz * (128.0 / 255.0), vFog.w), a);
}
