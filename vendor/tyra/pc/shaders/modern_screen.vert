#version 450
layout(push_constant) uniform P { vec4 map; } p;  // pixels to the screen: scale xy, offset zw
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUv;
layout(location = 2) in vec4 aColor;
layout(location = 0) out vec2 vUv;
layout(location = 1) out vec4 vColor;
void main() {
  vUv = aUv, vColor = aColor;
  gl_Position = vec4(aPos * p.map.xy + p.map.zw, 0.0, 1.0);
}
