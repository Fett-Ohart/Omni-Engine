/*
# TyraX PS3 target - the RSX (the PS3's graphics chip) in the few calls the
# engine's PS3 layer and the cube sample need (docs/ps3-target.md).
# Licensed under Apache License 2.0
#
# Built on PSL1GHT's librsx. Nothing here knows about the engine.
*/

#pragma once

#include <ppu-types.h>
#include <rsx/rsx.h>

namespace TyraPs3 {

/** Opens the screen (720p where the TV allows it, else 480 / 576). Stops the
 * program with a message when there is no usable video mode. */
void openScreen();
gcmContextData* gpu();
int screenWidth();
int screenHeight();
float screenAspect();

/** Points the GPU at the back buffer and clears it (0..255 colours). */
void beginScreen(float r, float g, float b);
/** Shows the back buffer at the next vertical sync. */
void present();
/** Waits until the GPU has done everything asked of it. */
void finish();

/** Where a draw lands: the screen, or any other colour + depth pair. */
struct Surface {
  u32 colorOffset = 0, depthOffset = 0;
  u32 colorPitch = 0, depthPitch = 0;
  int width = 0, height = 0;
  int samples = 1;  // 2: every pixel is two side by side, colour and depth
};
void setSurface(const Surface& s);
/** The part of `s` that draws land in: 0 the top half, 1 the bottom half, -1
 * all of it. A half shows the middle rows of the full picture. */
void setWindow(const Surface& s, int half);
/** Smoother edges (2x multisampling): draws land in a picture with two samples
 * a pixel from now on, and backBuffer() is that one. Before present() the
 * caller draws it into nextShown() with a linear filter, which averages each
 * pair. False (and nothing changes) without the graphics memory for it. */
bool smoothEdges();
/** Where draws for the screen land. */
const Surface& backBuffer();
/** What present() will show: backBuffer() itself without smoothEdges(). */
const Surface& nextShown();
/** What present() showed last, or nullptr before the second frame. */
const Surface* frontBuffer();
void clearSurface(float r, float g, float b, float a, bool color, bool depth,
                  bool stencil, u32 stencilMask);

/** Memory for this frame's vertices: written by the CPU, read by the GPU,
 * reused two frames later. `offset` is what the GPU calls it. */
void* stream(u32 bytes, u32* offset);

/** A vertex + fragment program pair (rsx-cgc's .vpo and .fpo, linked in). */
struct Program {
  const rsxVertexProgram* vp = nullptr;
  const rsxFragmentProgram* fp = nullptr;
  void* vpCode = nullptr;
  u32 fpOffset = 0;
  void load(const u8* vpo, const u8* fpo);
  void use() const;
  /** A vertex program uniform; missing ones are skipped by set(). */
  const rsxProgramConst* uniform(const char* name) const;
  void set(const rsxProgramConst* uniform, const float* values) const;
};

/** One attribute stream of vec4 floats out of stream(). */
void bindVec4(int attribute, u32 offset, u32 stride = 16);
void unbind(int attribute);

struct TextureImage {
  void* memory = nullptr;
  u32 offset = 0;
  int width = 0, height = 0, levels = 1;
  u32 pitch = 0;  // bytes a row of a linear image; 0: the pixels, no more
  bool linear = false;
  bool cutout = false;  // clear or solid, with a thin soft edge (leaves)
};
/** Copies RGBA8 pixels into graphics memory. Power-of-two sizes are swizzled
 * (the GPU's fast layout) and get mipmaps when asked. */
bool makeTexture(TextureImage& out, const u8* rgba, int width, int height,
                 bool mipmaps);
void freeTexture(TextureImage& t);
void bindTexture(int unit, const TextureImage& t, bool clampS, bool clampT,
                 bool nearest = false);

/** True until the system asks the game to end (PS button > Quit). */
bool running();

}  // namespace TyraPs3
