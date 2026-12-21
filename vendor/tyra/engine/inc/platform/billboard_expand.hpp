/*
# _____        ____   ___
#   |     \/   ____| |___|
#   |     |   |   \  |   |
#-----------------------------------------------------------------------
# Copyright 2022, tyra - https://github.com/h4570/tyra
# Licensed under Apache License 2.0
# Added by TyraX Omni: billboard bags on the PC and Xbox targets.
*/

#pragma once

// PC and Xbox only (never included by the PS2 build). A StaPipBag with a
// billboard bag carries particle CENTRES, and VU1's billboard programs
// (programs/billboard/stapip_billboard_*_vu1.vclpp) expand each one into a
// camera-facing quad. The PC and Xbox draw paths have no such program, so
// they expand the quads here, the same way, and draw the result as an
// ordinary triangle-list bag:
//
//   axisR = right * m00 + up * m01, axisU = right * m10 + up * m11
//   (m = the particle's weights, in the texture bag's coordinates)
//   c0 = C - axisR - axisU  ST (0,1)     triangles c0 c1 c2 / c0 c2 c3
//   c1 = C + axisR - axisU  ST (1,1)
//   c2 = C + axisR + axisU  ST (1,0)
//   c3 = C - axisR + axisU  ST (0,0)
//
// The axes are added before the bag's model matrix, as VU1 adds them in
// clip space through the same MVP (w = 0, so no translation). A ground cover
// bag (StaPipBillboardBag::grass) runs the grass program's math instead
// (expandGrass).

#include <math.h>

#include <vector>

#include "renderer/3d/pipeline/static/core/bag/stapip_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_billboard_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_color_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_texture_bag.hpp"

namespace Tyra {
namespace Platform {

class BillboardExpander {
 public:
  // Returns the bag to draw: `bag` itself when it is not a billboard bag,
  // otherwise an expanded triangle-list copy that lives until the next call.
  const StaPipBag* expand(const StaPipBag* bag) {
    if (!bag || !bag->billboard || !bag->vertices || bag->count == 0)
      return bag;
    const StaPipBillboardBag& bb = *bag->billboard;
    if (bb.grass) return expandGrass(bag, bb);
    const Vec4* weights = bag->texture ? bag->texture->coordinates : nullptr;
    const Color* many = bag->color ? bag->color->many : nullptr;
    const Color single = bag->color && bag->color->single
                             ? *bag->color->single
                             : Color(128.0F, 128.0F, 128.0F, 128.0F);
    const u32 n = bag->count;
    verts_.resize(static_cast<size_t>(n) * 6);
    sts_.resize(static_cast<size_t>(n) * 6);
    cols_.resize(static_cast<size_t>(n) * 6);
    static const float kS[4] = {0.0F, 1.0F, 1.0F, 0.0F};
    static const float kT[4] = {1.0F, 1.0F, 0.0F, 0.0F};
    static const int kOrder[6] = {0, 1, 2, 0, 2, 3};
    for (u32 i = 0; i < n; i++) {
      const Vec4& c = bag->vertices[i];
      const Vec4 w = weights ? weights[i] : Vec4(0.5F, 0.0F, 0.0F, 0.5F);
      float ar[3], au[3];
      for (int k = 0; k < 3; k++) {
        ar[k] = bb.right.xyzw[k] * w.x + bb.up.xyzw[k] * w.y;
        au[k] = bb.right.xyzw[k] * w.z + bb.up.xyzw[k] * w.w;
      }
      Vec4 corner[4];
      const float sr[4] = {-1.0F, 1.0F, 1.0F, -1.0F};
      const float su[4] = {-1.0F, -1.0F, 1.0F, 1.0F};
      for (int q = 0; q < 4; q++)
        corner[q] = Vec4(c.x + sr[q] * ar[0] + su[q] * au[0],
                         c.y + sr[q] * ar[1] + su[q] * au[1],
                         c.z + sr[q] * ar[2] + su[q] * au[2], 1.0F);
      const Color col = many ? many[i] : single;
      for (int v = 0; v < 6; v++) {
        const int q = kOrder[v];
        const size_t o = static_cast<size_t>(i) * 6 + v;
        verts_[o] = corner[q];
        sts_[o] = Vec4(kS[q], kT[q], 1.0F, 0.0F);
        cols_[o] = col;
      }
    }
    out_ = *bag;
    out_.billboard = nullptr;
    out_.lighting = nullptr;
    out_.stripped = false;
    out_.vertices = verts_.data();
    out_.count = n * 6;
    colorBag_ = bag->color ? *bag->color : StaPipColorBag();
    colorBag_.single = nullptr;
    colorBag_.many = cols_.data();
    out_.color = &colorBag_;
    if (bag->texture) {
      texBag_ = *bag->texture;
      texBag_.coordinates = sts_.data();
      out_.texture = &texBag_;
    }
    return &out_;
  }

