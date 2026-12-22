#version 450
layout(set = 0, binding = 0) uniform sampler2D uLetters;
layout(location = 0) in vec2 vUv;
layout(location = 1) in vec4 vColor;
layout(location = 0) out vec4 outColor;
void main() {
  if (vUv.x > 1.5) {  // a picture: 2 + u, or 4 + u with every dot a sharp square
    ivec2 size = textureSize(uLetters, 0);
    vec2 at = vec2(vUv.x - (vUv.x > 3.5 ? 4.0 : 2.0), vUv.y);
    outColor = vColor * (vUv.x > 3.5 ? texelFetch(uLetters, clamp(ivec2(at * vec2(size)), ivec2(0), size - 1), 0) : texture(uLetters, at));
    return;
  }
  float ink = textureLod(uLetters, max(vUv, 0.0), 0.0).a;
  outColor = vec4(vColor.rgb, vColor.a * (vUv.x < 0.0 ? 1.0 : ink));
}
