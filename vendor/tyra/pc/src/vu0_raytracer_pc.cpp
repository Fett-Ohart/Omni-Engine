/*
# TyraX PC target - stands in for src/renderer/rt/vu0_raytracer.cpp
# (docs/pc-target.md). The VU0 ray tracer is a PS2 microprogram; on PC the
# mirror it feeds is not traced yet, so trace() paints the sky gradient.
# Licensed under Apache License 2.0
*/

#include <cstring>

#include "renderer/rt/vu0_raytracer.hpp"

namespace Tyra {

void Vu0Raytracer::init() { uploaded = true; }
void Vu0Raytracer::setEye(const Vec4& e) {
  eye[0] = e.x;
  eye[1] = e.y;
  eye[2] = e.z;
}
void Vu0Raytracer::setLight(const Vec4& d) {
  light[0] = d.x;
  light[1] = d.y;
  light[2] = d.z;
}
void Vu0Raytracer::setSky(const Color& top, const Color& bottom) {
  skyTop[0] = top.r;
  skyTop[1] = top.g;
  skyTop[2] = top.b;
  skyBot[0] = bottom.r;
  skyBot[1] = bottom.g;
  skyBot[2] = bottom.b;
}
void Vu0Raytracer::setSpheres(const Vu0RtSphere*, int count) {
  sphereCount = count;
}
void Vu0Raytracer::setBoxes(const Vu0RtBox*, int count) { boxCount = count; }
void Vu0Raytracer::setTriangles(int, const Vu0RtTriangle*, int,
                                const Texture*, const Color&) {}
void Vu0Raytracer::trace(const Vec4&, const Vec4&, const Vec4&, u32* out,
                         int size) {
  for (int y = 0; y < size; y++) {
    const float t = size > 1 ? (float)y / (float)(size - 1) : 0.0F;
    // Bytes in the texture's order (R, G, B, A), whichever end the console
    // keeps first in a number.
    u8 c[4] = {0, 0, 0, 0x80};
    for (int k = 0; k < 3; k++) {
      const u32 v = (u32)(skyTop[k] + (skyBot[k] - skyTop[k]) * t);
      c[k] = (u8)(v > 255 ? 255 : v);
    }
    for (int x = 0; x < size; x++) std::memcpy(&out[y * size + x], c, 4);
  }
}
void Vu0Raytracer::kickRowAndWait() {}
u32 Vu0Raytracer::resolveTexel(s32, s32, s32, s32) { return 0x80808080u; }

}  // namespace Tyra
