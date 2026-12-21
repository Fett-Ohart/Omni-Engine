/*
# _____        ____   ___
#   |     \/   ____| |___|
#   |     |   |   \  |   |
#-----------------------------------------------------------------------
# Copyright 2022, tyra - https://github.com/h4570/tyra
# Licensed under Apache License 2.0
# Added by TyraX: VU1 skinning (docs/vu1-skinning.md).
*/

#pragma once

#include <tamtypes.h>
#include "math/m4x4.hpp"
#include "renderer/core/3d/bbox/core_bbox.hpp"
#include "renderer/3d/pipeline/static/core/programs/stapip_vu1_shared_defines.h"

namespace Tyra {

/**
 * Where a skinned bag lives in VU1 data memory while it draws, for a palette
 * of `bones` matrices: the palette right below the clip scratch, the double
 * buffer below that. A smaller skeleton leaves bigger packages.
 */
struct StaPipSkinLayout {
  /** First quadword of the palette = the joint address of bone 0. */
  static constexpr u32 paletteAddr(u32 bones) {
    return VU1_STAPIP_DBUFFER_END - 4 * bones;
  }
  /** One double-buffer half, in quadwords (the VIF OFFSET). */
  static constexpr u32 half(u32 bones) {
    return (paletteAddr(bones) - (VU1_STAPIP_LAST_ITEM_ADDR + 1)) / 2;
  }
  /**
   * Corners in one package, for the textured lit class (xyz, st, normal in;
   * ST, RGBAQ, XYZF2 out) - the largest input, so the unlit class fits too.
   * Three things must fit one half: the cull program's input and output,
   * the clip program's input plus its two streamed output chunks (it gets
   * whole packages - docs/vu1-clipping.md) and the skin step's input, five
   * quadwords a corner plus META. A multiple of three.
   */
  static constexpr u32 packageVerts(u32 bones) {
    return minOf(minOf((half(bones) - 1 - 9) / 6,
                       (half(bones) - 10 - 2 * (1 + VU1_CLIP_STREAM_VERTS * 3)) / 3),
                 (half(bones) - 3) / 5) / 3 * 3;
  }

 private:
  static constexpr u32 minOf(u32 a, u32 b) { return a < b ? a : b; }
};

/** One vertex's skinning input, as VU1 reads it (V4-16, unsigned): four
 * weights (32768 = 1.0, summing to exactly 32768) and four joints given as
 * ABSOLUTE VU1 addresses of their palette matrices
 * (StaPipSkinLayout::paletteAddr(bones) + 4 * bone). Unused slots carry weight 0 and any
 * valid address. */
struct alignas(16) StaPipSkinVertex {
  u16 weights[4];
  u16 joints[4];
};

/**
 * Optional (TyraX addition). When set on a StaPipBag, VU1 skins the bag
 * before drawing it: `vertices` (and the lighting bag's `normals`) hold the
 * BIND pose, one entry per corner, and the skin step on VU1 bends each
 * package with `palette` before the ordinary cull or clip program draws it.
 * Nothing is skinned on the EE.
 *
 * Constraints (asserted): a textured bag (TD or TC with one colour), a
 * triangle list (not stripped), VU1 clipping with streamed whole packages
 * (StaPipCore::canSkinOnVU1), at most VU1_SKIN_MAX_BONES bones. Stamps,
 * frame recording, baked and retained command streams are skipped for these
 * bags - the palette changes every frame.
 */
struct StaPipSkinBag {
  /** One per corner, `StaPipBag::count` long. Immutable while drawn. */
  const StaPipSkinVertex* stream = nullptr;
  /** Bone matrices, bind space -> model space, column-major. Copied into
   * the packet when the bag is drawn, so it may change right after. */
  const M4x4* palette = nullptr;
  u32 boneCount = 0;
  /** Model-space box that holds the posed mesh (conservative). It stands in
   * for the bbox the renderer would otherwise compute from `vertices`. */
  CoreBBox bounds;
  /** Optional: one model-space box per package of
   * StaPipSkinLayout::packageVerts(boneCount) corners - min xyz, max xyz,
   * six floats a package. A bag crossing the frustum then culls, skips or
   * clips package by package; without them every package is clipped. */
  const float* packageBounds = nullptr;
};

}  // namespace Tyra
