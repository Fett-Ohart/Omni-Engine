/*
# TyraX - the PC target's seam into the engine (docs/pc-target.md).
# Licensed under Apache License 2.0
#
# A PC build (TYRA_PC, vendor/tyra/pc) compiles the same engine sources as
# the PS2 build. Where the PS2 code hands work to the GS, VU1 or the IOP, a
# guarded call into these functions does the PC's version of that work
# instead. On the PS2 this header declares nothing.
*/

#pragma once

#if defined(TYRA_PC)

namespace Tyra {

class Color;
class RendererCore;
class StaPipBag;
class Sprite;
class Texture;
struct RendererCoreSpotLight;

namespace Platform {
namespace Pc {

/** Opens the window and the OpenGL context (RendererCore::init). Returns the
 * window's width / height. */
float initWindow(RendererCore* core);

/** Clears colour and depth for a new frame (RendererCore::beginFrame). */
void beginFrame(RendererCore* core, const Color& clear);

/** Presents the frame and polls the window (RendererCore::endFrame). */
void endFrame(RendererCore* core);

/** Draws one static-pipeline bag with OpenGL (StaPipCore::render). `lights`
 * are the dynamic lights VU1 would add to it: the bag's own slot first, then
 * the extra additive passes (StaPipCore::pcRender). */
void drawStaticBag(RendererCore* core, const StaPipBag* bag,
                   const RendererCoreSpotLight* const* lights,
                   unsigned int count);

/** The shadow mask (RendererCoreAlphaMask) on the stencil buffer: bit 7
 * stands for the framebuffer alpha's mask bit, bits 0-6 for the count
 * target. Each RendererCoreAlphaMask call hands its step here. */
enum class AlphaMaskStep {
  Begin,         // clear the mask, then volumes set / clear it (convex)
  BeginKeep,     // the same, keeping the mask
  End,           // back to drawing colour
  MaskClear,     // clear the mask bit
  CountBegin,    // clear the count, volumes count +/- (front / back faces)
  CountResolve,  // count != 0 -> mask bit, back to drawing colour
  CountAbort,    // back to drawing colour, no mask written
};
void alphaMask(AlphaMaskStep step);

/** Draws one 2D sprite over the 3D scene (Renderer2D::render). */
void drawSprite(RendererCore* core, const Sprite& sprite, Texture* texture);

}  // namespace Pc
}  // namespace Platform
}  // namespace Tyra

#endif
