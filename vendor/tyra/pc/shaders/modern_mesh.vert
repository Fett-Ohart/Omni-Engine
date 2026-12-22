#version 450
#extension GL_GOOGLE_include_directive : require
#include "modern_common.glsl"
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aColor;
layout(location = 4) in uvec4 aJoints;
layout(location = 5) in vec4 aWeights;
layout(location = 6) in vec4 iRow0;
layout(location = 7) in vec4 iRow1;
layout(location = 8) in vec4 iRow2;
layout(location = 9) in vec4 iTint;
layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec2 vUV;
layout(location = 3) out vec4 vColor;
void main() {
  vec4 q = vec4(aPos, 1.0);
  vec3 n = aNormal;
  if (p.skin >= 0) {
    mat4 m = skins.joint[p.skin + aJoints.x] * aWeights.x +
             skins.joint[p.skin + aJoints.y] * aWeights.y +
             skins.joint[p.skin + aJoints.z] * aWeights.z +
             skins.joint[p.skin + aJoints.w] * aWeights.w;
    q = m * q;
    n = mat3(m) * n;
  }
  vec3 w = vec3(dot(iRow0, q), dot(iRow1, q), dot(iRow2, q));
  if (p.wind > 0.0) {
    float t = s.eye.w;
    float amount = p.wind * aPos.y * 0.012;
    w.xz += amount * vec2(sin(t * 1.3 + w.x * 0.15) + 0.5 * sin(t * 3.1 + w.z),
                          cos(t * 1.1 + w.z * 0.17) + 0.5 * sin(t * 2.7 + w.x)) * (0.5 + 0.5 * length(s.wind.xy));
    // Hard wind holds it over to one side.
    w.xz += amount * 2.0 * s.wind.xy * max(length(s.wind.xy) - 1.0, 0.0);
  }
  vNormal = vec3(dot(iRow0.xyz, n), dot(iRow1.xyz, n), dot(iRow2.xyz, n));
  vWorld = w;
  vUV = aUV;
  vColor = vec4(aColor.rgb * iTint.rgb, iTint.a);  // a: see modern_fade.glsl
  gl_Position = (p.cascade >= 0 ? s.shadow[p.cascade] : s.viewProj) * vec4(w, 1.0);
}
