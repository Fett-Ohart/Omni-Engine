/*
# _____        ____   ___
#   |     \/   ____| |___|
#   |     |   |   \  |   |
#-----------------------------------------------------------------------
# Modified by TyraX - new file: the world detail dial (docs/world-detail.md).
*/

#pragma once

#include "renderer/core/draw_epochs.hpp"
#include "renderer/core/texture/models/texture.hpp"

namespace Tyra {

/**
 * One global "how sharp is the world" dial, for the STATIC pipeline only.
 *
 * Every world texture 32 texels wide or more gets up to three smaller copies
 * of itself (a mip chain: 1/2, 1/4, 1/8 size) the first time a static mesh
 * draws it. The GS then reads whichever copy `lod` names, for every static
 * mesh, at no per-pixel cost: lod 0 is the full texture, 1 is half, 2 a
 * quarter, 3 an eighth. A fractional value blends the two nearest copies
 * (a dissolve between resolutions). The skinned/dynamic pipeline - the
 * player character, enemies - never reads the chain, so it stays sharp.
 *
 * The chain is laid out where the GS's own automatic mip addressing
 * (TEX1.MTBA) expects it, so no MIPTBP1 register write is needed: the levels
 * cost VRAM (about a third more per texture) and one upload each, nothing
 * per draw.
 */
namespace WorldDetail {

/** Build mip chains for static textures on their first upload. Off by
 * default so a project that never uses the dial pays nothing. Set it before
 * the first frame - a texture already resident keeps its single level. */
inline bool enabled = false;

/** 0 = full detail .. 3 = 1/8 resolution. */
inline float lod = 0.0F;

/** 1 = nearest texels inside each level (crunchy pixels, the default);
 * 0 = the texture's own min filter. */
inline bool pixelated = true;

/** Change the dial. Retained/stamped draws carry their TEX1 word, so a
 * change invalidates them like any other global state change. */
inline void setLod(float value) {
  if (value < 0.0F) value = 0.0F;
  if (value > 3.0F) value = 3.0F;
  if (value == lod) return;
  lod = value;
  DrawEpochs::globalsChanged();
}

/** Build `texture`'s chain on its first static draw, before it is
 * uploaded (StaPipCore calls this right before useTexture). */
inline void prepare(const Texture* texture) {
  if (enabled && texture != nullptr && !texture->mipTried)
    texture->buildMipChain(3);
}

}  // namespace WorldDetail

}  // namespace Tyra
