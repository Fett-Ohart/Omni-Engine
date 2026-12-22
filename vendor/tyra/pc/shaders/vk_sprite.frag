#version 450
layout(location = 0) in vec2 vUV;
layout(push_constant) uniform P { vec4 screen; vec4 color; } p;
layout(set = 1, binding = 0) uniform sampler2D uTex;
layout(location = 0) out vec4 outColor;
void main() {
  vec4 t = texture(uTex, vUV);
  outColor = vec4(t.rgb * p.color.rgb * 2.0, t.a * p.color.a * 2.0);
}
