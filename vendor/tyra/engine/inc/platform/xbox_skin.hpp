/*
# ______       ____   ___
#   |     \/   ____| |___|
#   |     |   |   \  |   |
#-----------------------------------------------------------------------
# Copyright 2026, tyra - https://github.com/h4570/tyrav2
# Licensed under Apache License 2.0
*/

// TyraX Omni, Xbox only: skinning on the NV2A (docs/xbox-target.md,
// "Skinning"). SkelInstance::skinParts hands each part here first; a part
// the GPU can take is not skinned on the CPU. Its output arrays then hold
// the BIND pose (CPU readers see that pose), and the draw
// (xbox_platform.cpp) blends the joint matrices in xbox_skin.vp.

#pragma once

#if defined(TYRA_XBOX)

#include "renderer/3d/mesh/dynamic/skel_instance.hpp"

namespace Tyra {
namespace Platform {
namespace XboxSkin {

/** Most joints one part may use on the GPU (constant memory); a part with
 * more is skinned on the CPU as before. */
constexpr u32 MaxJoints = 48;

/**
 * Takes one part's skin for this frame. True: the GPU skins it at draw
 * time; outV/outN were (re)filled with the bind pose if they did not hold
 * it already, and bmin/bmax (xyz) grew by the part's skinned bounds (the
 * union of each joint's bind box moved by that joint). False: skin it on
 * the CPU (too many joints, or TYRA_XBOX_CPU_LIGHTING).
 */
bool skinPart(Vec4* outV, Vec4* outN, const SkelInstance::PartBind& bind,
              u32 count, const M4x4* palette, size_t paletteSize,
              float* bmin, float* bmax);

/** What the draw needs for a skinned bag. */
struct DrawPart {
  const uint32_t* vertexWords;  // 12 words a vertex: pos, weights, normal, joints
  const float* jointRows;       // joints x 3 rows x 4 floats
  u32 joints;
};

/** The skin registered for this bag's vertices, or nullptr (a plain bag). */
const DrawPart* find(const Vec4* vertices, u32 count);

/** Skins the registered part's positions on the CPU (a draw that cannot use
 * the program, such as an unlit pass). */
void skinPositions(const DrawPart& part, u32 count, Vec4* out);

}  // namespace XboxSkin
}  // namespace Platform
}  // namespace Tyra

#endif
