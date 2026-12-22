#version 450
// The GS's pixel work: modulate (128 = unchanged), alpha test, fog. Same as
// kFragment in src/pc_platform.cpp.
layout(location = 0) in vec4 vColor;
layout(location = 1) in vec3 vUV;
layout(location = 2) in float vFog;
layout(set = 0, binding = 0, std140) uniform Bag {
  mat4 model;
  mat4 viewProj;
  vec4 scale;
  vec4 singleColor;
  vec4 lightDirs[3];
  vec4 lightCols[4];
  vec4 envRight;
  vec4 envUp;
  vec4 spot[15];
  vec4 fog;
  vec4 fogColor;
  ivec4 flags;
  ivec4 flags2;
} u;
layout(set = 1, binding = 0) uniform sampler2D uTex;
layout(location = 0) out vec4 outColor;
void main() {
  if (u.flags2.x == 1) {
    vec4 t = texture(uTex, vUV.xy / vUV.z);
    outColor = vec4(clamp(t.rgb * vColor.rgb / 128.0, 0.0, 1.0),
                    clamp(t.a * vColor.a / 128.0, 0.0, 1.0));
  } else {
    outColor = vec4(vColor.rgb / 255.0, clamp(vColor.a / 128.0, 0.0, 1.0));
  }
  if (u.flags2.y == 1 && outColor.a < 1.0 / 128.0) discard;
  outColor.rgb = mix(u.fogColor.rgb, outColor.rgb, vFog);
}
