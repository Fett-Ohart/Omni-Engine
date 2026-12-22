/*
# The first thing Omni Engine drew on a PS3: a lit, textured cube
# (docs/ps3-target.md). It uses the RSX layer alone, no engine: when this
# runs and a game does not, the fault is above that layer.
# Licensed under Apache License 2.0
#
# It turns by itself; the left stick turns it by hand, Start ends it.
*/

#include <io/pad.h>
#include <sys/process.h>
#include <sys/systime.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "ps3_gpu.hpp"

SYS_PROCESS_PARAM(1001, 0x100000);

extern "C" {
extern const u8 ps3_bag_lit_vpo[], ps3_textured_fpo[], omni_rgba[];
}

namespace {

// Row-major 4x4, the order the vertex programs take.
struct Matrix {
  float m[16];
};

Matrix operator*(const Matrix& a, const Matrix& b) {
  Matrix r;
  for (int y = 0; y < 4; y++)
    for (int x = 0; x < 4; x++) {
      float s = 0.0F;
      for (int k = 0; k < 4; k++) s += a.m[y * 4 + k] * b.m[k * 4 + x];
      r.m[y * 4 + x] = s;
    }
  return r;
}

Matrix turnX(float a) {
  const float c = cosf(a), s = sinf(a);
  return {{1, 0, 0, 0, 0, c, -s, 0, 0, s, c, 0, 0, 0, 0, 1}};
}

Matrix turnY(float a) {
  const float c = cosf(a), s = sinf(a);
  return {{c, 0, s, 0, 0, 1, 0, 0, -s, 0, c, 0, 0, 0, 0, 1}};
}

struct Vertex {
  float pos[4], normal[4], uv[4];
};

int buildCube(Vertex* out) {
  int n = 0;
  for (int axis = 0; axis < 3; axis++)
    for (int side = -1; side <= 1; side += 2) {
      const int u = (axis + 1) % 3, v = (axis + 2) % 3;
      static const float corner[6][2] = {{-1, -1}, {1, -1}, {1, 1},
                                         {-1, -1}, {1, 1},  {-1, 1}};
      for (const auto& c : corner) {
        Vertex& o = out[n++];
        std::memset(&o, 0, sizeof(o));
        o.pos[axis] = static_cast<float>(side);
        o.pos[u] = c[0];
        o.pos[v] = c[1];
        o.pos[3] = 1.0F;
        o.normal[axis] = static_cast<float>(side);
        o.uv[0] = c[0] * 0.5F + 0.5F;
        o.uv[1] = 0.5F - c[1] * 0.5F;
        o.uv[2] = 1.0F;
      }
    }
  return n;
}

}  // namespace

int main() {
  using namespace TyraPs3;
  std::printf("Omni on PS3: cube\n");
  openScreen();
  ioPadInit(7);

  Program program;
  program.load(ps3_bag_lit_vpo, ps3_textured_fpo);
  const auto* uModel = program.uniform("uModel");
  const auto* uViewProj = program.uniform("uViewProj");
  const auto* uScale = program.uniform("uScale");
  const auto* uFog = program.uniform("uFog");
  const auto* uFogColor = program.uniform("uFogColor");
  const rsxProgramConst* uDirs[3] = {program.uniform("uLightDirs[0]"),
                                     program.uniform("uLightDirs[1]"),
                                     program.uniform("uLightDirs[2]")};
  const rsxProgramConst* uCols[4] = {
      program.uniform("uLightCols[0]"), program.uniform("uLightCols[1]"),
      program.uniform("uLightCols[2]"), program.uniform("uLightCols[3]")};
  std::printf("uniforms: model %d viewproj %d dirs %d cols %d\n",
              uModel != nullptr, uViewProj != nullptr, uDirs[2] != nullptr,
              uCols[3] != nullptr);

  TextureImage logo;
  makeTexture(logo, omni_rgba, 256, 256, true);

  Vertex cube[36];
  const int count = buildCube(cube);

  float spin = 0.6F, tilt = 0.5F;
  u32 frames = 0;
  u64 since = sysGetSystemTime();
  while (running()) {
    padInfo pads;
    padData pad;
    ioPadGetInfo(&pads);
    static float stickX = 0.0F, stickY = 0.0F;
    if (pads.status[0] && ioPadGetData(0, &pad) == 0 && pad.len > 0) {
      if (pad.BTN_START) break;
      stickX = (static_cast<int>(pad.ANA_L_H) - 128) / 128.0F;
      stickY = (static_cast<int>(pad.ANA_L_V) - 128) / 128.0F;
      if (std::fabs(stickX) < 0.15F) stickX = 0.0F;
      if (std::fabs(stickY) < 0.15F) stickY = 0.0F;
    }
    spin += 0.012F + stickX * 0.06F;
    tilt += stickY * 0.06F;

    beginScreen(24, 26, 40);
    auto* g = gpu();
    rsxSetDepthTestEnable(g, GCM_TRUE);
    rsxSetDepthFunc(g, GCM_LEQUAL);
    rsxSetBlendEnable(g, GCM_FALSE);
    rsxSetAlphaTestEnable(g, GCM_FALSE);
    rsxSetStencilTestEnable(g, GCM_FALSE);

    const Matrix model = turnX(tilt) * turnY(spin);
    // Eye 5 units back; the bag programs negate z (Tyra's depth falls away
    // from the eye), so this projection's z row carries the other sign.
    const float f = 1.0F / tanf(0.45F), zn = 0.5F, zf = 50.0F;
    const float a = (zf + zn) / (zf - zn), b = 2.0F * zf * zn / (zf - zn);
    const Matrix viewProj = {{f / screenAspect(), 0, 0, 0,  //
                              0, f, 0, 0,                   //
                              0, 0, a, -5.0F * a + b,       //
                              0, 0, -1, 5.0F}};
    const float scale[4] = {1, 1, 0, 0}, fog[4] = {0, -1, 0, 0},
                fogColor[4] = {0, 0, 0, 0};
    // The rows are the lights' matrix: light 0 up, right and to the front.
    const float dirs[3][4] = {{0.45F, 0, 0, 0}, {0.6F, 0, 0, 0}, {0.65F, 0, 0, 0}};
    const float cols[4][4] = {{112, 106, 96, 0}, {0, 0, 0, 0}, {0, 0, 0, 0},
                              {34, 36, 44, 0}};
    program.use();
    program.set(uModel, model.m);
    program.set(uViewProj, viewProj.m);
    program.set(uScale, scale);
    program.set(uFog, fog);
    program.set(uFogColor, fogColor);
    for (int i = 0; i < 3; i++) program.set(uDirs[i], dirs[i]);
    for (int i = 0; i < 4; i++) program.set(uCols[i], cols[i]);

    u32 offset = 0;
    void* at = stream(count * sizeof(Vertex), &offset);
    std::memcpy(at, cube, count * sizeof(Vertex));
    bindVec4(GCM_VERTEX_ATTRIB_POS, offset, sizeof(Vertex));
    bindVec4(GCM_VERTEX_ATTRIB_NORMAL, offset + 16, sizeof(Vertex));
    bindVec4(GCM_VERTEX_ATTRIB_TEX0, offset + 32, sizeof(Vertex));
    bindTexture(0, logo, false, false);
    rsxInvalidateVertexCache(g);
    rsxDrawVertexArray(g, GCM_TYPE_TRIANGLES, 0, count);
    present();

    if (++frames == 300) {
      const u64 now = sysGetSystemTime();
      std::printf("%d frames a second\n",
                  static_cast<int>(300000000ULL / (now - since)));
      frames = 0;
      since = now;
    }
  }
  finish();
  return 0;
}
