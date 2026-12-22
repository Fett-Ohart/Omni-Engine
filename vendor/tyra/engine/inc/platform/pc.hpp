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
class RendererCorePostFx;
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

/** Full-screen post effects (RendererCore::applyPostFx, and what is left at
 * endFrame): `passes` is a RendererCorePostFx::Pass mask, already narrowed
 * to the passes not yet applied this frame and known to draw something.
 * The OpenGL PC and the PS3 draw all of them (pc/src/pc_postfx.hpp), the Xbox
 * heat haze, bloom and colour grading, the Vulkan PC nothing yet. */
void postFx(RendererCore* core, const RendererCorePostFx& fx, int passes);

/** Draws one 2D sprite over the 3D scene (Renderer2D::render). */
void drawSprite(RendererCore* core, const Sprite& sprite, Texture* texture);

/** A texture is being destroyed (Texture::~Texture): drop its GPU copy. The
 * PC's texture cache is keyed by the Texture's address, and the allocator
 * hands a freed address straight to the next new Texture - an animated boot
 * splash builds one per frame - which would otherwise draw the old pixels. */
void forgetTexture(const Texture* texture);

/** Render-to-texture targets: the env map, the camera feed (hand mirrors,
 * CCTV) and anything else RendererCoreEnvMap renders into
 * (docs/pc-target.md, "Render targets"). Between beginTarget and endTarget
 * every draw lands in a size x size image instead of the frame. `address`
 * is the VRAM address the PS2 would render into (a double-buffered target
 * has two); `shownAddress` is the one the texture `target` samples now.
 * Binding `target` on a bag afterwards samples that image. */
void beginTarget(Texture* target, unsigned int address,
                 unsigned int shownAddress, int size, const Color& clear,
                 bool doClear);
void endTarget();
/** A double-buffered target swapped: `target` samples `shownAddress` now. */
void showTarget(Texture* target, unsigned int shownAddress);

/** Split screen (RendererCoreSplitView): the 3D that follows lands in the top
 * half of the frame (0), the bottom half (1) or all of it (-1). As on the
 * PS2 a half shows the middle rows of the full-screen picture, so the
 * projection stays the same: the raster window moves by a quarter of the
 * frame's height and is clipped to the half. A frame starts whole, and a
 * render target drawn between the halves is not split. */
void splitView(int half);

}  // namespace Pc
}  // namespace Platform
}  // namespace Tyra

#endif
