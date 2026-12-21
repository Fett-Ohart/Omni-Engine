/*
# ______       ____   ___
#   |     \/   ____| |___|
#   |     |   |   \  |   |
#-----------------------------------------------------------------------
# Copyright 2026, tyra - https://github.com/h4570/tyrav2
# Licensed under Apache License 2.0
*/

// Compressed, mipmapped textures for the Xbox's 3D draws
// (docs/xbox-target.md, "Textures"). pbGL has no compressed formats, so
// these live outside it: the NV2A reads DXT1 / DXT5 blocks straight from
// contiguous memory, and the draw writes the texture unit's registers
// itself after pbGL's state.

#pragma once

#include <cstdint>

namespace Tyra {
namespace Platform {
namespace XboxDxt {

struct Texture {
  uint32_t offset = 0;   // NV097_SET_TEXTURE_OFFSET
  uint32_t format = 0;   // NV097_SET_TEXTURE_FORMAT
  uint32_t bytes = 0;    // all levels
  bool dxt5 = false;     // DXT5 (smooth alpha) rather than DXT1
  void* memory = nullptr;
  uint32_t rgbaBytes = 0;  // what it would take uncompressed (for the log)
};

/**
 * Encodes RGBA (8 bits a channel, alpha 255 = opaque) into DXT1 when every
 * texel is opaque or clear, else DXT5, with every mip level down to 1x1.
 * False when the size is not a power of two of at least 4, or memory ran
 * out: draw the texture the uncompressed way instead.
 */
bool make(const unsigned char* rgba, int width, int height, Texture* out);

/** Frees the texture's memory. Only once the GPU is done with it (after
 * the swap that follows its last draw). */
void release(Texture* t);

/** Writes a texture unit's registers (unit 0 unless given) for `t` at `p`
 * (inside a pb span). */
uint32_t* push(uint32_t* p, const Texture& t, bool alphaKill,
               unsigned unit = 0);

/** Running totals for the log: compressed bytes and the RGBA they replace. */
void totals(uint32_t* compressed, uint32_t* rgba, uint32_t* count);

}  // namespace XboxDxt
}  // namespace Platform
}  // namespace Tyra
