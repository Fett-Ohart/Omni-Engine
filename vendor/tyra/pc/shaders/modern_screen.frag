#version 450
layout(set = 0, binding = 0) uniform sampler2D uLetters;
layout(location = 0) in vec2 vUv;
layout(location = 1) in vec4 vColor;
layout(location = 0) out vec4 outColor;
void main() {
  float ink = textureLod(uLetters, max(vUv, 0.0), 0.0).a;
  outColor = vec4(vColor.rgb, vColor.a * (vUv.x < 0.0 ? 1.0 : ink));
}