 private:
  // Ground cover cards (docs/ground-cover.md "PC and Xbox"): the grass
  // program's per-card math (programs/billboard/stapip_billboard_g_vu1.vclpp)
  // on the CPU - fade, distance LOD, size spread, inner fade, push-away and
  // the parabolic wind sway - into two triangles a card. Cards the fade
  // collapses are left out instead of drawn as points.
  const StaPipBag* expandGrass(const StaPipBag* bag, const StaPipBillboardBag& g) {
    const u32 n = bag->count;
    verts_.resize(static_cast<size_t>(n) * 6);
    sts_.resize(static_cast<size_t>(n) * 6);
    cols_.resize(static_cast<size_t>(n) * 6);
    // Strip corners v0 bottom-left, v1 bottom-right, v2 top-left, v3 top-right
    // as triangles v0 v1 v2 / v2 v1 v3.
    static const float kS[4] = {0.0F, 1.0F, 0.0F, 1.0F};
    static const float kT[4] = {1.0F, 1.0F, 0.0F, 0.0F};
    static const int kOrder[6] = {0, 1, 2, 2, 1, 3};
    const float rx = g.right.x, rz = g.right.z;
    const float ph0 = g.windTime - floorf(g.windTime);
    float fw = g.grassHalfWidth;
    u32 out = 0;
    for (u32 i = 0; i < n; i++) {
      const Vec4& c = bag->vertices[i];
      fw = -fw;  // every other card mirrored
      const float dx = c.x - g.fadeCenter.x, dz = c.z - g.fadeCenter.z;
      const float d2 = dx * dx + dz * dz;
      float t = g.edge0 - g.edge1 * d2;
      const float tl = g.lod0 - g.lod1 * d2;
      if (tl < t) t = tl;
      float gr = 2.0F / 256.0F + 4.0F / 256.0F * (t - c.w);
      gr = gr < 0.0F ? 0.0F : (gr > 1.0F ? 1.0F : gr);
      const float sz = gr * (g.comp0 - g.compK * t) * (g.size0 - g.sizeK * c.w);
      float fi = (d2 - g.innerA) * g.innerB;
      fi = fi < 0.0F ? 0.0F : (fi > 1.0F ? 1.0F : fi);
      // A mirrored card keeps its winding (the PC and Xbox cull back faces):
      // its width stays positive and its texture flips instead.
      const bool mirrored = fw < 0.0F;
      const float hw = fabsf(fw) * fi * sz;
      const float hh = g.grassHeight * fi * sz;
      if (hh <= 0.0F) continue;
      // push-away along the camera right
      const float px = c.x - g.pushX, pz = c.z - g.pushZ;
      float pq = (px * px + pz * pz) * g.pushK - 1.0F;
      if (pq > 0.0F) pq = 0.0F;
      const float sd = (px * rx + pz * rz) * pq * -g.pushAmp;
      // gust: parabolic sine of a travelling wave
      float ph = c.x * g.windWave.x + c.z * g.windWave.z + 1024.0F + ph0;
      ph = ph - floorf(ph);
      ph = ph * 2.0F - 1.0F;
      ph = (ph - fabsf(ph) * ph) * 4.0F * g.windAmp * hh;
      const float ar[3] = {rx * hw, 0.0F, rz * hw};
      const float au[3] = {rx * sd + g.windDir.x * ph, hh, rz * sd + g.windDir.z * ph};
      Vec4 corner[4];
      corner[0] = Vec4(c.x - ar[0], c.y - ar[1], c.z - ar[2], 1.0F);
      corner[1] = Vec4(c.x + ar[0], c.y + ar[1], c.z + ar[2], 1.0F);
      corner[2] = Vec4(corner[0].x + au[0], corner[0].y + au[1], corner[0].z + au[2], 1.0F);
      corner[3] = Vec4(corner[1].x + au[0], corner[1].y + au[1], corner[1].z + au[2], 1.0F);
      for (int v = 0; v < 6; v++) {
        const int q = kOrder[v];
        verts_[out] = corner[q];
        sts_[out] = Vec4(mirrored ? 1.0F - kS[q] : kS[q], kT[q], 1.0F, 0.0F);
        cols_[out] = g.tint;
        ++out;
      }
    }
    out_ = *bag;
    out_.billboard = nullptr;
    out_.lighting = nullptr;
    out_.packedMesh = nullptr;
    out_.stripped = false;
    out_.vertices = verts_.data();
    out_.count = out;
    colorBag_ = bag->color ? *bag->color : StaPipColorBag();
    colorBag_.single = nullptr;
    colorBag_.many = cols_.data();
    out_.color = &colorBag_;
    if (bag->texture) {
      texBag_ = *bag->texture;
      texBag_.coordinates = sts_.data();
      out_.texture = &texBag_;
    }
    return &out_;
  }

  std::vector<Vec4> verts_, sts_;
  std::vector<Color> cols_;
  StaPipBag out_;
  StaPipColorBag colorBag_;
  StaPipTextureBag texBag_;
};

}  // namespace Platform
}  // namespace Tyra
