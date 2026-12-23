#version 450
// 2D over the scene: position already in -1..1, colour 1 = the texel as it is.
layout(location = 0) in vec4 aPosUV;
layout(location = 0) out vec4 vColor;
layout(location = 1) out vec2 vUV;
layout(push_constant) uniform Push { vec4 color; vec4 depth; } u;

void main() {
  gl_Position = vec4(aPosUV.xy, u.depth.x, 1.0);
  vColor = u.color;
  vUV = aPosUV.zw;
}
