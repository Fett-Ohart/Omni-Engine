/*
# TyraX Xbox 360 target - the modern look (docs/xbox360-target.md, "The Modern
# look"): the graphics calls that vendor/tyra/ps3/src/ps3_modern.cpp makes.
# Licensed under Apache License 2.0
#
# The PS3's and the 360's graphics chips are of one age and can do nearly the
# same, so the modern look is written once for both: the PS3's source and
# shaders are built here as they are, against this header in place of the PS3
# kit's. Only the calls and values it really uses are here, each with what it
# means on Xenos in src/x360_modern_chip.cpp. Offsets are the 360 chip's own
# addresses.
*/

#pragma once

#include <ppu-types.h>

struct gcmContextData {
  u32 *begin, *end, *current;
};

enum : u32 {
  GCM_FALSE = 0,
  GCM_TRUE = 1,
  // where memory is: the 360 has one, for both
  GCM_LOCATION_RSX = 0,
  GCM_LOCATION_CELL = 1,

  GCM_VERTEX_ATTRIB_POS = 0,
  GCM_VERTEX_ATTRIB_NORMAL,
  GCM_VERTEX_ATTRIB_COLOR0,
  GCM_VERTEX_ATTRIB_TEX0,
  GCM_VERTEX_ATTRIB_TEX1,
  GCM_VERTEX_ATTRIB_TEX2,
  GCM_VERTEX_ATTRIB_TEX3,
  GCM_VERTEX_ATTRIB_TEX4,
  // 1: signed 16-bit numbers and 4: bytes, both as 0..1 or -1..1; 6: a
  // direction packed into one number, four signed bytes on the 360
  GCM_VERTEX_DATA_TYPE_F32 = 2,

  GCM_TYPE_TRIANGLES = 4,
  GCM_TYPE_TRIANGLE_STRIP = 6,
  GCM_TYPE_QUADS = 13,
  GCM_INDEX_TYPE_32B = 0,
  GCM_INDEX_TYPE_16B = 1,

  GCM_ZERO = 0,
  GCM_ONE = 1,
  GCM_SRC_ALPHA = 6,
  GCM_ONE_MINUS_SRC_ALPHA = 7,
  GCM_FUNC_ADD = 0,
  GCM_LEQUAL = 3,

  GCM_COLOR_MASK_R = 1,
  GCM_COLOR_MASK_G = 2,
  GCM_COLOR_MASK_B = 4,
  GCM_COLOR_MASK_A = 8,

  GCM_INVALIDATE_TEXTURE = 1,
  GCM_TEXTURE_FORMAT_W16_Z16_Y16_X16_FLOAT = 1,
  GCM_TEXTURE_FORMAT_DEPTH16 = 2,
  GCM_TEXTURE_FORMAT_B8 = 3,
  GCM_TEXTURE_MAX_ANISO_1 = 0,

  RSX_SHADER_RES_CONST = 1,
};

struct rsxVertexProgram;  // both: src/x360_modern_programs.hpp
struct rsxFragmentProgram;
struct rsxProgramConst {
  u32 index, res;
};
void rsxVertexProgramGetUCode(const rsxVertexProgram*, void** code, u32* size);
const rsxProgramConst* rsxVertexProgramGetConst(const rsxVertexProgram*,
                                                const char* name);
void rsxLoadVertexProgram(gcmContextData*, const rsxVertexProgram*,
                          const void* code);
void rsxLoadVertexProgramParameterBlock(gcmContextData*, u32 at, u32 many,
                                        const float* values);
void rsxFragmentProgramGetUCode(const rsxFragmentProgram*, void** code,
                                u32* size);
const rsxProgramConst* rsxFragmentProgramGetConst(const rsxFragmentProgram*,
                                                  const char* name);
/** `offset` tells apart two uses of one program: each has values of its own. */
void rsxSetFragmentProgramParameter(gcmContextData*, const rsxFragmentProgram*,
                                    const rsxProgramConst*, const float* four,
                                    u32 offset, u32 location);
void rsxLoadFragmentProgramLocation(gcmContextData*, const rsxFragmentProgram*,
                                    u32 offset, u32 location);

/** `each`: moves on after so many corners (0: every one). With
 * rsxSetFrequencyDividerOperation it starts again after so many instead. */
void rsxBindVertexArrayAttrib(gcmContextData*, u32 attribute, u16 each,
                              u32 offset, u32 stride, u32 size, u32 type,
                              u32 location);
void rsxSetFrequencyDividerOperation(gcmContextData*, u32 attributes);
void rsxDrawVertexArray(gcmContextData*, u32 type, u32 first, u32 count);
void rsxDrawIndexArray(gcmContextData*, u32 type, u32 offset, u32 count,
                       u32 width, u32 location);
inline void rsxSetCallCommand(gcmContextData*, u32) {}  // never: see giveSkin()
inline void rsxSetReturnCommand(gcmContextData*) {}
inline void rsxSetNopCommand(gcmContextData*, u32) {}

void rsxSetDepthTestEnable(gcmContextData*, u32);
void rsxSetDepthWriteEnable(gcmContextData*, u32);
void rsxSetDepthFunc(gcmContextData*, u32);
void rsxSetBlendEnable(gcmContextData*, u32);
void rsxSetBlendFunc(gcmContextData*, u32 mine, u32 theirs, u32 mineAlpha,
                     u32 theirsAlpha);
inline void rsxSetBlendEquation(gcmContextData*, u32, u32) {}  // always add
void rsxSetColorMask(gcmContextData*, u32);
void rsxSetPolygonOffsetFillEnable(gcmContextData*, u32);
void rsxSetPolygonOffset(gcmContextData*, float slope, float units);
void rsxSetScissor(gcmContextData*, u16 x, u16 y, u16 w, u16 h);
// Drawing into a part of a sheet: only what is off on the 360 asks for it
// (ps3_modern_around.hpp).
inline void rsxSetViewport(gcmContextData*, u16, u16, u16, u16, float, float,
                           const float*, const float*) {}
inline void rsxSetViewportClip(gcmContextData*, u32, u16, u16) {}
void rsxInvalidateVertexCache(gcmContextData*);
void rsxInvalidateTextureCache(gcmContextData*, u32);
// What the modern look never turns on, or the 360 always does.
inline void rsxSetCullFaceEnable(gcmContextData*, u32) {}
inline void rsxSetStencilTestEnable(gcmContextData*, u32) {}
inline void rsxSetAlphaTestEnable(gcmContextData*, u32) {}
inline void rsxSetZMinMaxControl(gcmContextData*, u32, u32, u32) {}
inline void rsxTextureControl(gcmContextData*, int, u32, u32, u32, u32) {}

namespace TyraPs3 {
struct TextureImage;
/** The sun's three shadow maps stand one above the other in one picture.
 * beginShadow() makes room for one of `side` x `side` dots, empty; endShadow()
 * copies it to its place, 0 to 2 from above. */
void beginShadow(int side);
void endShadow(int side, int map, const TextureImage& all);
/** What a picture the chip draws into takes: `wide`, 16-bit floats. */
u32 tiledBytes(int width, int height, bool wide);
}  // namespace TyraPs3
