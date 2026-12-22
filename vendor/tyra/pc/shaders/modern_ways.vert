#version 450
#extension GL_GOOGLE_include_directive : require
// Which way each spot of a moving body went since the last picture, for
// modern_steady.frag. The same place as in modern_mesh.vert, twice.
#define OWN_PUSH
#include "modern_common.glsl"
layout(push_constant) uniform Q {
  int skin, was;  // its joints now and then
  vec2 shift;     // this picture's shift, taken off again
  vec4 rows[3];   // where it stood then
  mat4 view;      // and what was seen of that
} q;
layout(location = 0) in vec3 aPos;
layout(location = 4) in uvec4 aJoints;
layout(location = 5) in vec4 aWeights;
layout(location = 6) in vec4 iRow0;
layout(location = 7) in vec4 iRow1;
layout(location = 8) in vec4 iRow2;
layout(location = 0) out vec4 vNow;
layout(location = 1) out vec4 vThen;
vec4 posed(int from) {
  return (skins.joint[from + aJoints.x] * aWeights.x + skins.joint[from + aJoints.y] * aWeights.y +
          skins.joint[from + aJoints.z] * aWeights.z + skins.joint[from + aJoints.w] * aWeights.w) * vec4(aPos, 1.0);
}
void main() {
  vec4 now = posed(q.skin), then_ = posed(q.was);
  gl_Position = s.viewProj * vec4(dot(iRow0, now), dot(iRow1, now), dot(iRow2, now), 1.0);
  vNow = gl_Position;
  vNow.xy -= q.shift * vNow.w;
  vThen = q.view * vec4(dot(q.rows[0], then_), dot(q.rows[1], then_), dot(q.rows[2], then_), 1.0);
}
