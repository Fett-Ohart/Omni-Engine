#version 450
#extension GL_GOOGLE_include_directive : require
#include "modern_common.glsl"
#include "modern_sea.glsl"
#include "modern_fur.glsl"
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
// Drawn twice with Scene::depthFirst: both times at the very same place.
invariant gl_Position;
layout(location = 0) out vec3 vWorld;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec2 vUV;
layout(location = 3) out vec4 vColor;
layout(location = 5) out vec3 vHair;  // Material::Fur: how far out this layer is (0..1), hairs to a width of the picture, how long they are here (0..1)
layout(location = 4) out vec3 vRest;  // how high up the body, however it stands; how thin it is there; snow on it
// One of the six sides of a lamp's box (src/pc_modern_lamp_shade.hpp).
vec4 lampSide(int which, vec3 w) {
  vec3 d = w - all.lamp[which / 6].at.xyz;
  int side = which % 6, a = side / 2;
  float z = side % 2 == 1 ? -d[a] : d[a];
  return vec4(d[(a + 1) % 3] / kLampEdge, d[(a + 2) % 3] / kLampEdge, z - kLampNear, z);
}
void main() {
  vec4 q = vec4(aPos, 1.0);
  bool fine = p.material == 10 && FINE(p.tint);
  vec3 n = aNormal, comb = fine ? combed(aColor) : vec3(0.0, -0.6, -0.8);
  if (p.skin >= 0) {
    mat4 m = skins.joint[p.skin + aJoints.x] * aWeights.x +
             skins.joint[p.skin + aJoints.y] * aWeights.y +
             skins.joint[p.skin + aJoints.z] * aWeights.z +
             skins.joint[p.skin + aJoints.w] * aWeights.w;
    q = m * q;
    n = mat3(m) * n, comb = mat3(m) * comb;
  }
  vec3 w = vec3(dot(iRow0, q), dot(iRow1, q), dot(iRow2, q));
  bool far = p.material == 2 && aUV.x < 0.0;
  vec3 turned = vec3(0.0);
  if (far) {  // a tree's flat stand-in turns to whoever looks, or to the light
    vec3 foot = vec3(iRow0.w, iRow1.w, iRow2.w), across = vec3(iRow0.x, iRow1.x, iRow2.x), up = vec3(iRow0.y, iRow1.y, iRow2.y);
    vec3 to = p.cascade >= 0 ? s.sunDir.xyz : normalize(s.eye.xyz - foot - up * aPos.y);
    float level = max(length(to.xz), 1e-4), size = length(across);
    vec2 d = to.xz / level;
    vec3 right = vec3(d.y, 0.0, -d.x);
    // Seen from above it leans back some of the way, or it would look squashed.
    vec3 lean = normalize(mix(vec3(0.0, 1.0, 0.0), vec3(-d.x * to.y, level, -d.y * to.y), 0.6));
    w = foot + right * aPos.x * size + lean * aPos.y * length(up);
    vec2 own = vec2(-iRow2.x, iRow0.x) / max(size, 1e-4);  // sine and cosine of its turn
    turned = vec3(fract((atan(d.x, d.y) - atan(own.x, own.y)) / 6.2831853 + 1.0) * 8.0, own);
  }
  if (p.wind > 1e-4) {  // below that it only says: too thin for an outline
    float t = s.eye.w, hard = length(s.wind.xy), gusts = gustHigh(w.xz);
    float amount = p.wind * aPos.y * 0.012;
    w.xz += amount * vec2(sin(t * 1.3 + w.x * 0.15) + 0.5 * sin(t * 3.1 + w.z),
                          cos(t * 1.1 + w.z * 0.17) + 0.5 * sin(t * 2.7 + w.x)) * (0.10 + hard * (0.45 + 0.75 * gusts));
    // The wind holds it over to one side, more with every gust.
    w.xz += amount * s.wind.xy * hard * (0.35 + 1.5 * gusts);
  }
  if (p.material == 3 && seaHere() && seaOut(w.xz) > 0.0) {
    float deep = seaDeep(w.xz);
    w.y += seaHigh(w.xz, deep, seaSteep(w.xz, deep), distance(w.xz, s.eye.xz), 1.0).x;
  }
  vNormal = vec3(dot(iRow0.xyz, n), dot(iRow1.xyz, n), dot(iRow2.xyz, n));
  if (far) vNormal = turned;
  vHair = vec3(0.0);
  if (p.material == 10) {
    // The outermost first: what it covers needn't be coloured.
    float h = 1.0 - float(gl_InstanceIndex) / p.more.y, len = p.more.w * aColor.a;
    w = furAt(w, normalize(vNormal), normalize(vec3(dot(iRow0.xyz, comb), dot(iRow1.xyz, comb), dot(iRow2.xyz, comb))), h, len, p.skin < 0 ? 0.0 : p.more.z, fine, vec3(iRow0.w, iRow1.w, iRow2.w), p.air);
    vHair = vec3(h, max(aColor.r * 4.0, 0.02) / (fine ? kHairThin : kHairWide), aColor.a);
  }
  vWorld = w;
  vUV = aUV;
  vRest = vec3(aPos.y, p.skin >= 0 ? 1.0 - aColor.a : 0.0, 0.0);
  vColor = vec4((p.material == 10 ? vec3(1.0) : aColor.rgb) * iTint.rgb, iTint.a);  // a: see modern_fade.glsl
  if (p.material == 5 && p.more.z < 0.0) vHair = aWeights.rgb * (255.0 / 128.0);  // Surface::zoned
  if (p.skin >= 0 && p.more.z <= -1000.0) {
    // Dirt, joint by joint: four to a matrix, behind those of the skin.
    int from = p.skin + int(-p.more.z) - 1000;
    vec4 dirt = vec4(0.0);
    for (int k = 0; k < 4; k++) dirt += skins.joint[from + int(aJoints[k] >> 2)][aJoints[k] & 3u] * aWeights[k];
    vRest.z = dirt.w;
    // A layer of hair needs vHair for itself, and has no colour of its own.
    if (p.material == 10) vColor.rgb = dirt.xyz;
    else vHair = dirt.xyz;
  }
  gl_Position = p.cascade >= 3 ? lampSide(p.cascade - 3, w) : (p.cascade >= 0 ? s.shadow[p.cascade] : s.viewProj) * vec4(w, 1.0);
}
