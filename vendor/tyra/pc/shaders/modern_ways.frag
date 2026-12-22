#version 450
layout(location = 0) in vec4 vNow;
layout(location = 1) in vec4 vThen;
layout(location = 0) out vec4 outWay;
void main() {
  vec2 a = vNow.xy / vNow.w, b = vThen.w > 0.05 ? vThen.xy / vThen.w : a;
  outWay = vec4((b - a) * vec2(0.5, -0.5), 1.0, 1.0);  // z: something moves here
}
