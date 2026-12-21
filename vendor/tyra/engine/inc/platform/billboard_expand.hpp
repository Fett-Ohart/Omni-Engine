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
// clip space through the same MVP (w = 0, so no translation).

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
  std::vector<Vec4> verts_, sts_;
  std::vector<Color> cols_;
  StaPipBag out_;
  StaPipColorBag colorBag_;
  StaPipTextureBag texBag_;
};

}  // namespace Platform
}  // namespace Tyra
