/*
# TyraX Xbox 360 target - Xenos (the 360's graphics chip) in the few calls the
# engine's 360 layer needs (docs/xbox360-target.md).
# Licensed under Apache License 2.0
#
# Built on xsdk (MIT), an open homebrew kit. Nothing here knows about the
# engine.
#
# The chip draws into 10 MB of fast memory of its own (eDRAM, counted in
# "tiles") and a finished picture is copied out of it into main memory (a
# "resolve"). The 720p frame, colour and depth, takes 1440 of the 2048 tiles
# and stays there for the whole frame. Everything drawn on the side (mirrors,
# the small pictures of the screen effects) uses the tiles behind it.
*/

#pragma once

#include <stdint.h>

#include <vector>

#include "xsdk/gpu.h"
#include "xsdk/texture.h"

namespace TyraX360 {

/** Opens the graphics chip and the screen (1280x720). Stops the program with
 * a message when that fails. */
void openScreen();
int screenWidth();
int screenHeight();
inline float screenAspect() { return 16.0F / 9.0F; }

/** Where a draw lands: a part of eDRAM. */
struct Surface {
  int width = 0, height = 0;
  uint32_t colorTile = 0, depthTile = 0;
  uint32_t format = XSDK_TARGET_8_8_8_8;
};
/** The frame's place in eDRAM. */
const Surface& backBuffer();
/** The first tile behind the frame, and how many are free there. */
uint32_t spareTile();
uint32_t spareTiles();

/** Points the chip at `s`. Every other state is undone by it. */
void setSurface(const Surface& s);
/** The part of `s` that draws land in: 0 the top half, 1 the bottom half, -1
 * all of it. A half shows the middle rows of the full picture. */
void setWindow(const Surface& s, int half);
/** Fills the surface set last (0..255 colours); `stencilMask` 0 leaves the
 * stencil alone. */
void clearSurface(float r, float g, float b, float a, bool color, bool depth,
                  uint8_t stencilMask);

/** Starts a frame on the back buffer, cleared to a colour (0..255). */
void beginScreen(float r, float g, float b);
/** Copies the frame out and shows it at the next vertical sync. */
void present();
/** Waits until the chip has done everything asked of it. */
void finish();
/** Frames shown so far. */
uint32_t frameNumber();
/** Seconds spent in present() waiting for the chip and the screen, in all. */
double waited();
/** The same in its parts, in seconds since the start: for the next picture's
 * turn, in finish(), and for room while orders are written. */
struct Waits {
  double turn, finish, room;
  uint32_t finishes;
  uint64_t words;  // orders written
};
Waits waits();

/** Memory for this frame's vertices: written by the CPU, read by the chip,
 * reused two frames later. nullptr when a frame asks for too much. */
void* stream(uint32_t bytes, uint32_t* address);

/** A vertex + pixel program pair. */
struct Program {
  XsdkShader vertex, pixel;
  const void* builtVertex = nullptr;
  const void* builtPixel = nullptr;
};
/** Kinds as in x360_platform.cpp; three vec4 streams feed inputs 0, 1, 2. */
void loadBag(Program& p, int kind, bool textured);
void loadSprite(Program& p);
/** Every draw starts with this; it costs little when `p` is set already. */
void use(const Program& p);
/** For whoever gives the chip programs of their own: the next use() sets its
 * program whatever was set last. */
void forgetProgram();

struct Image {
  XsdkTexture texture;
  bool ready = false;
  bool cutout = false;  // clear or solid, with a thin soft edge (leaves)
  int width = 0, height = 0;
};
/** A picture of RGBA8 pixels at half the size, for mipmaps. */
void halve(const uint8_t* from, int width, int height,
           std::vector<uint8_t>& to);
/** RGBA8 pixels into the chip's own layout, with mipmaps when asked. */
/** The picture tools/xbox360/pack_textures.cpp packed beside `png`. False when
 * there is none, or it is not of this size. */
bool loadPacked(Image& out, const char* png, int width, int height,
                bool mipmaps);
bool makeTexture(Image& out, const uint8_t* rgba, int width, int height,
                 bool mipmaps);
/** A picture resolve() can copy a surface into. */
bool makeTarget(Image& out, int width, int height);
void freeTexture(Image& t);
/** Copies the surface set last out of eDRAM into `to` (the same size). The
 * surface keeps what was drawn and has to be set again. */
void resolve(const Image& to);
void bindTexture(const Image& t, bool clampS, bool clampT,
                 bool nearest = false);

/** Bytes of graphics memory in textures, for the memory report. */
uint32_t textureBytes();

}  // namespace TyraX360
