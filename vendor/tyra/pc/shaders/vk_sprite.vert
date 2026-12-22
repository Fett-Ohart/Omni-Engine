#version 450
layout(location = 0) in vec4 aPosUV;
layout(push_constant) uniform P { vec4 screen; vec4 color; } p;
layout(location = 0) out vec2 vUV;
void main() {
  gl_Position = vec4(aPosUV.x / p.screen.x * 2.0 - 1.0,
                     1.0 - aPosUV.y / p.screen.y * 2.0, 0.5, 1.0);
  vUV = aPosUV.zw;
}
