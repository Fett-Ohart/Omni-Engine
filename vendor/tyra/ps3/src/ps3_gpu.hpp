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
/** Seconds spent in present() waiting for the GPU and the TV, since the start. */
double waited();
/** The same for the last frame alone. */
double waitedLast();
/** Seconds the graphics chip worked on the newest frame it finished. */
double cardTime();
/** The picture on the TV, screenWidth() x screenHeight() RGBA bytes. */
void grabFrame(u8* rgba);
/** Waits until the GPU has done everything asked of it. */
void finish();

/** Where a draw lands: the screen, or any other colour + depth pair. */
struct Surface {
  u32 colorOffset = 0, depthOffset = 0;
  u32 colorPitch = 0, depthPitch = 0;
  int width = 0, height = 0;
  int samples = 1;  // 2: every pixel is two side by side, colour and depth
  bool wide = false;  // colours are 16-bit floats, not bytes (1 sample only)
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
/** What stream() gave out, from the offset. */
void* streamAt(u32 offset);

/** Memory the GPU reads and the CPU writes, for as long as wanted: its own
 * (fast for it), or main memory (slower for it by half, fast for the CPU and the
 * SPUs). What finds no room in one goes into the other. The highest bit of
 * `offset` says that it is main memory: placeOf() and locationOf() take it
 * apart. nullptr when both are full. */
void* room(u32 bytes, u32* offset, bool main = false);
void freeRoom(void* memory);
/** Room in the GPU's own memory or nowhere, for what the chip draws into. The
 * engine holds all of that memory, so the kit's rsxMemalign has none to give:
 * a program with drawing of its own asks here. */
void* cardRoom(u32 bytes);
void freeCardRoom(void* memory);
#ifndef TYRA_XBOX360
/** A better place for what found no room in the GPU's own memory: there, now
 * that it has some again, or (`stays`) further ahead in main memory, so that the
 * last block of it empties. The copy, or nullptr when there is none; the piece
 * itself stays as it is, for the GPU may still read it. */
void* betterRoom(const void* memory, u32* offset, bool stays = false);
#endif
inline u32 placeOf(u32 offset) { return offset & 0x7fffffffU; }
inline u32 locationOf(u32 offset) {
  return offset >> 31 ? GCM_LOCATION_CELL : GCM_LOCATION_RSX;
}
/** What the main processor is at, for whoever looks for a hang. */
inline const char* volatile doingNow = "";
/** Megabytes given out by room() and makeTexture() from each, and how much main
 * memory is held for it. */
/** How many bytes a piece from room() has; 0: it isn't one. */
u32 roomBytes(const void* p);
void roomUsed(float* card, float* main, float* held = nullptr);

#ifdef TYRA_XBOX360
/** The bound mesh `many` times with one order; attributes bound with `each` 1
 * move on from one to the next. At most 65532 corners. */
bool drawMany(u32 indexOffset, u32 count, bool wide, u32 many);
#endif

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
  u32 format = 0;       // 0: A8R8G8B8
  bool lone = false;    // GCM_TEXTURE_FORMAT_B8: its one number is how solid, on white
  bool compare = false;  // a depth picture that answers "nearer than this?"
};
/** Where dot x, y of a power-of-two texture lies in the GPU's fast layout. */
u32 swizzled(u32 x, u32 y, int bitsX, int bitsY);
/** A picture packed into blocks of 4 x 4 dots as .dds files hold it, the
 * largest size first, `levels` of them one after another: 8 bytes a block
 * (DXT1) or 16 (DXT5, `soft`). */
bool makePacked(TextureImage& out, const u8* blocks, int width, int height, int levels, bool soft);
/** Copies RGBA8 pixels into graphics memory. Power-of-two sizes are swizzled
 * (the GPU's fast layout) and get mipmaps when asked. White that is only more
 * or less solid (letters, leaves) takes a quarter of the room, pictures of red
 * and green alone take half: the chip fills in the rest. */
bool makeTexture(TextureImage& out, const u8* rgba, int width, int height,
                 bool mipmaps);
void freeTexture(TextureImage& t);
void bindTexture(int unit, const TextureImage& t, bool clampS, bool clampT,
                 bool nearest = false);

/** True until the system asks the game to end (PS button > Quit). */
bool running();

}  // namespace TyraPs3
