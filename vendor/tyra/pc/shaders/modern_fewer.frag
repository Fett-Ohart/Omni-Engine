#version 450
// The depth of one dot in every four by four: for modern_corner.frag, which
// looks at spots far from each other. In the full picture nearly each of those
// has to be fetched from the card's slow memory; this one fits its fast one.
layout(set = 0, binding = 0) uniform sampler2D uDepth;
layout(push_constant) uniform P { vec4 size; } p;  // drawn w h, image w h
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
void main() {
  outColor = vec4(texelFetch(uDepth, min(ivec2(gl_FragCoord.xy) * 4 + 2, ivec2(p.size.xy) - 1), 0).r, 0.0, 0.0, 1.0);
}
