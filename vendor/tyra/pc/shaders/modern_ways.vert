#version 450
#extension GL_GOOGLE_include_directive : require
// Which way each spot of a moving body went since the last picture, for
// modern_steady.frag. The same place as in modern_mesh.vert, twice.
#define OWN_PUSH
#include "modern_common.glsl"
#include "modern_fur.glsl"
layout(push_constant) uniform Q {
  int skin, was;  // its joints now and then
  vec2 shift;     // this picture's shift, taken off again
  vec4 rows[3];   // where it stood then
  mat4 view;      // and what was seen of that
} q;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 3) in vec4 aColor;
layout(location = 4) in uvec4 aJoints;
layout(location = 5) in vec4 aWeights;
layout(location = 6) in vec4 iRow0;
layout(location = 7) in vec4 iRow1;
layout(location = 8) in vec4 iRow2;
layout(location = 9) in vec4 iTint;  // r below 0: hair, that many metres long; g: how the air goes up, + 10, below 0 without Surface::fine; ba: and sideways
layout(location = 0) out vec4 vNow;
layout(location = 1) out vec4 vThen;
mat4 turned(int from) {
  return skins.joint[from + aJoints.x] * aWeights.x + skins.joint[from + aJoints.y] * aWeights.y +
          skins.joint[from + aJoints.z] * aWeights.z + skins.joint[from + aJoints.w] * aWeights.w;
}
void main() {
  mat4 a = turned(q.skin);
  vec4 now = a * vec4(aPos, 1.0), then_ = turned(q.was) * vec4(aPos, 1.0);
  vec3 w = vec3(dot(iRow0, now), dot(iRow1, now), dot(iRow2, now)), before = vec3(dot(q.rows[0], then_), dot(q.rows[1], then_), dot(q.rows[2], then_));
  if (iTint.r < 0.0) {  // its tips went the way the skin did
    vec3 n = mat3(a) * aNormal, comb = mat3(a) * (iTint.g > 0.0 ? combed(aColor) : vec3(0.0, -0.6, -0.8));
    vec3 off = furAt(w, normalize(vec3(dot(iRow0.xyz, n), dot(iRow1.xyz, n), dot(iRow2.xyz, n))), normalize(vec3(dot(iRow0.xyz, comb), dot(iRow1.xyz, comb), dot(iRow2.xyz, comb))), 1.0, -iTint.r * aColor.a, 0.0, iTint.g > 0.0, vec3(iRow0.w, iRow1.w, iRow2.w), vec4(iTint.b, abs(iTint.g) - 10.0, iTint.a, 0.0)) - w;
    w += off, before += off;
  }
  gl_Position = s.viewProj * vec4(w, 1.0);
  vNow = gl_Position;
  vNow.xy -= q.shift * vNow.w;
  vThen = q.view * vec4(before, 1.0);
}
