/*
# TyraX Xbox target - video mode, frame and static-pipeline drawing on the
# NV2A through pbGL (docs/xbox-target.md).
# Licensed under Apache License 2.0
#
# The Xbox side of the seam in platform/pc.hpp. The PC draws with OpenGL 3.3
# shaders; the Xbox's pbGL is OpenGL 1.x fixed function, so the work the PC's
# vertex shader does is split: the projection and model matrices go to the
# GPU's transform unit as GL matrices, and the VU1 lighting macro
# (CalculateTyraDirectionalLights, tyra_macros.i) runs on the CPU into a
# per-vertex colour array, giving the same colours as the PS2 and the PC.
*/

#include "platform/billboard_expand.hpp"
#include "platform/pc.hpp"
#include "platform/xbox_skin.hpp"
#include "xbox_dxt.hpp"

#include <hal/video.h>
#include <hal/debug.h>
#include <pbkit/pbkit.h>
#include <pbkit/nv_regs.h>
#include <xboxkrnl/xboxkrnl.h>
#include <png.h>
#define GL_GLEXT_PROTOTYPES
#include <pbgl.h>
#include <GL/gl.h>
#include <GL/glext.h>

// pbGL's state push (state.h, not installed): what glBegin sends first.
extern "C" GLboolean pbgl_state_flush(void);

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <string>
#include <utility>
#include <vector>

#include "renderer/core/paths/path1/vif1_queue.hpp"

#include "renderer/core/renderer_core.hpp"
#include "renderer/core/2d/sprite/sprite.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_info_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_color_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_lighting_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_texture_bag.hpp"
#include "renderer/core/texture/models/texture.hpp"
#include "renderer/core/texture/texture_data.hpp"

extern int tyraPcHardwareShadow;  // pc_hw_shadow.cpp
void tyraXboxStartPads();          // xbox_pad.cpp
// <windows.h> would bring near/far macros into the engine headers.
extern "C" DWORD GetTickCount(void);

namespace Tyra {
namespace Platform {

namespace Pc {
namespace {

// The screen: 640x480 (480i, or 480p when the dashboard allows it - nxdk
// picks), or 1280x720 when the dashboard allows 720p. See initWindow.
int kWidth = 640;
int kHeight = 480;
float screenAspect = 4.0F / 3.0F;  // what the TV shows (16:9 if widescreen)
bool started = false;
std::unordered_map<const Texture*, GLuint> textures;
std::unordered_map<const Texture*, XboxDxt::Texture> dxtTextures;
// Forgotten DXT textures wait here for the swap (the GPU may still read
// them for draws already in the push buffer).
std::vector<XboxDxt::Texture> dxtGraveyard;

// Per-draw scratch arrays. The draw sends them to the GPU in immediate mode
// (glBegin/glVertex), which pbGL writes straight into the push buffer. Its
// vertex-array path is a trap: gl*Pointer keeps the pointer and hands the
// NV2A its low 26 bits as a PHYSICAL address (so heap memory reads garbage),
// a stride of 0 is passed through as 0 (every vertex reads the first one),
// and even with contiguous memory and real strides it drew nothing in xemu.
// See docs/xbox-target.md, "nxdk and pbGL traps".

// Render targets (beginTarget). The NV2A draws into pbkit's extra buffer
// (screen-sized, linear), in its top-left size x size corner; endTarget waits
// for the GPU, copies that corner into an ordinary texture, and points the
// frame back at the back buffer. One texture per PS2 VRAM address.
struct RenderTarget {
  GLuint tex = 0;
  int size = 0;
};
std::unordered_map<unsigned int, RenderTarget> renderTargets;
std::unordered_map<const Texture*, unsigned int> shownTargets;
unsigned int activeTarget = 0;
int targetSize = 0;
int splitHalf = -1;  // splitView: 0 top, 1 bottom, -1 the whole frame

// The frame's raster window, after anything that moved it. pbGL counts rows
// from the bottom.
void frameWindow() {
  if (splitHalf < 0) {
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, kWidth, kHeight);
    return;
  }
  const int half = static_cast<int>(kHeight) / 2;
  glViewport(0, splitHalf == 0 ? half / 2 : -(half / 2), kWidth, kHeight);
  glScissor(0, splitHalf == 0 ? half : 0, kWidth, half);
  glEnable(GL_SCISSOR_TEST);
}
std::vector<unsigned char> targetPixels;

void setClearRect(int w, int h) {
  uint32_t* p = pb_begin();
  p = pb_push1(p, NV097_SET_CLEAR_RECT_HORIZONTAL, static_cast<DWORD>(w) << 16);
  p = pb_push1(p, NV097_SET_CLEAR_RECT_VERTICAL, static_cast<DWORD>(h) << 16);
  pb_end(p);
}
std::vector<unsigned char> colors;
std::vector<float> uvs;
std::vector<float> torchLook;  // per-vertex torch shadow-map lookups
std::vector<Vec4> skinned;  // a GPU-skinned part drawn by another pass
std::vector<float> fogWs;    // per-vertex fog distance (clip w)
std::vector<unsigned char> bumpLight;  // per-vertex tangent light + falloff

// --- The push buffer. pbkit's default is 512 KB, rewound once a frame (at
// the swap): pbGL's immediate mode spends ~17 words a vertex, so a scene
// past ~7,700 vertices ran off its end. Draws now go as inline arrays (6
// words a textured vertex) into a 4 MB buffer, and a draw that would not fit
// first waits for the GPU and rewinds it (reservePush). ---
constexpr DWORD kPushBytes = 4 * 1024 * 1024;
constexpr size_t kPushSlack = 64 * 1024 / 4;  // words kept free for state
uint32_t* pushHead = nullptr;                // where the buffer starts
unsigned long frameVerts = 0, frameRewinds = 0, frameBumps = 0;

uint32_t* pushCursor() {
  uint32_t* p = pb_begin();
  pb_end(p);
  return p;
}

// --- Compressed textures (xbox_dxt.hpp). A 3D draw whose texture is DXT
// binds a 2x2 stand-in through pbGL (so pbGL sets up the combiner for a
// textured draw), and the draw's own push-buffer span then writes the real
// texture into unit 0. Unbinding afterwards makes pbGL resend its own
// texture on its next draw.
const XboxDxt::Texture* pendingDxt = nullptr;
constexpr DWORD NvMask(DWORD mask, DWORD value) {
  return (value << (__builtin_ffs(static_cast<int>(mask)) - 1)) & mask;
}
bool pendingAlphaKill = false;

// --- Anti-aliasing (docs/xbox-target.md, "Anti-aliasing"). The frame is
// drawn into a surface with 2 or 4 samples a pixel (the NV2A's multisample
// surface: the draws stay in screen pixels, the GPU spreads them over the
// samples), then endFrame averages it into pbkit's back buffer with one
// bilinear full-screen quad. TYRA_XBOX_AA = 0, 2 or 4; off at 720p.
#if !defined(TYRA_XBOX_AA)
#define TYRA_XBOX_AA 4
#endif
struct AaSurface {
  void* color = nullptr;
  void* depth = nullptr;
  int scaleX = 1, scaleY = 1;  // samples across and down a pixel
  DWORD pitch = 0;             // bytes a row of samples
  DWORD mode = 0;              // NV097_SET_SURFACE_FORMAT_ANTI_ALIASING_*
};
AaSurface aa;
// A linear (unswizzled) A8R8G8B8 image the next inline draw samples on unit
// 0: the anti-aliased frame (resolve), the frame or a post-effect buffer.
struct LinearTex {
  DWORD addr = 0;  // 0 = none
  DWORD w = 0, h = 0, pitch = 0;
};
LinearTex pendingLinear;

// --- GS fog (docs/xbox-target.md, "Fog"). The GS fogs by F = clamp(w *
// scale + offset, 0, 255), w = the vertex's clip w. The NV2A's linear fog
// is factor = p0 + d * p1 - 1 on a distance d: the vertex programs hand it
// clip w (o[FOGC]), the fixed-pipeline draws a per-vertex fog coordinate.
// pbGL's final combiner has no fog term and its fog registers have no
// distance setting, so the draw's span sets them and turns fog off after.
struct PendingFog {
  bool on = false;
  float p0 = 0.0F, p1 = 0.0F;
  DWORD color = 0;   // A B G R bytes (red lowest)
  bool textured = false;
};
PendingFog pendingFog;
constexpr DWORD kAttrFog = 5;

uint32_t* pushFog(uint32_t* p) {
  if (!pendingFog.on) return p;
  // The final combiner: out = fog.a * colour + (1 - fog.a) * fog.rgb, where
  // colour is pbGL's own output register (spare0 when textured, else the
  // vertex colour).
  const DWORD out = pendingFog.textured ? 0xC : 0x4, kFog = 0x3;
  p = pb_push1(p, NV097_SET_COMBINER_SPECULAR_FOG_CW0,
               NvMask(NV097_SET_COMBINER_SPECULAR_FOG_CW0_A_SOURCE, kFog) |
                   NvMask(NV097_SET_COMBINER_SPECULAR_FOG_CW0_A_ALPHA, 1) |
                   NvMask(NV097_SET_COMBINER_SPECULAR_FOG_CW0_B_SOURCE, out) |
                   NvMask(NV097_SET_COMBINER_SPECULAR_FOG_CW0_C_SOURCE, kFog));
  p = pb_push1(p, NV097_SET_FOG_MODE, NV097_SET_FOG_MODE_V_LINEAR);
  p = pb_push1(p, NV097_SET_FOG_GEN_MODE, NV097_SET_FOG_GEN_MODE_V_FOG_X);
  p = pb_push1(p, NV097_SET_FOG_COLOR, pendingFog.color);
  pb_push(p++, NV097_SET_FOG_PARAMS, 3);
  std::memcpy(p++, &pendingFog.p0, 4);
  std::memcpy(p++, &pendingFog.p1, 4);
  *p++ = 0;
  p = pb_push1(p, NV097_SET_FOG_ENABLE, 1);
  return p;
}

// After the draw: fog off (pbGL believes it is) and pbGL's final combiner
// back, so its own draws (sprites, text) stay unfogged.
uint32_t* endFog(uint32_t* p) {
  if (!pendingFog.on) return p;
  const DWORD out = pendingFog.textured ? 0xC : 0x4;
  p = pb_push1(p, NV097_SET_FOG_ENABLE, 0);
  p = pb_push1(p, NV097_SET_COMBINER_SPECULAR_FOG_CW0,
               NvMask(NV097_SET_COMBINER_SPECULAR_FOG_CW0_D_SOURCE, out));
  pendingFog.on = false;
  return p;
}

void endPendingTexture() {
  if (!pendingDxt && !pendingLinear.addr) return;
  pendingDxt = nullptr;
  pendingLinear.addr = 0;
  glBindTexture(GL_TEXTURE_2D, 0);
}

// Every pbkit call that moves the drawing turns on w-buffering (CONTROL0 bit
// 16). Depth is then the distance in whole units: whatever lies within one unit
// is drawn in the wrong order (a floor's ground showing through in stripes, a
// face through the back of a head). These put plain z back, as pbGL sets it.
void plainDepth() {
  uint32_t* p = pb_begin();
  p = pb_push1(p, NV097_SET_CONTROL0,
               NV097_SET_CONTROL0_STENCIL_WRITE_ENABLE |
                   NV097_SET_CONTROL0_TEXTURE_PERSPECTIVE_ENABLE);
  pb_end(p);
}
void targetSurface(DWORD color, DWORD depth, DWORD width, DWORD height,
                   DWORD colorPitch, DWORD depthPitch, DWORD rows, DWORD mode) {
  pb_target_surface(color, depth, width, height, colorPitch, depthPitch, rows,
                    mode);
  plainDepth();
}
void targetBackSurface() {
  pb_target_back_surface();
  plainDepth();
}
void targetBackBuffer() {
  pb_target_back_buffer();
  plainDepth();
}
void targetExtraBuffer(int index) {
  pb_target_extra_buffer(index);
  plainDepth();
}

// Draw into the frame: the anti-aliased surface, or pbkit's back buffer.
void targetFrame() {
  if (aa.color) {
    targetSurface(reinterpret_cast<DWORD>(aa.color),
                  reinterpret_cast<DWORD>(aa.depth), kWidth, kHeight,
                  aa.pitch, aa.pitch, kHeight * aa.scaleY, aa.mode);
  } else {
    targetBackBuffer();
  }
}

// Texture unit 0 reading pendingLinear. Linear textures take texel
// coordinates, not 0..1.
uint32_t* pushLinearTexture(uint32_t* p) {
  const DWORD w = pendingLinear.w, h = pendingLinear.h;
  const DWORD format =
      NvMask(NV097_SET_TEXTURE_FORMAT_CONTEXT_DMA, 2) |
      NvMask(NV097_SET_TEXTURE_FORMAT_BORDER_SOURCE,
             NV097_SET_TEXTURE_FORMAT_BORDER_SOURCE_COLOR) |
      NvMask(NV097_SET_TEXTURE_FORMAT_DIMENSIONALITY, 2) |
      NvMask(NV097_SET_TEXTURE_FORMAT_COLOR,
             NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_A8R8G8B8) |
      NvMask(NV097_SET_TEXTURE_FORMAT_MIPMAP_LEVELS, 1);
  constexpr DWORD kClamp = 3u | (3u << 8) | (3u << 16);  // clamp to edge
  const DWORD filter = NvMask(NV097_SET_TEXTURE_FILTER_MIN, 2) |  // bilinear
                       NvMask(NV097_SET_TEXTURE_FILTER_MAG, 2) |
                       NvMask(0x0000E000, 1);
  const DWORD control = NvMask(NV097_SET_TEXTURE_CONTROL0_ENABLE, 1) |
                        NvMask(NV097_SET_TEXTURE_CONTROL0_MAX_LOD_CLAMP, 4095);
  p = pb_push1(p, NV097_SET_TEXTURE_OFFSET, pendingLinear.addr & 0x03FFFFFF);
  p = pb_push1(p, NV097_SET_TEXTURE_FORMAT, format);
  p = pb_push1(p, NV097_SET_TEXTURE_PALETTE, 0);
  p = pb_push1(p, NV097_SET_TEXTURE_ADDRESS, kClamp);
  p = pb_push1(p, NV097_SET_TEXTURE_CONTROL0, control);
  p = pb_push1(p, NV097_SET_TEXTURE_CONTROL1, pendingLinear.pitch << 16);
  p = pb_push1(p, NV097_SET_TEXTURE_FILTER, filter);
  p = pb_push1(p, NV097_SET_TEXTURE_IMAGE_RECT, (w << 16) | h);
  return p;
}

void reservePush(size_t words) {
  uint32_t* p = pushCursor();
  if (!pushHead) pushHead = p;
  if (static_cast<size_t>(p - pushHead) + words + kPushSlack >
      kPushBytes / 4) {
    // pb_reset stops waiting after 100 ms. A GPU further behind than that
    // still reads the words about to be written over, and takes them for
    // commands: so let it finish first, as pbGL's swap does.
    while (pb_busy()) {
    }
    pb_reset();
    frameRewinds++;
  }
}

// One draw as an NV2A inline array: position (3 floats, attribute 0),
// colour (4 bytes, B G R A, attribute 3) and, when textured, UV (2 floats,
// attribute 8 = texture 0). The attribute formats are set for the draw and
// switched off after it, so pbGL's own immediate-mode draws are unaffected.
constexpr DWORD kAttrPos = 0, kAttrColor = 3, kAttrTex0 = 9;

uint32_t* pushFormat(uint32_t* p, DWORD attr, DWORD type, DWORD size,
                     DWORD stride) {
  return pb_push1(p, NV097_SET_VERTEX_DATA_ARRAY_FORMAT + attr * 4,
                  type | (size << 4) | (stride << 8));
}

uint32_t* pushProbeCube(uint32_t* p);
void endProbeCube();
bool pendingCube = false;  // the next inline draw samples the room probe

// A strip bag is chopped into runs of packageSize, each a strip of its own
// (stapip_bag.hpp): sent as one, a triangle appears across every seam. The run
// of the bag being drawn, 0 = all one strip or a list.
u32 stripRun = 0;
struct StripRunScope {
  explicit StripRunScope(u32 run) { stripRun = run; }
  ~StripRunScope() { stripRun = 0; }
};

// The push-buffer words the seams cost, for reservePush.
size_t seamWords(u32 n) {
  return stripRun ? (static_cast<size_t>(n) / stripRun + 1) * 6 : 0;
}

// The vertices of the slice at `first`: up to `most`, never across a seam.
u32 sliceAt(u32 first, u32 most, u32 n) {
  u32 count = std::min(most, n - first);
  if (stripRun) count = std::min(count, stripRun - first % stripRun);
  return count;
}

// Ends the strip and begins the next where the slice at `first` starts a run.
uint32_t* pushSeam(uint32_t* p, GLenum prim, u32 first) {
  if (!stripRun || first == 0 || first % stripRun != 0) return p;
  p = pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END);
  return pb_push1(p, NV097_SET_BEGIN_END, prim + 1);
}

void drawInline(GLenum prim, u32 n, const Vec4* pos,
                const unsigned char* rgba, const float* uv,
                const float* fog = nullptr, DWORD uvSize = 2) {
  if (!fog) pendingFog.on = false;
  const DWORD words = 4 + (uv ? uvSize : 0) + (fog ? 1 : 0);
  // The data plus one method header per 2040-word slice.
  reservePush(static_cast<size_t>(n) * words + n * words / 2040 + seamWords(n) + 64);
  // pbGL's state (textures, blending, depth) as glBegin would send it, then
  // the whole draw in one push-buffer span: every pb_end kicks the GPU's
  // DMA, a register write that costs far more than the words it covers.
  pbgl_state_flush();

  const DWORD stride = words * 4;
  uint32_t* p = pb_begin();
  if (pendingDxt) p = XboxDxt::push(p, *pendingDxt, pendingAlphaKill);
  if (pendingLinear.addr) p = pushLinearTexture(p);
  if (pendingCube) p = pushProbeCube(p);
  p = pushFog(p);
  p = pushFormat(p, kAttrPos, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 3,
                 stride);
  p = pushFormat(p, kAttrColor, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_UB_D3D,
                 4, stride);
  p = pushFormat(p, kAttrFog, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F,
                 fog ? 1 : 0, fog ? stride : 0);
  p = pushFormat(p, kAttrTex0, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F,
                 uv ? uvSize : 0, uv ? stride : 0);
  p = pb_push1(p, NV097_SET_BEGIN_END, prim + 1);  // GL prim + 1, as pbGL
  const u32 perSlice = 2040 / words;
  for (u32 first = 0, count = 0; first < n; first += count) {
    count = sliceAt(first, perSlice, n);
    p = pushSeam(p, prim, first);
    pb_push(p++, NV2A_SUPPRESS_COMMAND_INCREMENT(NV097_INLINE_ARRAY),
            count * words);
    for (u32 i = first; i < first + count; i++) {
      std::memcpy(p, pos[i].xyzw, 12);
      p += 3;
      const unsigned char* c = &rgba[i * 4];
      *p++ = static_cast<uint32_t>(c[2]) | (static_cast<uint32_t>(c[1]) << 8) |
             (static_cast<uint32_t>(c[0]) << 16) |
             (static_cast<uint32_t>(c[3]) << 24);
      if (fog) std::memcpy(p++, &fog[i], 4);
      if (uv) {
        std::memcpy(p, &uv[i * uvSize], uvSize * 4);
        p += uvSize;
      }
    }
  }
  p = pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END);
  p = pushFormat(p, kAttrPos, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 0, 0);
  p = pushFormat(p, kAttrColor, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 0,
                 0);
  p = pushFormat(p, kAttrTex0, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 0, 0);
  p = pushFormat(p, kAttrFog, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 0, 0);
  p = endFog(p);
  pb_end(p);
  endPendingTexture();
  if (pendingCube) endProbeCube();
  frameVerts += n;
}

// --- Bump mapping (docs/xbox-target.md, "Bump mapping"). One light (the
// first dynamic light on the bag: the flashlight or a lamp) is added per
// pixel through the texture's normal map instead of per vertex. Per vertex
// the CPU hands over a light vector in the triangle's tangent space: the
// light's direction along the surface in x, y and 1 in z, all scaled by the
// light's cone x falloff, as the specular colour (0..255 = -1..1; the fixed
// pipeline does not pass specular alpha through). The combiners do, per
// pixel:
//   colour = base * (vertex colour + light colour * max(N.V, 0)) * 2
// with N the normal map's texel: a flat texel gets exactly the PS2's light,
// relief catches more or less of it. Texture unit 1 holds the normal map, read
// with the same UVs as unit 0.
const XboxDxt::Texture* pendingNormalMap = nullptr;
float pendingBumpColor[3] = {0, 0, 0};  // light colour, 0..1 of the half scale

// Register-combiner words: an input is source (4 bits), alpha (1 bit) and
// mapping (3 bits); A is the top byte.
constexpr DWORD kRcZero = 0x0, kRcC0 = 0x1, kRcV0 = 0x4, kRcV1 = 0x5,
                kRcT0 = 0x8, kRcT1 = 0x9, kRcSpare0 = 0xC;
constexpr DWORD kMapUnsigned = 0, kMapInvert = 1, kMapExpand = 2;
constexpr DWORD rcIn(DWORD src, bool alpha, DWORD map) {
  return src | (alpha ? 0x10u : 0u) | (map << 5);
}
constexpr DWORD rcInputs(DWORD a, DWORD b, DWORD c, DWORD d) {
  return (a << 24) | (b << 16) | (c << 8) | d;
}

uint32_t* pushBumpCombiner(uint32_t* p) {
  const DWORD one = rcIn(kRcZero, false, kMapInvert);
  // Stage 0: spare0.rgb = expand(T1) . expand(V1) (N.L, all three
  // channels); spare0.a = T0.a * V0.a * 2 (the GS's alpha modulate).
  p = pb_push1(p, NV097_SET_COMBINER_COLOR_ICW + 0,
               rcInputs(rcIn(kRcT1, false, kMapExpand),
                        rcIn(kRcV1, false, kMapExpand), 0, 0));
  p = pb_push1(p, NV097_SET_COMBINER_COLOR_OCW + 0,
               NvMask(NV097_SET_COMBINER_COLOR_OCW_AB_DST, kRcSpare0) |
                   NvMask(NV097_SET_COMBINER_COLOR_OCW_AB_DOT_ENABLE, 1));
  p = pb_push1(p, NV097_SET_COMBINER_ALPHA_ICW + 0,
               rcInputs(rcIn(kRcT0, true, kMapUnsigned),
                        rcIn(kRcV0, true, kMapUnsigned), 0, 0));
  p = pb_push1(p, NV097_SET_COMBINER_ALPHA_OCW + 0,
               NvMask(NV097_SET_COMBINER_ALPHA_OCW_AB_DST, kRcSpare0) |
                   NvMask(NV097_SET_COMBINER_ALPHA_OCW_OP, 2));  // x2
  // Stage 1: spare0.rgb = max(N.L, 0) * C0 + V0 (the unsigned read of
  // spare0 clamps it at 0).
  p = pb_push1(p, NV097_SET_COMBINER_COLOR_ICW + 4,
               rcInputs(rcIn(kRcSpare0, false, kMapUnsigned),
                        rcIn(kRcC0, false, kMapUnsigned),
                        rcIn(kRcV0, false, kMapUnsigned), one));
  p = pb_push1(p, NV097_SET_COMBINER_COLOR_OCW + 4,
               NvMask(NV097_SET_COMBINER_COLOR_OCW_SUM_DST, kRcSpare0));
  // Stage 2: spare0.rgb = spare0 * T0 * 2.
  p = pb_push1(p, NV097_SET_COMBINER_COLOR_ICW + 8,
               rcInputs(rcIn(kRcSpare0, false, kMapUnsigned),
                        rcIn(kRcT0, false, kMapUnsigned), 0, 0));
  p = pb_push1(p, NV097_SET_COMBINER_COLOR_OCW + 8,
               NvMask(NV097_SET_COMBINER_COLOR_OCW_AB_DST, kRcSpare0) |
                   NvMask(NV097_SET_COMBINER_COLOR_OCW_OP, 2));
  for (DWORD s = 1; s < 3; s++) {  // alpha: spare0.a kept from stage 0
    p = pb_push1(p, NV097_SET_COMBINER_ALPHA_ICW + s * 4, 0);
    p = pb_push1(p, NV097_SET_COMBINER_ALPHA_OCW + s * 4, 0);
  }
  const DWORD c0 = 0xFF000000u |
                   (static_cast<DWORD>(pendingBumpColor[0] * 255.0F) << 16) |
                   (static_cast<DWORD>(pendingBumpColor[1] * 255.0F) << 8) |
                   static_cast<DWORD>(pendingBumpColor[2] * 255.0F);
  p = pb_push1(p, NV097_SET_COMBINER_FACTOR0, c0);
  p = pb_push1(p, NV097_SET_COMBINER_CONTROL,
               NvMask(NV097_SET_COMBINER_CONTROL_FACTOR0,
                      NV097_SET_COMBINER_CONTROL_FACTOR0_SAME_FACTOR_ALL) |
                   NvMask(NV097_SET_COMBINER_CONTROL_FACTOR1,
                          NV097_SET_COMBINER_CONTROL_FACTOR1_SAME_FACTOR_ALL) |
                   NvMask(NV097_SET_COMBINER_CONTROL_ITERATION_COUNT, 3));
  // Final combiner: out = spare0 (pushFog replaces CW0 when fogged).
  p = pb_push1(p, NV097_SET_COMBINER_SPECULAR_FOG_CW0,
               NvMask(NV097_SET_COMBINER_SPECULAR_FOG_CW0_D_SOURCE, kRcSpare0));
  p = pb_push1(p, NV097_SET_COMBINER_SPECULAR_FOG_CW1,
               NvMask(NV097_SET_COMBINER_SPECULAR_FOG_CW1_G_SOURCE, kRcSpare0) |
                   NvMask(NV097_SET_COMBINER_SPECULAR_FOG_CW1_G_ALPHA, 1));
  p = pb_push1(p, NV097_SET_SHADER_STAGE_PROGRAM,
               NvMask(NV097_SET_SHADER_STAGE_PROGRAM_STAGE0, 1) |  // 2D
                   NvMask(NV097_SET_SHADER_STAGE_PROGRAM_STAGE1, 1));
  return p;
}

// After a bump draw: unit 1 off again (pbGL believes it is), and pbGL's own
// combiner back at its next flush (a texenv change marks it dirty).
void endBump() {
  uint32_t* p = pb_begin();
  p = pb_push1(p, NV097_SET_TEXTURE_CONTROL0 + 64, 0);
  pb_end(p);
  const GLfloat kick[4] = {1.0F / 255.0F, 0.0F, 0.0F, 0.0F};
  const GLfloat none[4] = {0.0F, 0.0F, 0.0F, 0.0F};
  glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, kick);
  glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, none);
  pendingNormalMap = nullptr;
}

// A bump-mapped draw: position (0), colour (3), light vector + falloff
// (4, specular), fog (5, optional), UV for both units (9, 10).
void drawInlineBump(GLenum prim, u32 n, const Vec4* pos,
                    const unsigned char* rgba, const unsigned char* light,
                    const float* uv, const float* fog) {
  if (!fog) pendingFog.on = false;
  const DWORD words = 9 + (fog ? 1 : 0);
  reservePush(static_cast<size_t>(n) * words + n * words / 2040 + seamWords(n) + 128);
  pbgl_state_flush();
  const DWORD stride = words * 4;
  constexpr DWORD kAttrSpecular = 4, kAttrTex1 = 10;
  uint32_t* p = pb_begin();
  if (pendingDxt) p = XboxDxt::push(p, *pendingDxt, pendingAlphaKill);
  p = XboxDxt::push(p, *pendingNormalMap, false, 1);
  p = pushBumpCombiner(p);
  p = pushFog(p);
  p = pushFormat(p, kAttrPos, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 3,
                 stride);
  p = pushFormat(p, kAttrColor, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_UB_D3D,
                 4, stride);
  p = pushFormat(p, kAttrSpecular,
                 NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_UB_D3D, 4, stride);
  p = pushFormat(p, kAttrFog, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F,
                 fog ? 1 : 0, fog ? stride : 0);
  p = pushFormat(p, kAttrTex0, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 2,
                 stride);
  p = pushFormat(p, kAttrTex1, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 2,
                 stride);
  p = pb_push1(p, NV097_SET_BEGIN_END, prim + 1);
  const u32 perSlice = 2040 / words;
  auto bgra = [](const unsigned char* c) {
    return static_cast<uint32_t>(c[2]) | (static_cast<uint32_t>(c[1]) << 8) |
           (static_cast<uint32_t>(c[0]) << 16) |
           (static_cast<uint32_t>(c[3]) << 24);
  };
  for (u32 first = 0, count = 0; first < n; first += count) {
    count = sliceAt(first, perSlice, n);
    p = pushSeam(p, prim, first);
    pb_push(p++, NV2A_SUPPRESS_COMMAND_INCREMENT(NV097_INLINE_ARRAY),
            count * words);
    for (u32 i = first; i < first + count; i++) {
      std::memcpy(p, pos[i].xyzw, 12);
      p += 3;
      *p++ = bgra(&rgba[i * 4]);
      *p++ = bgra(&light[i * 4]);
      if (fog) std::memcpy(p++, &fog[i], 4);
      std::memcpy(p, &uv[i * 2], 8);
      std::memcpy(p + 2, &uv[i * 2], 8);
      p += 4;
    }
  }
  p = pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END);
  for (DWORD attr : {kAttrPos, kAttrColor, kAttrSpecular, kAttrFog, kAttrTex0,
                     kAttrTex1})
    p = pushFormat(p, attr, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 0, 0);
  p = endFog(p);
  pb_end(p);
  endBump();
  endPendingTexture();
  frameVerts += n;
  frameBumps++;
}


// --- GPU lighting (docs/xbox-target.md, "Vertex program"). Lit bags run
// shaders/xbox_lit.vp on the NV2A: the transform and the directional
// lighting the PS2 does on VU1, instead of on the CPU. pbGL drives the
// fixed pipeline, so the program is switched on for the draw and off after.
const uint32_t kLitProgram[] = {
#include "xbox_lit.inl"
};
const uint32_t kSkinProgram[] = {
#include "xbox_skin.inl"
};
constexpr DWORD kAttrWeight = 1, kAttrNormal = 2, kAttrJoints = 4;
constexpr DWORD kLitConstants = 15;  // c[0]..c[14], see xbox_lit.vp
// Program memory holds 136 instructions: the lit program from 0, the
// skinning one from kSkinStart.
constexpr DWORD kSkinStart = 40;
static_assert(sizeof(kLitProgram) / 16 <= kSkinStart, "lit program too long");
static_assert(kSkinStart + sizeof(kSkinProgram) / 16 <= 136,
              "skin program too long");
// xbox_skin.vp: the joints' rows from constant slot 32, the lighting in
// c[81]..c[95] (slots 177..191).
constexpr DWORD kSkinJointSlot = 32, kSkinLitSlot = 177;

uint32_t* loadProgram(uint32_t* p, const uint32_t* code, size_t bytes,
                      DWORD start) {
  p = pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_LOAD, start);
  pb_end(p);
  for (size_t i = 0; i < bytes / 16; i++) {
    p = pb_begin();
    pb_push(p++, NV097_SET_TRANSFORM_PROGRAM, 4);
    std::memcpy(p, &code[i * 4], 16);
    p += 4;
    pb_end(p);
  }
  return pb_begin();
}

void loadLitProgram() {
  uint32_t* p = pb_begin();
  p = pb_push1(p, NV097_SET_TRANSFORM_EXECUTION_MODE,
               NvMask(NV097_SET_TRANSFORM_EXECUTION_MODE_MODE,
                    NV097_SET_TRANSFORM_EXECUTION_MODE_MODE_PROGRAM) |
                   NvMask(NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE,
                        NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE_PRIV));
  p = pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_CXT_WRITE_EN, 0);
  p = loadProgram(p, kLitProgram, sizeof(kLitProgram), 0);
  p = loadProgram(p, kSkinProgram, sizeof(kSkinProgram), kSkinStart);
  p = pb_push1(p, NV097_SET_TRANSFORM_EXECUTION_MODE,
               NvMask(NV097_SET_TRANSFORM_EXECUTION_MODE_MODE,
                    NV097_SET_TRANSFORM_EXECUTION_MODE_MODE_FIXED) |
                   NvMask(NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE,
                        NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE_PRIV));
  pb_end(p);
}

uint32_t* pushConstants(uint32_t* p, DWORD slot, const float* c, DWORD n);

// Position (attribute 0), normal (attribute 2) and, when textured, UV
// (attribute 9) as an inline array, drawn by the lit program with `c`
// (kLitConstants x 4 floats) as its constants.
void drawInlineLit(GLenum prim, u32 n, const Vec4* pos, const Vec4* nrm,
                   const float* uv, const float* c) {
  const DWORD words = uv ? 8 : 6;
  reservePush(static_cast<size_t>(n) * words + n * words / 2040 + seamWords(n) + 160);
  pbgl_state_flush();  // textures, blending, depth: what glBegin would send
  const DWORD stride = words * 4;
  uint32_t* p = pb_begin();
  if (pendingDxt) p = XboxDxt::push(p, *pendingDxt, pendingAlphaKill);
  p = pushFog(p);
  p = pushFormat(p, kAttrPos, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 3,
                 stride);
  p = pushFormat(p, kAttrNormal, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 3,
                 stride);
  p = pushFormat(p, kAttrTex0, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F,
                 uv ? 2 : 0, uv ? stride : 0);
  p = pb_push1(p, NV097_SET_TRANSFORM_EXECUTION_MODE,
               NvMask(NV097_SET_TRANSFORM_EXECUTION_MODE_MODE,
                    NV097_SET_TRANSFORM_EXECUTION_MODE_MODE_PROGRAM) |
                   NvMask(NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE,
                        NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE_PRIV));
  p = pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_START, 0);
  // vp20's c[0] is constant slot 96 (the first 96 belong to the fixed
  // pipeline in the privileged range).
  // SET_TRANSFORM_CONSTANT is a 32-word method window: past it the words
  // land in the next methods (back-light colours). The load cursor moves on
  // by itself, so send 8 constants per burst.
  p = pushConstants(p, 96, c, kLitConstants);
  p = pb_push1(p, NV097_SET_BEGIN_END, prim + 1);  // GL prim + 1, as pbGL
  const u32 perSlice = 2040 / words;
  for (u32 first = 0, count = 0; first < n; first += count) {
    count = sliceAt(first, perSlice, n);
    p = pushSeam(p, prim, first);
    pb_push(p++, NV2A_SUPPRESS_COMMAND_INCREMENT(NV097_INLINE_ARRAY),
            count * words);
    for (u32 i = first; i < first + count; i++) {
      std::memcpy(p, pos[i].xyzw, 12);
      std::memcpy(p + 3, nrm[i].xyzw, 12);
      p += 6;
      if (uv) {
        std::memcpy(p, &uv[i * 2], 8);
        p += 2;
      }
    }
  }
  p = pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END);
  p = pb_push1(p, NV097_SET_TRANSFORM_EXECUTION_MODE,
               NvMask(NV097_SET_TRANSFORM_EXECUTION_MODE_MODE,
                    NV097_SET_TRANSFORM_EXECUTION_MODE_MODE_FIXED) |
                   NvMask(NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE,
                        NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE_PRIV));
  p = pushFormat(p, kAttrPos, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 0, 0);
  p = pushFormat(p, kAttrNormal, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 0,
                 0);
  p = pushFormat(p, kAttrTex0, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 0, 0);
  p = endFog(p);
  pb_end(p);
  endPendingTexture();
  frameVerts += n;
}

// Constants from `slot` on, in bursts that fit the 32-word method window.
uint32_t* pushConstants(uint32_t* p, DWORD slot, const float* c, DWORD n) {
  p = pb_push1(p, NV097_SET_TRANSFORM_CONSTANT_LOAD, slot);
  for (DWORD done = 0; done < n * 4;) {
    const DWORD words = std::min<DWORD>(32, n * 4 - done);
    pb_push(p++, NV097_SET_TRANSFORM_CONSTANT, words);
    std::memcpy(p, c + done, words * 4);
    p += words;
    done += words;
  }
  return p;
}

// A skinned part (platform/xbox_skin.hpp) through xbox_skin.vp: position,
// weights, normal, joint slots (attributes 0, 1, 2, 4: 12 words prepared
// once per model) and the uv (attribute 9). `c` is the lit program's 15
// constants, sent to c[81]..c[95].
void drawInlineSkin(GLenum prim, u32 n, const XboxSkin::DrawPart& part,
                    const float* uv, const float* c) {
  const DWORD words = uv ? 14 : 12;
  reservePush(static_cast<size_t>(n) * words + n * words / 2040 + seamWords(n) +
              part.joints * 12 + 220);
  pbgl_state_flush();
  const DWORD stride = words * 4;
  uint32_t* p = pb_begin();
  if (pendingDxt) p = XboxDxt::push(p, *pendingDxt, pendingAlphaKill);
  p = pushFog(p);
  p = pushFormat(p, kAttrPos, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 3,
                 stride);
  p = pushFormat(p, kAttrWeight, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 4,
                 stride);
  p = pushFormat(p, kAttrNormal, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 3,
                 stride);
  p = pushFormat(p, kAttrJoints, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_S32K,
                 4, stride);
  p = pushFormat(p, kAttrTex0, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F,
                 uv ? 2 : 0, uv ? stride : 0);
  p = pb_push1(p, NV097_SET_TRANSFORM_EXECUTION_MODE,
               NvMask(NV097_SET_TRANSFORM_EXECUTION_MODE_MODE,
                    NV097_SET_TRANSFORM_EXECUTION_MODE_MODE_PROGRAM) |
                   NvMask(NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE,
                        NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE_PRIV));
  p = pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_START, kSkinStart);
  p = pushConstants(p, kSkinJointSlot, part.jointRows, part.joints * 3);
  p = pushConstants(p, kSkinLitSlot, c, kLitConstants);
  p = pb_push1(p, NV097_SET_BEGIN_END, prim + 1);
  const u32 perSlice = 2040 / words;
  for (u32 first = 0, count = 0; first < n; first += count) {
    count = sliceAt(first, perSlice, n);
    p = pushSeam(p, prim, first);
    pb_push(p++, NV2A_SUPPRESS_COMMAND_INCREMENT(NV097_INLINE_ARRAY),
            count * words);
    for (u32 i = first; i < first + count; i++) {
      std::memcpy(p, &part.vertexWords[static_cast<size_t>(i) * 12], 48);
      p += 12;
      if (uv) {
        std::memcpy(p, &uv[i * 2], 8);
        p += 2;
      }
    }
  }
  p = pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END);
  p = pb_push1(p, NV097_SET_TRANSFORM_EXECUTION_MODE,
               NvMask(NV097_SET_TRANSFORM_EXECUTION_MODE_MODE,
                    NV097_SET_TRANSFORM_EXECUTION_MODE_MODE_FIXED) |
                   NvMask(NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE,
                        NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE_PRIV));
  for (DWORD attr : {kAttrPos, kAttrWeight, kAttrNormal, kAttrJoints, kAttrTex0})
    p = pushFormat(p, attr, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 0, 0);
  p = endFog(p);
  pb_end(p);
  endPendingTexture();
  frameVerts += n;
}

// --- Room probe (docs/xbox-target.md, "Shiny surfaces and the room
// probe"). Reflective materials' env bags (the PS2's sphere-mapped pass)
// sample a cube map of the room instead. Each frame one of its six faces is
// redrawn from the camera at 128x128: every main-view bag that falls in the
// face is drawn a second time into a small surface of its own (colour and
// depth), and after the swap the CPU swizzles that face into the cube. An
// env vertex sends its reflection vector (camera to vertex, mirrored about
// the normal) as a 3D texture coordinate: across a flat floor that vector
// changes linearly, so the per-pixel lookup is a true mirror direction. The
// probe only runs while env bags are drawn (and for 2 s after), and until
// all six faces exist they keep the sphere map. TYRA_XBOX_PROBE=0 = off.
#if !defined(TYRA_XBOX_PROBE)
#define TYRA_XBOX_PROBE 1
#endif
constexpr int kProbeSize = 128;
constexpr DWORD kProbePitch = kProbeSize * 4;
constexpr DWORD kProbeFaceBytes = kProbePitch * kProbeSize;
constexpr unsigned long kProbeLinger = 120;  // frames after the last env bag
struct RoomProbe {
  void* color = nullptr;  // linear A8R8G8B8 surface a face draws into
  void* depth = nullptr;  // its Z24S8
  void* cube = nullptr;   // six swizzled faces: +X -X +Y -Y +Z -Z
  unsigned faces = 0;     // a bit per face captured (63 = ready)
  int face = -1;          // the face drawn this frame, -1 = none
  int next = 0;
  bool begun = false;     // this frame's face cleared, its camera fixed
  bool failed = false;    // no memory: sphere maps stay
  float eye[3] = {0.0F, 0.0F, 0.0F};
  float clip[16];         // world -> the face's GL clip space
  unsigned long frame = 0, wantedAt = 0;
  Color clear;
  // Where the game put its own reflection camera (the PS2's probe, on the
  // reflective object): the eye of the last draw into the env target.
  float aim[3] = {0.0F, 0.0F, 0.0F};
  unsigned long aimAt = 0;
  float camera[3] = {0.0F, 0.0F, 0.0F};  // the real camera this frame
  // Floor mode: when every live reflective surface drawn last frame was
  // one flat, level floor below the camera, the probe sits at the camera
  // mirrored under that floor. A cube there looked up with the reflection
  // vector is the exact mirror image of the room; everything at or below
  // the floor is left out of its faces (the floor would hide the room).
  bool floor = false;            // this frame's faces are floor mode
  float floorY = 0.0F;
  int floorSeen = 0;             // last frame: 1 one floor, -1 anything else
  float floorSeenY = 0.0F;
  unsigned long floorFrame = 0;  // the frame floorSeen speaks of
};
struct TargetEye {
  float eye[3];
  unsigned long frame;
};
std::unordered_map<unsigned int, TargetEye> targetEyes;
RoomProbe probe;
unsigned long frameProbeVerts = 0;
unsigned long frameMaskDraws = 0;  // shadow-volume bags (alphaMask)
unsigned long postFxFrames = 0;    // frames with bloom / grading drawn
unsigned long hazeBoxes = 0;       // heat-haze boxes drawn
// The main camera's view-projection, kept from this frame's 3D draws: the
// engine asserts if asked for it on a frame with no camera (boot splash).
float frameViewProj[16];
bool frameViewProjSet = false;
// Bloom's two 1/8-size buffers ("Post effects" below).
struct PostBuffers {
  void* low[2] = {nullptr, nullptr};
  void* depth = nullptr;  // never used: a surface needs one
  int w = 0, h = 0;
  DWORD pitch = 0;
  bool failed = false;
} post;
// The shadow mask's state (see the mask section above drawStaticBag).
enum class MaskMode { Colour, Convex, Count };
MaskMode maskMode = MaskMode::Colour;
DWORD stencilRef = 0xFFFFFFFFu;  // what the GPU holds; unknown at first
bool stencilOn = false;          // a bag left the stencil test running
bool maskGate = false;           // this bag is gated (probe redraws drop it)

// Each face's major axis and its texture s and t directions (the GL/D3D
// cube-map convention: s = sc / |ma|, t = tc / |ma|, t growing down rows).
constexpr float kFaceAxes[6][3][3] = {
    {{1, 0, 0}, {0, 0, -1}, {0, -1, 0}},   // +X
    {{-1, 0, 0}, {0, 0, 1}, {0, -1, 0}},   // -X
    {{0, 1, 0}, {1, 0, 0}, {0, 0, 1}},     // +Y
    {{0, -1, 0}, {1, 0, 0}, {0, 0, -1}},   // -Y
    {{0, 0, 1}, {1, 0, 0}, {0, -1, 0}},    // +Z
    {{0, 0, -1}, {-1, 0, 0}, {0, -1, 0}},  // -Z
};

bool probeReady() { return TYRA_XBOX_PROBE && probe.faces == 63; }

void probeStartFrame(const Color& clear) {
  probe.frame++;
  probe.begun = false;
  probe.face = -1;
  if (!TYRA_XBOX_PROBE || probe.failed || !probe.wantedAt ||
      probe.frame - probe.wantedAt > kProbeLinger)
    return;
  if (!probe.color) {
    auto alloc = [](SIZE_T bytes) {
      return MmAllocateContiguousMemoryEx(bytes, 0, 0x03FFAFFF, 0x1000,
                                          PAGE_WRITECOMBINE | PAGE_READWRITE);
    };
    probe.color = alloc(kProbeFaceBytes);
    probe.depth = alloc(kProbeFaceBytes);
    probe.cube = alloc(kProbeFaceBytes * 6);
    if (!probe.color || !probe.depth || !probe.cube) {
      for (void* m : {probe.color, probe.depth, probe.cube})
        if (m) MmFreeContiguousMemory(m);
      probe.color = probe.depth = probe.cube = nullptr;
      probe.failed = true;
      printf("TyraX Xbox: no memory for the room probe, sphere maps stay\n");
      return;
    }
  }
  // Floor mode or room mode, from what the last frame's reflective
  // surfaces were (the faces refill over the next six frames).
  probe.floor = probe.floorSeen > 0 && probe.floorFrame + 1 == probe.frame;
  probe.floorY = probe.floorSeenY;
  probe.floorSeen = 0;
  probe.floorFrame = probe.frame;
  probe.face = probe.next;
  probe.next = (probe.next + 1) % 6;
  // Floors never look down: their -Y face is skipped (0x3F still means
  // "ready"; it holds the clear colour).
  if (probe.floor && probe.face == 3) {
    probe.faces |= 1u << 3;
    probe.face = probe.next;
    probe.next = (probe.next + 1) % 6;
  }
  probe.clear = clear;
}

void probeTarget() {
  targetSurface(reinterpret_cast<DWORD>(probe.color),
                    reinterpret_cast<DWORD>(probe.depth), kProbeSize,
                    kProbeSize, kProbePitch, kProbePitch, kProbeSize, 0);
  // As beginTarget: pbGL counts viewport rows from the bottom, so this is
  // the surface's first rows; the scissor is the real clip.
  glViewport(0, kHeight - kProbeSize, kProbeSize, kProbeSize);
  glScissor(0, kHeight - kProbeSize, kProbeSize, kProbeSize);
  glEnable(GL_SCISSOR_TEST);
  // The probe has no shadow mask: gated light passes land ungated there.
  if (maskGate) glDisable(GL_STENCIL_TEST);
}

void probeBack() {
  if (aa.color) {
    targetFrame();
  } else {
    targetBackSurface();  // the colour and pbkit's own depth again
  }
  frameWindow();
  if (maskGate) glEnable(GL_STENCIL_TEST);
}

// At the start of a frame with a face to draw: the camera's position (or
// its mirror image under the floor) becomes the probe's; the face is cleared.
void probeBegin(const float* view, float nearZ, float farZ) {
  probe.begun = true;
  for (int j = 0; j < 3; j++)
    probe.camera[j] = -(view[j * 4 + 0] * view[12] +
                        view[j * 4 + 1] * view[13] +
                        view[j * 4 + 2] * view[14]);
  const bool aimed = probe.aimAt && probe.frame - probe.aimAt < 30;
  for (int j = 0; j < 3; j++)
    probe.eye[j] = aimed ? probe.aim[j]
                         : -(view[j * 4 + 0] * view[12] +
                             view[j * 4 + 1] * view[13] +
                             view[j * 4 + 2] * view[14]);
  if (probe.floor && !aimed) probe.eye[1] = 2.0F * probe.floorY - probe.eye[1];
  // GL clip from d = world - eye: x = sc.d, y = -tc.d (row 0 = NDC top),
  // z = A ma.d + B, w = ma.d: a 90-degree frustum down the face's axis.
  const float a = (farZ + nearZ) / (farZ - nearZ);
  const float b = -2.0F * farZ * nearZ / (farZ - nearZ);
  const auto& ax = kFaceAxes[probe.face];
  const float* rows[4] = {ax[1], ax[2], ax[0], ax[0]};
  const float scale[4] = {1.0F, -1.0F, a, 1.0F};
  for (int r = 0; r < 4; r++) {
    float off = 0.0F;
    for (int k = 0; k < 3; k++) {
      probe.clip[k * 4 + r] = scale[r] * rows[r][k];
      off -= scale[r] * rows[r][k] * probe.eye[k];
    }
    probe.clip[12 + r] = off + (r == 2 ? b : 0.0F);
  }
  if (probe.floor) {
    // Floor mode: the near plane becomes the floor (an oblique near plane),
    // so what lies under it (terrain, the floor's underside, a room below)
    // is clipped per pixel: z' + w = y - floorY. Along any ray from the
    // probe z'/w then grows with distance, and stays under 1 in a
    // 90-degree face, so nothing is lost to the far plane.
    for (int k = 0; k < 3; k++)
      probe.clip[k * 4 + 2] = (k == 1 ? 1.0F : 0.0F) - probe.clip[k * 4 + 3];
    probe.clip[12 + 2] = -probe.floorY - probe.clip[12 + 3];
  }
  probeTarget();
  setClearRect(kProbeSize, kProbeSize);
  glClearColor(probe.clear.r / 255.0F, probe.clear.g / 255.0F,
               probe.clear.b / 255.0F, 1.0F);
  glDepthMask(GL_TRUE);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
  setClearRect(kWidth, kHeight);
  probeBack();
}

// Does a bag (model-space positions under column-major m) reach this
// frame's face? Its bounding sphere against the face's 90-degree pyramid.
bool probeSees(const Vec4* pos, u32 n, const float* m, const float* view) {
  // A bag centred on the camera is a backdrop that travels with it (a sky
  // dome): seen from the probe it would wrap the probe and hide the room.
  float cam[3];
  for (int j = 0; j < 3; j++)
    cam[j] = -(view[j * 4 + 0] * view[12] + view[j * 4 + 1] * view[13] +
               view[j * 4 + 2] * view[14]);
  const float* eyes[2] = {cam, probe.camera};
  for (const float* c : eyes)
    if (std::fabs(m[12] - c[0]) < 0.01F && std::fabs(m[13] - c[1]) < 0.01F &&
        std::fabs(m[14] - c[2]) < 0.01F)
      return false;
  float lo[3] = {1e30F, 1e30F, 1e30F}, hi[3] = {-1e30F, -1e30F, -1e30F};
  for (u32 i = 0; i < n; i++)
    for (int k = 0; k < 3; k++) {
      lo[k] = std::min(lo[k], pos[i].xyzw[k]);
      hi[k] = std::max(hi[k], pos[i].xyzw[k]);
    }
  float c[3], d[3], r2 = 0.0F, colMax = 0.0F;
  for (int k = 0; k < 3; k++) {
    c[k] = (lo[k] + hi[k]) * 0.5F;
    r2 += (hi[k] - lo[k]) * (hi[k] - lo[k]) * 0.25F;
    colMax = std::max(colMax, m[k * 4] * m[k * 4] + m[k * 4 + 1] * m[k * 4 + 1] +
                                  m[k * 4 + 2] * m[k * 4 + 2]);
  }
  const float r = std::sqrt(r2 * colMax);
  if (probe.floor) {
    // Floor mode: nothing at or under the floor (its world top, exact
    // from the model box) goes into the faces.
    float top = m[13];
    for (int k = 0; k < 3; k++)
      top += std::max(m[k * 4 + 1] * lo[k], m[k * 4 + 1] * hi[k]);
    if (top < probe.floorY + 0.05F) return false;
  }
  for (int j = 0; j < 3; j++)
    d[j] = m[j] * c[0] + m[4 + j] * c[1] + m[8 + j] * c[2] + m[12 + j] -
           probe.eye[j];
  const auto& ax = kFaceAxes[probe.face];
  auto dot = [&](const float* v) { return v[0] * d[0] + v[1] * d[1] + v[2] * d[2]; };
  const float ma = dot(ax[0]), slack = r * 1.4143F;
  return ma > -r && std::fabs(dot(ax[1])) < ma + slack &&
         std::fabs(dot(ax[2])) < ma + slack;
}

// The face's composite for the vertex programs: pbGL's viewport for a
// 128-pixel square x the face's clip x model, as rows (c[0..3]).
void probeComposite(const float* m, float* c) {
  const float h = kProbeSize / 2.0F, zMax = 16777215.0F;
  const float view[16] = {h, 0, 0, 0, 0, -h, 0, 0, 0, 0, zMax / 2.0F, 0,
                          h, h, zMax / 2.0F, 1.0F};
  float vc[16], full[16];
  auto mul = [](const float* a, const float* b, float* out) {
    for (int col = 0; col < 4; col++)
      for (int r = 0; r < 4; r++) {
        float v = 0.0F;
        for (int k = 0; k < 4; k++) v += a[k * 4 + r] * b[col * 4 + k];
        out[col * 4 + r] = v;
      }
  };
  mul(view, probe.clip, vc);
  mul(vc, m, full);
  for (int r = 0; r < 4; r++)
    for (int k = 0; k < 4; k++) c[r * 4 + k] = full[k * 4 + r];
}

// Unit 0 as the cube (six 128x128 swizzled A8R8G8B8 faces), read by the
// texture shader's cube-map program with the draw's 3D coordinates.
uint32_t* pushProbeCube(uint32_t* p) {
  const DWORD format =
      NvMask(NV097_SET_TEXTURE_FORMAT_CONTEXT_DMA, 2) |
      NV097_SET_TEXTURE_FORMAT_CUBEMAP_ENABLE |
      NvMask(NV097_SET_TEXTURE_FORMAT_BORDER_SOURCE,
             NV097_SET_TEXTURE_FORMAT_BORDER_SOURCE_COLOR) |
      NvMask(NV097_SET_TEXTURE_FORMAT_DIMENSIONALITY, 2) |
      NvMask(NV097_SET_TEXTURE_FORMAT_COLOR,
             NV097_SET_TEXTURE_FORMAT_COLOR_SZ_A8R8G8B8) |
      NvMask(NV097_SET_TEXTURE_FORMAT_MIPMAP_LEVELS, 1) |
      NvMask(NV097_SET_TEXTURE_FORMAT_BASE_SIZE_U, 7) |
      NvMask(NV097_SET_TEXTURE_FORMAT_BASE_SIZE_V, 7) |
      NvMask(NV097_SET_TEXTURE_FORMAT_BASE_SIZE_P, 0);
  constexpr DWORD kClamp = 3u | (3u << 8) | (3u << 16);
  const DWORD filter = NvMask(NV097_SET_TEXTURE_FILTER_MIN, 2) |
                       NvMask(NV097_SET_TEXTURE_FILTER_MAG, 2) |
                       NvMask(0x0000E000, 1);
  const DWORD control = NvMask(NV097_SET_TEXTURE_CONTROL0_ENABLE, 1) |
                        NvMask(NV097_SET_TEXTURE_CONTROL0_MAX_LOD_CLAMP, 4095);
  p = pb_push1(p, NV097_SET_TEXTURE_OFFSET,
               reinterpret_cast<DWORD>(probe.cube) & 0x03FFFFFF);
  p = pb_push1(p, NV097_SET_TEXTURE_FORMAT, format);
  p = pb_push1(p, NV097_SET_TEXTURE_PALETTE, 0);
  p = pb_push1(p, NV097_SET_TEXTURE_ADDRESS, kClamp);
  p = pb_push1(p, NV097_SET_TEXTURE_CONTROL0, control);
  p = pb_push1(p, NV097_SET_TEXTURE_FILTER, filter);
  p = pb_push1(p, NV097_SET_SHADER_STAGE_PROGRAM,
               NvMask(NV097_SET_SHADER_STAGE_PROGRAM_STAGE0,
                      NV097_SET_SHADER_STAGE_PROGRAM_STAGE0_CUBE_MAP));
  return p;
}

// pbGL's texture and texture-shader program back at its next draw (a
// texenv change re-sends the combiner and the stage programs).
void endProbeCube() {
  pendingCube = false;
  glBindTexture(GL_TEXTURE_2D, 0);
  const GLfloat kick[4] = {1.0F / 255.0F, 0.0F, 0.0F, 0.0F};
  const GLfloat none[4] = {0.0F, 0.0F, 0.0F, 0.0F};
  glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, kick);
  glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, none);
}

// After the swap (the GPU is idle): this frame's face into the cube.
void probeFinishFrame() {
  if (probe.face < 0 || !probe.begun) return;
  static uint32_t sx[kProbeSize], sy[kProbeSize];
  static bool tables = false;
  if (!tables) {  // the NV2A's square swizzle: x and y bits interleaved
    for (int i = 0; i < kProbeSize; i++) {
      sx[i] = sy[i] = 0;
      for (int b = 0; b < 7; b++) {
        sx[i] |= ((i >> b) & 1u) << (2 * b);
        sy[i] |= ((i >> b) & 1u) << (2 * b + 1);
      }
    }
    tables = true;
  }
  static std::vector<uint32_t> face(kProbeSize * kProbeSize);
  const auto* src = static_cast<const uint32_t*>(probe.color);
  for (int y = 0; y < kProbeSize; y++)
    for (int x = 0; x < kProbeSize; x++)
      face[sx[x] | sy[y]] = src[y * kProbeSize + x] | 0xFF000000u;
  std::memcpy(static_cast<unsigned char*>(probe.cube) +
                  static_cast<size_t>(probe.face) * kProbeFaceBytes,
              face.data(), kProbeFaceBytes);
  probe.faces |= 1u << probe.face;
}

// --- The torch's shadow map (docs/xbox-target.md, "Torch shadow map").
// The camera torch (RendererCore::spot) gets a hardware shadow buffer: each
// frame every opaque bag inside its cone is drawn again, depth only, into a
// 256x256 Z24S8 surface from the torch's point of view (like the room
// probe's redraws). The next frame's beam passes (the additive gobo pools
// the game draws on every receiver the cone touches, told apart by their
// Q = depth along the torch) read that surface on texture unit 1 as a
// depth texture: the NV2A compares each pixel's distance from the torch
// with the stored one, and bilinear filtering on real hardware softens the
// edge (percentage-closer filtering). One frame behind the casters.
#ifndef TYRA_XBOX_TORCH_SHADOW
#define TYRA_XBOX_TORCH_SHADOW 1
#endif
// Unit 1's stage program: 2 (PROJECT3D) compares the texel with r/q;
// 1 (PROJECT2D) on a depth texture compares with 0 in xemu.
constexpr DWORD kTorchStage = 2;
// SHADOW_COMPARE_FUNC takes the GL order (NEVER 0 ... GEQUAL 6, as xemu
// reads it; nxdk's nv_regs.h names 3 GEQUAL, which is LEQUAL there).
constexpr DWORD kTorchCompare = 6;
constexpr int kTorchSize = 256;
constexpr DWORD kTorchPitch = kTorchSize * 4;
constexpr SIZE_T kTorchBytes = static_cast<SIZE_T>(kTorchPitch) * kTorchSize;

struct TorchShadow {
  void* color = nullptr;           // never read: the surface needs one
  void* depth[2] = {nullptr, nullptr};
  int write = 0;                   // depth[write] fills this frame
  bool writing = false;            // casters go into depth[write]
  bool readable = false;           // depth[write ^ 1] holds last frame's
  bool failed = false;
  float clipWrite[16], clipRead[16];   // GL clip (column-major)
  float pos[3], dir[3];                // this frame's torch
  float readPos[3];                    // the torch depth[read] was made from
  float tanA = 1.0F, range = 0.0F;
  unsigned long casters = 0, receivers = 0;
  unsigned beams = 0, beamsLast = 0;   // beam passes this / last frame
  unsigned idleFrames = 0;
  bool casting = false;                // casters go in this frame
} torch;

// GL clip for a light at `o` looking down `d`: perspective x look-at.
void torchClip(const float* o, const float* d, float tanHalf, float nearZ,
               float farZ, float* out) {
  float up[3] = {0.0F, 1.0F, 0.0F};
  if (std::fabs(d[1]) > 0.99F) up[0] = 1.0F, up[1] = 0.0F;
  float sx[3] = {d[1] * up[2] - d[2] * up[1], d[2] * up[0] - d[0] * up[2],
                 d[0] * up[1] - d[1] * up[0]};
  const float sl = std::sqrt(sx[0] * sx[0] + sx[1] * sx[1] + sx[2] * sx[2]);
  for (float& v : sx) v /= sl;
  const float u[3] = {sx[1] * d[2] - sx[2] * d[1], sx[2] * d[0] - sx[0] * d[2],
                      sx[0] * d[1] - sx[1] * d[0]};
  const float f = 1.0F / tanHalf;
  const float a = (farZ + nearZ) / (nearZ - farZ);
  const float b = 2.0F * farZ * nearZ / (nearZ - farZ);
  // Rows of P x V: x = f s.(p-o), y = f u.(p-o), z = -a d.(p-o) + b,
  // w = d.(p-o) (the eye looks down -z, so -z = d).
  const float* rows[4] = {sx, u, d, d};
  const float scale[4] = {f, f, -a, 1.0F};
  for (int r = 0; r < 4; r++) {
    float off = 0.0F;
    for (int k = 0; k < 3; k++) {
      out[k * 4 + r] = scale[r] * rows[r][k];
      off -= scale[r] * rows[r][k] * o[k];
    }
    out[12 + r] = off + (r == 2 ? b : 0.0F);
  }
}

void torchTarget() {
  targetSurface(reinterpret_cast<DWORD>(torch.color),
                    reinterpret_cast<DWORD>(torch.depth[torch.write]),
                    kTorchSize, kTorchSize, kTorchPitch, kTorchPitch,
                    kTorchSize, 0);
  glViewport(0, kHeight - kTorchSize, kTorchSize, kTorchSize);
  glScissor(0, kHeight - kTorchSize, kTorchSize, kTorchSize);
  glEnable(GL_SCISSOR_TEST);
  if (stencilOn) glDisable(GL_STENCIL_TEST);
}

void torchBack() {
  if (aa.color) {
    targetFrame();
  } else {
    targetBackSurface();
  }
  frameWindow();
  if (stencilOn) glEnable(GL_STENCIL_TEST);
}

void torchStartFrame(const RendererCoreSpotLight& spot) {
  // Last frame's map becomes the one to read.
  torch.readable = torch.writing;
  torch.beamsLast = torch.beams;
  torch.beams = 0;
  if (torch.writing) {
    std::memcpy(torch.clipRead, torch.clipWrite, sizeof(torch.clipRead));
    std::memcpy(torch.readPos, torch.pos, sizeof(torch.readPos));
    torch.write ^= 1;
  }
  torch.writing = false;
  if (!TYRA_XBOX_TORCH_SHADOW || torch.failed || !spot.enabled || spot.point ||
      spot.range <= 0.0F || spot.cosCutoff <= 0.05F)
    return;
  if (!torch.color) {
    auto alloc = [](SIZE_T bytes) {
      return MmAllocateContiguousMemoryEx(bytes, 0, 0x03FFAFFF, 0x1000,
                                          PAGE_WRITECOMBINE | PAGE_READWRITE);
    };
    torch.color = alloc(kTorchBytes);
    torch.depth[0] = alloc(kTorchBytes);
    torch.depth[1] = alloc(kTorchBytes);
    if (!torch.color || !torch.depth[0] || !torch.depth[1]) {
      for (void* m : {torch.color, torch.depth[0], torch.depth[1]})
        if (m) MmFreeContiguousMemory(m);
      torch.color = torch.depth[0] = torch.depth[1] = nullptr;
      torch.failed = true;
      printf("TyraX Xbox: no memory for the torch shadow map\n");
      return;
    }
  }
  float dl = std::sqrt(spot.direction.x * spot.direction.x +
                       spot.direction.y * spot.direction.y +
                       spot.direction.z * spot.direction.z);
  if (dl < 1e-6F) return;
  torch.pos[0] = spot.position.x;
  torch.pos[1] = spot.position.y;
  torch.pos[2] = spot.position.z;
#ifdef TYRA_XBOX_TORCH_DEBUG
  // Debug: the map is made 3 m to the side, so the shadows show.
  torch.pos[0] += 3.0F;
#endif
  torch.dir[0] = spot.direction.x / dl;
  torch.dir[1] = spot.direction.y / dl;
  torch.dir[2] = spot.direction.z / dl;
  const float c = std::min(spot.cosCutoff, 0.9999F);
  // A little wider than the cone, so the gobo's soft rim still has a map.
  torch.tanA = std::min(std::sqrt(1.0F - c * c) / c * 1.15F, 8.0F);
  torch.range = spot.range;
  torchClip(torch.pos, torch.dir, torch.tanA, 0.1F, spot.range, torch.clipWrite);
  torch.writing = true;
  // No beam read last frame's map (the pool is off every receiver): keep
  // clearing the map, but redraw the casters only every 8th frame, so a
  // beam that comes back finds a map at most a few frames old.
  torch.idleFrames = torch.beamsLast ? 0 : torch.idleFrames + 1;
  torch.casting = torch.beamsLast || (torch.idleFrames & 7) == 1;
}

// Does a bag (model-space positions under m) reach the torch's cone?
bool torchSees(const Vec4* pos, u32 n, const float* m) {
  if (!torch.casting) return false;
  float lo[3] = {1e30F, 1e30F, 1e30F}, hi[3] = {-1e30F, -1e30F, -1e30F};
  for (u32 i = 0; i < n; i++)
    for (int k = 0; k < 3; k++) {
      lo[k] = std::min(lo[k], pos[i].xyzw[k]);
      hi[k] = std::max(hi[k], pos[i].xyzw[k]);
    }
  float c[3], r2 = 0.0F, colMax = 0.0F;
  for (int k = 0; k < 3; k++) {
    c[k] = (lo[k] + hi[k]) * 0.5F;
    r2 += (hi[k] - lo[k]) * (hi[k] - lo[k]) * 0.25F;
    colMax = std::max(colMax, m[k * 4] * m[k * 4] + m[k * 4 + 1] * m[k * 4 + 1] +
                                  m[k * 4 + 2] * m[k * 4 + 2]);
  }
  const float r = std::sqrt(r2 * colMax);
  // Floors, ceilings and long walls take the beam; they don't cast into it.
  if (r > 4.0F) return false;
  float d[3];
  for (int j = 0; j < 3; j++)
    d[j] = m[j] * c[0] + m[4 + j] * c[1] + m[8 + j] * c[2] + m[12 + j] -
           torch.pos[j];
  const float t = d[0] * torch.dir[0] + d[1] * torch.dir[1] + d[2] * torch.dir[2];
  if (t < -r || t > torch.range + r) return false;
  // Whatever wraps the torch or sits right at it (the player who holds it,
  // a body around the camera) would shadow the whole beam: out, as the
  // game's own shadow volumes leave out casters too close to the light.
  const float dd0 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
  if (dd0 < (r + 0.3F) * (r + 0.3F)) return false;
  const float dd = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
  const float side = std::sqrt(std::max(dd - t * t, 0.0F));
  return side <= std::max(t, 0.0F) * torch.tanA + r * 1.5F;
}

// Casters are kept for the end of the frame and drawn into the map in one
// go: one surface switch a frame (each switch costs, in xemu above all).
struct TorchCast {
  GLenum prim;
  u32 first, n, run;
  float m[16];
};
std::vector<TorchCast> torchCasts;
std::vector<Vec4> torchVerts;

void torchCaster(GLenum prim, u32 n, const Vec4* pos, const float* m) {
  TorchCast c{prim, static_cast<u32>(torchVerts.size()), n, stripRun, {}};
  std::memcpy(c.m, m, sizeof(c.m));
  torchVerts.insert(torchVerts.end(), pos, pos + n);
  torchCasts.push_back(c);
  torch.casters++;
}

// End of frame: clear this frame's map and draw the casters, depth only.
void torchFlush() {
  if (!torch.writing) return;
  static std::vector<unsigned char> white;
  torchTarget();
  setClearRect(kTorchSize, kTorchSize);
  glDepthMask(GL_TRUE);
  glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
  setClearRect(kWidth, kHeight);
  if (!torchCasts.empty()) {
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(torch.clipWrite);
    glMatrixMode(GL_MODELVIEW);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    pendingDxt = nullptr;
    pendingFog.on = false;
    for (const TorchCast& c : torchCasts) {
      if (white.size() < static_cast<size_t>(c.n) * 4)
        white.assign(static_cast<size_t>(c.n) * 4, 255);
      glLoadMatrixf(c.m);
      const StripRunScope runs(c.run);
      drawInline(c.prim, c.n, torchVerts.data() + c.first, white.data(),
                 nullptr);
    }
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  }
  torchCasts.clear();
  torchVerts.clear();
  torchBack();
}

// Is this projective bag a beam pass of this frame's torch? Its Q is the
// depth along the torch (the game's goboST), checked on three vertices.
bool torchBeam(const Vec4* pos, const Vec4* tc, u32 n, const float* m) {
  if (!torch.readable || !torch.writing || n < 3) return false;
  const u32 at[3] = {0, n / 2, n - 1};
  for (u32 i : at) {
    const Vec4& v = pos[i];
    float e[3];
    for (int j = 0; j < 3; j++)
      e[j] = m[j] * v.x + m[4 + j] * v.y + m[8 + j] * v.z + m[12 + j] -
             torch.pos[j];
    const float fwd = std::max(
        e[0] * torch.dir[0] + e[1] * torch.dir[1] + e[2] * torch.dir[2], 0.05F);
    if (std::fabs(tc[i].z - fwd) > 0.03F + 0.03F * fwd) return false;
  }
  return true;
}

// Per vertex, where it lands in last frame's map: (x, y) in texels, z in
// depth-buffer units, all times w (the texture stage divides). The point
// is pulled 2% toward the torch first: the bias that keeps a lit surface
// from shadowing itself.
void torchLookup(const Vec4* pos, u32 n, const float* m, float* out) {
  const float h = kTorchSize / 2.0F, zMax = 16777215.0F;
  const float vp[16] = {h, 0, 0, 0, 0, -h, 0, 0, 0, 0, zMax / 2.0F, 0,
                        h, h, zMax / 2.0F, 1.0F};
  float t[16];
  for (int c = 0; c < 4; c++)
    for (int r = 0; r < 4; r++) {
      float v = 0.0F;
      for (int k = 0; k < 4; k++) v += vp[k * 4 + r] * torch.clipRead[c * 4 + k];
      t[c * 4 + r] = v;
    }
  for (u32 i = 0; i < n; i++) {
    const Vec4& v = pos[i];
    float w[3];
    for (int j = 0; j < 3; j++) {
      const float x = m[j] * v.x + m[4 + j] * v.y + m[8 + j] * v.z + m[12 + j];
      w[j] = torch.readPos[j] + (x - torch.readPos[j]) * 0.98F;
    }
    for (int r = 0; r < 4; r++)
      out[i * 4 + r] = t[r] * w[0] + t[4 + r] * w[1] + t[8 + r] * w[2] + t[12 + r];
  }
}

// Unit 1 reads last frame's map as a depth texture; the combiner multiplies
// the beam (T0 x V0 x 2) by the comparison.
uint32_t* pushTorchShadow(uint32_t* p) {
  constexpr DWORD u = 64;
  const DWORD format =
      NvMask(NV097_SET_TEXTURE_FORMAT_CONTEXT_DMA, 2) |
      NvMask(NV097_SET_TEXTURE_FORMAT_BORDER_SOURCE,
             NV097_SET_TEXTURE_FORMAT_BORDER_SOURCE_COLOR) |
      NvMask(NV097_SET_TEXTURE_FORMAT_DIMENSIONALITY, 2) |
      NvMask(NV097_SET_TEXTURE_FORMAT_COLOR,
             NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_DEPTH_X8_Y24_FIXED) |
      NvMask(NV097_SET_TEXTURE_FORMAT_MIPMAP_LEVELS, 1);
  constexpr DWORD kClamp = 3u | (3u << 8) | (3u << 16);
  const DWORD filter = NvMask(NV097_SET_TEXTURE_FILTER_MIN, 2) |
                       NvMask(NV097_SET_TEXTURE_FILTER_MAG, 2) |
                       NvMask(0x0000E000, 1);
  const DWORD control = NvMask(NV097_SET_TEXTURE_CONTROL0_ENABLE, 1) |
                        NvMask(NV097_SET_TEXTURE_CONTROL0_MAX_LOD_CLAMP, 4095);
  p = pb_push1(p, NV097_SET_TEXTURE_OFFSET + u,
               reinterpret_cast<DWORD>(torch.depth[torch.write ^ 1]) &
                   0x03FFFFFF);
  p = pb_push1(p, NV097_SET_TEXTURE_FORMAT + u, format);
  p = pb_push1(p, NV097_SET_TEXTURE_PALETTE + u, 0);
  p = pb_push1(p, NV097_SET_TEXTURE_ADDRESS + u, kClamp);
  p = pb_push1(p, NV097_SET_TEXTURE_CONTROL0 + u, control);
  p = pb_push1(p, NV097_SET_TEXTURE_CONTROL1 + u, kTorchPitch << 16);
  p = pb_push1(p, NV097_SET_TEXTURE_FILTER + u, filter);
  p = pb_push1(p, NV097_SET_TEXTURE_IMAGE_RECT + u,
               (static_cast<DWORD>(kTorchSize) << 16) | kTorchSize);
  // Lit where the stored depth is at least the pixel's.
  p = pb_push1(p, NV097_SET_SHADOW_COMPARE_FUNC,
               kTorchCompare);
  // Stage 0: spare0 = T0 x V0 x 2 (colour and alpha, the GS modulate).
#ifdef TYRA_XBOX_TORCH_DEBUG
  p = pb_push1(p, NV097_SET_COMBINER_COLOR_ICW + 0,
               rcInputs(rcIn(kRcZero, false, kMapInvert),
                        rcIn(kRcZero, false, kMapInvert), 0, 0));
#else
  p = pb_push1(p, NV097_SET_COMBINER_COLOR_ICW + 0,
               rcInputs(rcIn(kRcT0, false, kMapUnsigned),
                        rcIn(kRcV0, false, kMapUnsigned), 0, 0));
#endif
  p = pb_push1(p, NV097_SET_COMBINER_COLOR_OCW + 0,
               NvMask(NV097_SET_COMBINER_COLOR_OCW_AB_DST, kRcSpare0) |
                   NvMask(NV097_SET_COMBINER_COLOR_OCW_OP, 2));
  p = pb_push1(p, NV097_SET_COMBINER_ALPHA_ICW + 0,
               rcInputs(rcIn(kRcT0, true, kMapUnsigned),
                        rcIn(kRcV0, true, kMapUnsigned), 0, 0));
  p = pb_push1(p, NV097_SET_COMBINER_ALPHA_OCW + 0,
               NvMask(NV097_SET_COMBINER_ALPHA_OCW_AB_DST, kRcSpare0) |
                   NvMask(NV097_SET_COMBINER_ALPHA_OCW_OP, 2));
  // Stage 1: spare0.rgb *= T1 (1 lit, 0 shadowed, between on a filtered
  // edge).
  p = pb_push1(p, NV097_SET_COMBINER_COLOR_ICW + 4,
               rcInputs(rcIn(kRcSpare0, false, kMapUnsigned),
                        rcIn(kRcT1, false, kMapUnsigned), 0, 0));
  p = pb_push1(p, NV097_SET_COMBINER_COLOR_OCW + 4,
               NvMask(NV097_SET_COMBINER_COLOR_OCW_AB_DST, kRcSpare0));
  p = pb_push1(p, NV097_SET_COMBINER_ALPHA_ICW + 4, 0);
  p = pb_push1(p, NV097_SET_COMBINER_ALPHA_OCW + 4, 0);
  p = pb_push1(p, NV097_SET_COMBINER_CONTROL,
               NvMask(NV097_SET_COMBINER_CONTROL_FACTOR0,
                      NV097_SET_COMBINER_CONTROL_FACTOR0_SAME_FACTOR_ALL) |
                   NvMask(NV097_SET_COMBINER_CONTROL_FACTOR1,
                          NV097_SET_COMBINER_CONTROL_FACTOR1_SAME_FACTOR_ALL) |
                   NvMask(NV097_SET_COMBINER_CONTROL_ITERATION_COUNT, 2));
  p = pb_push1(p, NV097_SET_COMBINER_SPECULAR_FOG_CW0,
               NvMask(NV097_SET_COMBINER_SPECULAR_FOG_CW0_D_SOURCE, kRcSpare0));
  p = pb_push1(p, NV097_SET_COMBINER_SPECULAR_FOG_CW1,
               NvMask(NV097_SET_COMBINER_SPECULAR_FOG_CW1_G_SOURCE, kRcSpare0) |
                   NvMask(NV097_SET_COMBINER_SPECULAR_FOG_CW1_G_ALPHA, 1));
  p = pb_push1(p, NV097_SET_SHADER_STAGE_PROGRAM,
               NvMask(NV097_SET_SHADER_STAGE_PROGRAM_STAGE0, 1) |
                   NvMask(NV097_SET_SHADER_STAGE_PROGRAM_STAGE1,
                          kTorchStage));
  return p;
}

// A beam pass: position, colour, fog, S T 0 Q (unit 0), the map lookup
// (unit 1, 4 floats).
void drawInlineTorch(GLenum prim, u32 n, const Vec4* pos,
                     const unsigned char* rgba, const float* uv4,
                     const float* look, const float* fog) {
  if (!fog) pendingFog.on = false;
  const DWORD words = 4 + 4 + 4 + (fog ? 1 : 0);
  reservePush(static_cast<size_t>(n) * words + n * words / 2040 + seamWords(n) + 160);
  pbgl_state_flush();
  const DWORD stride = words * 4;
  constexpr DWORD kAttrTex1 = 10;
  uint32_t* p = pb_begin();
  if (pendingDxt) p = XboxDxt::push(p, *pendingDxt, pendingAlphaKill);
  p = pushTorchShadow(p);
  p = pushFog(p);
  p = pushFormat(p, kAttrPos, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 3,
                 stride);
  p = pushFormat(p, kAttrColor, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_UB_D3D,
                 4, stride);
  p = pushFormat(p, kAttrFog, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F,
                 fog ? 1 : 0, fog ? stride : 0);
  p = pushFormat(p, kAttrTex0, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 4,
                 stride);
  p = pushFormat(p, kAttrTex1, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 4,
                 stride);
  p = pb_push1(p, NV097_SET_BEGIN_END, prim + 1);
  const u32 perSlice = 2040 / words;
  for (u32 first = 0, count = 0; first < n; first += count) {
    count = sliceAt(first, perSlice, n);
    p = pushSeam(p, prim, first);
    pb_push(p++, NV2A_SUPPRESS_COMMAND_INCREMENT(NV097_INLINE_ARRAY),
            count * words);
    for (u32 i = first; i < first + count; i++) {
      std::memcpy(p, pos[i].xyzw, 12);
      p += 3;
      const unsigned char* c = &rgba[i * 4];
      *p++ = static_cast<uint32_t>(c[2]) | (static_cast<uint32_t>(c[1]) << 8) |
             (static_cast<uint32_t>(c[0]) << 16) |
             (static_cast<uint32_t>(c[3]) << 24);
      if (fog) std::memcpy(p++, &fog[i], 4);
      std::memcpy(p, &uv4[i * 4], 16);
      std::memcpy(p + 4, &look[i * 4], 16);
      p += 8;
    }
  }
  p = pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END);
  for (DWORD attr : {kAttrPos, kAttrColor, kAttrFog, kAttrTex0, kAttrTex1})
    p = pushFormat(p, attr, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 0, 0);
  p = endFog(p);
  pb_end(p);
  endBump();  // unit 1 off, pbGL's combiner back
  endPendingTexture();
  frameVerts += n;
  torch.receivers++;
  torch.beams++;
}

void startAa(bool hd);
void resolveAa();
void maskIdle();

}  // namespace

float initWindow(RendererCore*) {
  if (!tyraPcHardwareShadow) return 1.0F;
  if (started) return screenAspect;
  tyraXboxStartPads();
  // The player's own dashboard settings (docs/xbox-target.md, "Video
  // modes"): widescreen, and the HDTV modes the TV takes. 480p needs
  // nothing here: nxdk picks it for 640x480 when it is allowed.
#if defined(TYRA_XBOX_TEST_VIDEO_FLAGS)
  const DWORD video = TYRA_XBOX_TEST_VIDEO_FLAGS;  // stand-in for xemu
#else
  const DWORD video = XVideoGetEncoderSettings();
#endif
  bool hd = false;
#if !defined(TYRA_XBOX_NO_720P)
  if ((video & VIDEO_MODE_720P) && XVideoSetMode(1280, 720, 32, REFRESH_DEFAULT)) {
    kWidth = 1280;
    kHeight = 720;
    hd = true;
  }
#endif
  if (!hd) XVideoSetMode(kWidth, kHeight, 32, REFRESH_DEFAULT);
  const bool wide = hd || (video & VIDEO_WIDESCREEN);
  screenAspect = wide ? 16.0F / 9.0F : 4.0F / 3.0F;
  pb_extra_buffers(1);  // the render-target surface (beginTarget)
  pb_size(kPushBytes);  // before pb_init (in pbgl_init); see reservePush
  // pbgl_init answers 0 on success and a negative code on failure.
  if (const int err = pbgl_init(GL_TRUE)) {
    printf("TyraX Xbox: pbgl_init failed (%d)\n", err);
    std::exit(1);
  }
  pbgl_set_swap_interval(1);  // 60 Hz like an NTSC PS2
  loadLitProgram();
  glViewport(0, 0, kWidth, kHeight);
  startAa(hd);
  const VIDEO_MODE mode = XVideoGetMode();
  printf("TyraX Xbox: video up, %dx%d %s, %s (dashboard flags %08lx), "
         "%dx anti-aliasing\n",
         mode.width, mode.height,
         hd ? "720p" : (video & VIDEO_MODE_480P) ? "480p if the cable allows"
                                                 : "480i",
         wide ? "16:9" : "4:3", static_cast<unsigned long>(video),
         aa.color ? aa.scaleX * aa.scaleY : 1);

  started = true;
  // Above 1.5 the engine turns on its widescreen projection; the draws
  // squeeze it into the buffer for the TV's shape (drawStaticBag's sx), so a
  // 640x480 buffer goes out anamorphic for a 16:9 TV to stretch.
  return screenAspect;
}

void beginFrame(RendererCore* core, const Color& clear) {
  frameViewProjSet = false;
  splitHalf = -1;
  frameWindow();
  probeStartFrame(clear);
  // The probe stands where the camera stood at the end of the last frame
  // (now the view is the real camera's, not a portal's virtual one, and
  // portal passes come early in a frame).
  if (!core->renderer3D.isForeignViewActive()) torchStartFrame(core->spot);
  if (probe.face >= 0 && !core->renderer3D.isForeignViewActive()) {
    const auto& settings = core->getSettings();
    probeBegin(core->renderer3D.getView().data, settings.getNear(),
               std::min(settings.getFar(), 400.0F));
  }
  if (aa.color) targetFrame();  // the swap left pbkit's back buffer bound
  maskIdle();
  glClearColor(clear.r / 255.0F, clear.g / 255.0F, clear.b / 255.0F, 1.0F);
  glDepthMask(GL_TRUE);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
}

void splitView(int half) {
  Vif1Queue::beforeForeignWork();  // recorded draws belong to the last half
  splitHalf = half;
  if (targetSize == 0) frameWindow();
}

void beginTarget(Texture* target, unsigned int address,
                 unsigned int shownAddress, int size, const Color& clear,
                 bool doClear) {
  Vif1Queue::beforeForeignWork();  // pending draws belong to the frame
  maskIdle();
  if (size > kHeight) size = kHeight;
  if (target) shownTargets[target] = shownAddress;
  activeTarget = address;
  targetSize = size;
  // With anti-aliasing the frame has its own depth buffer: the target takes
  // pbkit's (screen-sized, the layout the extra buffer's rows match).
  if (aa.color) targetBackSurface();
  targetExtraBuffer(0);
  // pbGL counts viewport rows from the bottom (GL style): this puts the
  // square in the surface's first rows, where endTarget copies from.
  glViewport(0, kHeight - size, size, size);
  // The viewport only scales and offsets: the NV2A does not clip to it, and
  // the target shares the frame's depth buffer, so whatever the feed drew
  // outside its square would hide the main view. The scissor is the clip.
  glScissor(0, kHeight - size, size, size);
  glEnable(GL_SCISSOR_TEST);
  if (doClear) {
    setClearRect(size, size);
    glClearColor(clear.r / 255.0F, clear.g / 255.0F, clear.b / 255.0F,
                 clear.a >= 128.0F ? 1.0F : clear.a / 128.0F);  // as pc_platform
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    setClearRect(kWidth, kHeight);
  }
}

void endTarget() {
  Vif1Queue::beforeForeignWork();  // the target's draws land in the target
  const int size = targetSize;
  if (size <= 0) return;
  while (pb_busy()) {
  }
  // The surface is A8R8G8B8 (bytes B, G, R, A); the texture wants R, G, B, A.
  const auto* src = reinterpret_cast<const unsigned char*>(pb_extra_buffer(0));
  const DWORD pitch = pb_back_buffer_pitch();
  targetPixels.resize(static_cast<size_t>(size) * size * 4);
  for (int y = 0; y < size; y++) {
    const unsigned char* row = src + static_cast<size_t>(y) * pitch;
    unsigned char* out = &targetPixels[static_cast<size_t>(y) * size * 4];
    for (int x = 0; x < size; x++) {
      out[x * 4 + 0] = row[x * 4 + 2];
      out[x * 4 + 1] = row[x * 4 + 1];
      out[x * 4 + 2] = row[x * 4 + 0];
      out[x * 4 + 3] = 255;
    }
  }
  RenderTarget& t = renderTargets[activeTarget];
  if (!t.tex || t.size != size) {
    glGenTextures(1, &t.tex);
    glBindTexture(GL_TEXTURE_2D, t.tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, size, size, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, targetPixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    t.size = size;
  } else {
    glBindTexture(GL_TEXTURE_2D, t.tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, size, size, GL_RGBA,
                    GL_UNSIGNED_BYTE, targetPixels.data());
  }
  targetFrame();
  frameWindow();
  if (!aa.color) {
    // The target's depth sits in the shared buffer's corner: give the main
    // view back a clean depth and stencil there.
    setClearRect(size, size);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    setClearRect(kWidth, kHeight);
  }
  targetSize = 0;
}

void showTarget(Texture* target, unsigned int shownAddress) {
  if (target) shownTargets[target] = shownAddress;
}

void endFrame(RendererCore*) {
  // The engine records the frame's 3D (Vif1Queue) and plays it at the next
  // "foreign" GS work: on the PS2 a sprite, a mask or the flip. The same
  // here, or a pipelined frame's scene lands after the next frame's clear.
  Vif1Queue::beforeForeignWork();
  maskIdle();
  torchFlush();
  if (aa.color) resolveAa();
  pbgl_swap_buffers();  // waits for the GPU and rewinds the push buffer
  probeFinishFrame();
  for (XboxDxt::Texture& t : dxtGraveyard) XboxDxt::release(&t);
  dxtGraveyard.clear();
  pushHead = pushCursor();
  // Once every 5 s: frame rate and load, for xemu runs and soak logs.
  static unsigned frames = 0;
  static unsigned long verts = 0, rewinds = 0, bumps = 0, probeVerts = 0,
                       maskDraws = 0;
  static DWORD since = GetTickCount();
  frames++;
  verts += frameVerts;
  rewinds += frameRewinds;
  bumps += frameBumps;
  probeVerts += frameProbeVerts;
  maskDraws += frameMaskDraws;
  frameVerts = frameRewinds = frameBumps = frameProbeVerts = frameMaskDraws = 0;
  const DWORD now = GetTickCount();
  if (now - since >= 5000) {
    uint32_t dxtBytes = 0, rgbaBytes = 0, dxtCount = 0;
    XboxDxt::totals(&dxtBytes, &rgbaBytes, &dxtCount);
    printf("TyraX Xbox: %u fps, %lu vertices a frame, %lu push rewinds, "
           "%u DXT textures %u KB (RGBA %u KB), %lu bump draws a frame, "
           "room probe %s (%lu vertices a frame), %lu shadow-mask draws a "
           "frame, torch shadow %s (%lu casters, %lu shadowed beams a frame), "
           "post effects %s (%lu haze boxes a frame)\n",
           frames * 1000 / (now - since), verts / frames, rewinds, dxtCount,
           dxtBytes / 1024, rgbaBytes / 1024, bumps / frames,
           !probeReady() ? (probe.color ? "filling" : "off")
           : probe.floor ? "on, floor mode" : "on",
           probeVerts / frames, maskDraws / frames,
           torch.writing ? "on" : (torch.failed ? "no memory" : "off"),
           torch.casters / frames, torch.receivers / frames,
           post.failed ? "no memory" : (postFxFrames ? "on" : "off"),
           hazeBoxes / frames);
    postFxFrames = hazeBoxes = 0;
    torch.casters = torch.receivers = 0;
    frames = 0;
    verts = rewinds = bumps = probeVerts = maskDraws = 0;
    since = now;
  }
}

namespace {

// The PS2 pixel formats the engine's loaders produce, as RGBA8 (alpha 128 =
// opaque becomes 255). The same conversion as the PC's.
std::vector<unsigned char> toRgba(const Texture* tex) {
  const TextureData* d = tex->core;
  const int w = d->width, h = d->height;
  std::vector<unsigned char> out(static_cast<size_t>(w) * h * 4, 255);
  auto alpha = [](unsigned char a) -> unsigned char {
    return a >= 128 ? 255 : static_cast<unsigned char>(a * 2);
  };
  const unsigned char* src = d->data;
  const unsigned char* clut = tex->clut ? tex->clut->data : nullptr;
  for (int i = 0; i < w * h; i++) {
    unsigned char* o = &out[static_cast<size_t>(i) * 4];
    switch (d->bpp) {
      case bpp32:
        o[0] = src[i * 4];
        o[1] = src[i * 4 + 1];
        o[2] = src[i * 4 + 2];
        o[3] = alpha(src[i * 4 + 3]);
        break;
      case bpp24:
        o[0] = src[i * 3];
        o[1] = src[i * 3 + 1];
        o[2] = src[i * 3 + 2];
        break;
      case bpp8:
      case bpp4: {
        int index = d->bpp == bpp8 ? src[i]
                                   : ((i & 1) ? src[i / 2] >> 4 : src[i / 2] & 15);
        if (d->bpp == bpp8 && (index & 0x18) == 0x08)
          index += 8;
        else if (d->bpp == bpp8 && (index & 0x18) == 0x10)
          index -= 8;
        if (clut) {
          o[0] = clut[index * 4];
          o[1] = clut[index * 4 + 1];
          o[2] = clut[index * 4 + 2];
          o[3] = alpha(clut[index * 4 + 3]);
        }
        break;
      }
      default:
        break;
    }
  }
  return out;
}

GLuint textureFor(Texture* tex) {
  auto shown = shownTargets.find(tex);
  if (shown != shownTargets.end()) {
    auto t = renderTargets.find(shown->second);
    if (t != renderTargets.end() && t->second.tex) return t->second.tex;
  }
  auto it = textures.find(tex);
  if (it != textures.end()) return it->second;
  GLuint id = 0;
  glGenTextures(1, &id);
  glBindTexture(GL_TEXTURE_2D, id);
  if (tex->core && tex->core->data) {
    const auto rgba = toRgba(tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tex->core->width,
                 tex->core->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
  } else {
    const unsigned char white[4 * 4] = {255, 255, 255, 255, 255, 255, 255, 255,
                                        255, 255, 255, 255, 255, 255, 255, 255};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, white);
  }
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  textures[tex] = id;
  return id;
}

// An Xbox-only twin of a texture's source file (docs/xbox-target.md,
// "Textures"): next to `wall.png` the Xbox disc may carry `wall<suffix>.png`
// (from the project's xbox-res/ folder), up to 2048x2048, power-of-two
// sides: `.hd` a sharper copy (UVs are 0..1, so only the detail changes;
// sprites keep the original, their sizes are in its pixels), `.nrm` a
// normal map.
bool loadTwin(const Texture* tex, const char* suffix,
              std::vector<unsigned char>* rgba, int* w, int* h) {
  const std::string& src = tex->sourcePath;
  const size_t dot = src.find_last_of('.');
  const size_t slash = src.find_last_of("/\\");
  if (src.empty() || dot == std::string::npos ||
      (slash != std::string::npos && dot < slash))
    return false;
  const std::string hd = src.substr(0, dot) + suffix + src.substr(dot);
  if (FILE* f = std::fopen(hd.c_str(), "rb")) {
    std::fclose(f);
  } else {
    return false;
  }
  png_image image;
  std::memset(&image, 0, sizeof(image));
  image.version = PNG_IMAGE_VERSION;
  if (!png_image_begin_read_from_file(&image, hd.c_str())) {
    printf("TyraX Xbox: %s: %s\n", hd.c_str(), image.message);
    return false;
  }
  const auto pow2 = [](png_uint_32 v) {
    return v >= 4 && v <= 2048 && !(v & (v - 1));
  };
  if (!pow2(image.width) || !pow2(image.height)) {
    printf("TyraX Xbox: %s is %ux%u, needs power-of-two sides 4..2048\n",
           hd.c_str(), static_cast<unsigned>(image.width),
           static_cast<unsigned>(image.height));
    png_image_free(&image);
    return false;
  }
  image.format = PNG_FORMAT_RGBA;
  rgba->resize(PNG_IMAGE_SIZE(image));
  if (!png_image_finish_read(&image, nullptr, rgba->data(), 0, nullptr)) {
    printf("TyraX Xbox: %s: %s\n", hd.c_str(), image.message);
    png_image_free(&image);
    return false;
  }
  *w = static_cast<int>(image.width);
  *h = static_cast<int>(image.height);
  printf("TyraX Xbox: %s %dx%d (PS2 copy %dx%d)\n", hd.c_str(), *w, *h,
         tex->core ? tex->core->width : 0, tex->core ? tex->core->height : 0);
  return true;
}

// The 3D draws' textures, compressed (xbox_dxt.hpp) unless the build asks
// for the uncompressed path (TYRA_XBOX_RGBA_TEXTURES) or the texture cannot
// be (a render target, a size that is not a power of two).
const XboxDxt::Texture* dxtFor(Texture* tex) {
#if defined(TYRA_XBOX_RGBA_TEXTURES)
  (void)tex;
  return nullptr;
#else
  if (shownTargets.count(tex)) return nullptr;
  auto it = dxtTextures.find(tex);
  if (it != dxtTextures.end())
    return it->second.offset ? &it->second : nullptr;
  XboxDxt::Texture& t = dxtTextures[tex];
  int w = 0, h = 0;
  std::vector<unsigned char> rgba;
  if (loadTwin(tex, ".hd", &rgba, &w, &h)) {
    if (!XboxDxt::make(rgba.data(), w, h, &t)) t = XboxDxt::Texture{};
  }
  if (!t.offset && tex->core && tex->core->data) {
    rgba = toRgba(tex);
    if (!XboxDxt::make(rgba.data(), tex->core->width, tex->core->height, &t))
      t = XboxDxt::Texture{};
  }
  return t.offset ? &t : nullptr;
#endif
}

// A 3D texture's normal map (docs/xbox-target.md, "Bump mapping"):
// `wall.nrm.png` next to `wall.png` (from xbox-res/), tangent space, +Y up
// in the image (OpenGL style), encoded like the colour textures.
std::unordered_map<const Texture*, XboxDxt::Texture> normalMaps;
const XboxDxt::Texture* normalMapFor(const Texture* tex) {
#if defined(TYRA_XBOX_RGBA_TEXTURES)
  (void)tex;
  return nullptr;
#else
  auto it = normalMaps.find(tex);
  if (it != normalMaps.end())
    return it->second.offset ? &it->second : nullptr;
  XboxDxt::Texture& t = normalMaps[tex];
  int w = 0, h = 0;
  std::vector<unsigned char> rgba;
  if (loadTwin(tex, ".nrm", &rgba, &w, &h)) {
    for (size_t i = 3; i < rgba.size(); i += 4) rgba[i] = 255;  // opaque: DXT1
    if (!XboxDxt::make(rgba.data(), w, h, &t)) t = XboxDxt::Texture{};
  }
  return t.offset ? &t : nullptr;
#endif
}

GLuint dxtStandIn() {
  static GLuint id = 0;
  if (id) return id;
  const unsigned char white[16] = {255, 255, 255, 255, 255, 255, 255, 255,
                                   255, 255, 255, 255, 255, 255, 255, 255};
  glGenTextures(1, &id);
  glBindTexture(GL_TEXTURE_2D, id);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               white);
  return id;
}

unsigned char toByte(float v) {
  return static_cast<unsigned char>(std::clamp(v, 0.0F, 255.0F));
}

void startAa(bool hd) {
  if (TYRA_XBOX_AA < 2 || hd) return;  // 720p: no memory or fill rate to spare
  aa.scaleX = 2;
  aa.scaleY = TYRA_XBOX_AA >= 4 ? 2 : 1;
  aa.mode = TYRA_XBOX_AA >= 4
                ? NV097_SET_SURFACE_FORMAT_ANTI_ALIASING_SQUARE_OFFSET_4
                : NV097_SET_SURFACE_FORMAT_ANTI_ALIASING_CENTER_CORNER_2;
  aa.pitch = static_cast<DWORD>(kWidth * aa.scaleX * 4);
  const SIZE_T bytes = static_cast<SIZE_T>(aa.pitch) * kHeight * aa.scaleY;
  // Colour (A8R8G8B8) and depth (Z24S8), both in samples. Contiguous and
  // write-combined like pbkit's own buffers: only the GPU touches them.
  aa.color = MmAllocateContiguousMemoryEx(bytes, 0, 0x03FFAFFF, 0x1000,
                                          PAGE_WRITECOMBINE | PAGE_READWRITE);
  aa.depth = MmAllocateContiguousMemoryEx(bytes, 0, 0x03FFAFFF, 0x1000,
                                          PAGE_WRITECOMBINE | PAGE_READWRITE);
  if (!aa.color || !aa.depth) {
    if (aa.color) MmFreeContiguousMemory(aa.color);
    if (aa.depth) MmFreeContiguousMemory(aa.depth);
    aa = AaSurface();
    printf("TyraX Xbox: no memory for anti-aliasing, drawing without\n");
  }
}

// The anti-aliased frame into pbkit's back buffer: one quad whose every
// pixel samples the exact middle of its samples (2x2 or 2x1), where the
// bilinear filter weighs them all the same.
void resolveAa() {
  targetBackSurface();
  glViewport(0, 0, kWidth, kHeight);
  glDisable(GL_SCISSOR_TEST);
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  glOrtho(0.0, kWidth, kHeight, 0.0, -1.0, 1.0);
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  glEnable(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, dxtStandIn());  // the real one: pushLinearTexture
  glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glDisable(GL_ALPHA_TEST);
  glDisable(GL_BLEND);
  const float w = static_cast<float>(kWidth), h = static_cast<float>(kHeight);
  const float u = w * aa.scaleX, v = h * aa.scaleY;
  const Vec4 pos[4] = {Vec4(0.0F, 0.0F, 0.0F, 1.0F), Vec4(w, 0.0F, 0.0F, 1.0F),
                       Vec4(w, h, 0.0F, 1.0F), Vec4(0.0F, h, 0.0F, 1.0F)};
  const unsigned char white[16] = {255, 255, 255, 255, 255, 255, 255, 255,
                                   255, 255, 255, 255, 255, 255, 255, 255};
  const float uv[8] = {0.0F, 0.0F, u, 0.0F, u, v, 0.0F, v};
  pendingLinear = {reinterpret_cast<DWORD>(aa.color),
                   static_cast<DWORD>(kWidth * aa.scaleX),
                   static_cast<DWORD>(kHeight * aa.scaleY), aa.pitch};
  drawInline(GL_QUADS, 4, pos, white, uv);
  endPendingTexture();
  glDepthMask(GL_TRUE);
}

// --- Post effects (docs/xbox-target.md, "Glow and colour grading"): the
// PS2's bloom and grading (RendererCorePostFx) redone as NV2A blits. The
// frame (the anti-aliased surface or pbkit's back buffer) is read as a
// linear texture; bloom works in two 1/8-size buffers like the PS2's.

bool postAlloc() {
  if (post.low[0]) return true;
  if (post.failed) return false;
  post.w = kWidth / 8;
  post.h = kHeight / 8;
  post.pitch = static_cast<DWORD>((post.w * 4 + 63) & ~63);
  const SIZE_T bytes = static_cast<SIZE_T>(post.pitch) * post.h;
  void** all[3] = {&post.low[0], &post.low[1], &post.depth};
  for (void** m : all)
    *m = MmAllocateContiguousMemoryEx(bytes, 0, 0x03FFAFFF, 0x1000,
                                      PAGE_WRITECOMBINE | PAGE_READWRITE);
  if (!post.low[0] || !post.low[1] || !post.depth) {
    for (void** m : all)
      if (*m) MmFreeContiguousMemory(*m), *m = nullptr;
    post.failed = true;
    printf("TyraX Xbox: no memory for post effects\n");
    return false;
  }
  return true;
}

LinearTex postLowTex(int i) {
  return {reinterpret_cast<DWORD>(post.low[i]), static_cast<DWORD>(post.w),
          static_cast<DWORD>(post.h), post.pitch};
}

// The frame as it stands, as a texture: texel coordinates span w x h.
LinearTex postFrameTex() {
  if (aa.color)
    return {reinterpret_cast<DWORD>(aa.color),
            static_cast<DWORD>(kWidth * aa.scaleX),
            static_cast<DWORD>(kHeight * aa.scaleY), aa.pitch};
  return {reinterpret_cast<DWORD>(pb_back_buffer()), pb_back_buffer_width(),
          pb_back_buffer_height(), pb_back_buffer_pitch()};
}

void postOrtho(int w, int h) {
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  glOrtho(0.0, w, h, 0.0, -1.0, 1.0);
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
}

void postTargetLow(int i) {
  targetSurface(reinterpret_cast<DWORD>(post.low[i]),
                    reinterpret_cast<DWORD>(post.depth), post.w, post.h,
                    post.pitch, post.pitch, post.h, 0);
  glViewport(0, kHeight - post.h, post.w, post.h);
  glScissor(0, kHeight - post.h, post.w, post.h);
  glEnable(GL_SCISSOR_TEST);
  postOrtho(post.w, post.h);
}

void postTargetFrame() {
  targetFrame();
  glDisable(GL_SCISSOR_TEST);
  glViewport(0, 0, kWidth, kHeight);
  postOrtho(kWidth, kHeight);
}

enum class PostBlend { Copy, Lerp, Add, Sub, Multiply, Gain, Alpha };

// One w x h quad into the current target. `tex` (with the texel window
// u0,v0..u1,v1) or, when null, the flat colour `rgba`. `k` is the GS FIX as
// a 0..1 blend constant (Lerp: toward the source, Add: source x k).
void postQuad(int w, int h, const LinearTex* tex, float u0, float v0, float u1,
              float v1, const unsigned char* rgba, PostBlend blend,
              float k = 1.0F) {
  switch (blend) {
    case PostBlend::Copy:
      glDisable(GL_BLEND);
      break;
    case PostBlend::Lerp:
      glEnable(GL_BLEND);
      glBlendEquation(GL_FUNC_ADD);
      glBlendColor(0.0F, 0.0F, 0.0F, k);
      glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
      break;
    case PostBlend::Add:
      glEnable(GL_BLEND);
      glBlendEquation(GL_FUNC_ADD);
      glBlendColor(0.0F, 0.0F, 0.0F, k);
      glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE);
      break;
    case PostBlend::Sub:  // destination - source
      glEnable(GL_BLEND);
      glBlendEquation(GL_FUNC_REVERSE_SUBTRACT);
      glBlendFunc(GL_ONE, GL_ONE);
      break;
    case PostBlend::Multiply:  // destination x the blend colour (set by caller)
      glEnable(GL_BLEND);
      glBlendEquation(GL_FUNC_ADD);
      glBlendFunc(GL_ZERO, GL_CONSTANT_COLOR);
      break;
    case PostBlend::Gain:  // destination x (1 + source)
      glEnable(GL_BLEND);
      glBlendEquation(GL_FUNC_ADD);
      glBlendFunc(GL_DST_COLOR, GL_ONE);
      break;
    case PostBlend::Alpha:
      glEnable(GL_BLEND);
      glBlendEquation(GL_FUNC_ADD);
      glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      break;
  }
  const float fw = static_cast<float>(w), fh = static_cast<float>(h);
  const Vec4 pos[4] = {Vec4(0.0F, 0.0F, 0.0F, 1.0F), Vec4(fw, 0.0F, 0.0F, 1.0F),
                       Vec4(fw, fh, 0.0F, 1.0F), Vec4(0.0F, fh, 0.0F, 1.0F)};
  unsigned char c[16];
  for (int i = 0; i < 4; i++)
    for (int j = 0; j < 4; j++) c[i * 4 + j] = rgba ? rgba[j] : 255;
  const float uv[8] = {u0, v0, u1, v0, u1, v1, u0, v1};
  if (tex) {
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, dxtStandIn());  // the real one: pendingLinear
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    pendingLinear = *tex;
    drawInline(GL_QUADS, 4, pos, c, uv);
    endPendingTexture();
  } else {
    glDisable(GL_TEXTURE_2D);
    drawInline(GL_QUADS, 4, pos, c, nullptr);
  }
}

// The PS2's bloom (RendererCorePostFx::apply): downsample to 1/8, cut the
// threshold, soften with 4 offset taps a round (offsets doubling), add back
// x strength / 128.
void postBloom(const RendererCorePostFx& fx) {
  const LinearTex frame = postFrameTex();
  const float lw = static_cast<float>(post.w), lh = static_cast<float>(post.h);
  postTargetLow(0);
  postQuad(post.w, post.h, &frame, 0.0F, 0.0F, static_cast<float>(frame.w),
           static_cast<float>(frame.h), nullptr, PostBlend::Copy);
  const u8 t = fx.getBloomThreshold();
  if (t > 0) {
    const unsigned char grey[4] = {t, t, t, 255};
    postQuad(post.w, post.h, nullptr, 0, 0, 0, 0, grey, PostBlend::Sub);
  }
  int src = 0, dst = 1;
  for (int it = 0; it < fx.getBloomSpread(); it++) {
    // The PS2's taps sit at (0,0), (o,o), (o,0), (0,o): their mean is half
    // a step right and down, so three rounds slide the halo ~3.5 texels
    // (28 pixels) up and left of its light. Here they sit round the texel.
    const float o = static_cast<float>(1 << it), a = -o * 0.5F, b = o * 0.5F;
    const LinearTex s = postLowTex(src);
    postTargetLow(dst);
    postQuad(post.w, post.h, &s, a, a, lw + a, lh + a, nullptr,
             PostBlend::Copy);
    postQuad(post.w, post.h, &s, b, b, lw + b, lh + b, nullptr,
             PostBlend::Lerp, 64.0F / 128.0F);
    postQuad(post.w, post.h, &s, b, a, lw + b, lh + a, nullptr,
             PostBlend::Lerp, 43.0F / 128.0F);
    postQuad(post.w, post.h, &s, a, b, lw + a, lh + b, nullptr,
             PostBlend::Lerp, 32.0F / 128.0F);
    std::swap(src, dst);
  }
  const LinearTex blur = postLowTex(src);
  postTargetFrame();
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
  // The NV2A's blend constant stops at 1.0: a hotter bloom (FIX over 128)
  // adds the rest in a second quad.
  for (int left = fx.getBloomStrength(); left > 0; left -= 128)
    postQuad(kWidth, kHeight, &blur, 0, 0, lw, lh, nullptr, PostBlend::Add,
             static_cast<float>(std::min(left, 128)) / 128.0F);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

// The PS2's grading (gradingQuads): per-channel gain, lift, mix toward a
// colour, all blended straight onto the frame.
void postGrading(const RendererCorePostFx& fx) {
  postTargetFrame();
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
  const u8* gain = fx.gradingGain();
  if (gain[0] != 128 || gain[1] != 128 || gain[2] != 128) {
    float down[3];
    unsigned char up[4] = {0, 0, 0, 255};
    bool anyUp = false;
    for (int c = 0; c < 3; c++) {
      down[c] = std::min(static_cast<float>(gain[c]), 128.0F) / 128.0F;
      if (gain[c] > 128) {
        // dst x (1 + src): src = (gain - 128) / 128, as a byte.
        up[c] = static_cast<unsigned char>(
            std::min((gain[c] - 128) * 255 / 128, 255));
        anyUp = true;
      }
    }
    if (down[0] < 1.0F || down[1] < 1.0F || down[2] < 1.0F) {
      glBlendColor(down[0], down[1], down[2], 1.0F);
      postQuad(kWidth, kHeight, nullptr, 0, 0, 0, 0, nullptr,
               PostBlend::Multiply);
    }
    if (anyUp)
      postQuad(kWidth, kHeight, nullptr, 0, 0, 0, 0, up, PostBlend::Gain);
  }
  const s16* lift = fx.gradingLift();
  unsigned char pos[4] = {0, 0, 0, 255}, neg[4] = {0, 0, 0, 255};
  bool anyPos = false, anyNeg = false;
  for (int c = 0; c < 3; c++) {
    const int l = lift[c];
    pos[c] = static_cast<unsigned char>(l > 0 ? std::min(l, 255) : 0);
    neg[c] = static_cast<unsigned char>(l < 0 ? std::min(-l, 255) : 0);
    anyPos |= pos[c] != 0;
    anyNeg |= neg[c] != 0;
  }
  if (anyPos) {
    glBlendColor(0.0F, 0.0F, 0.0F, 1.0F);
    postQuad(kWidth, kHeight, nullptr, 0, 0, 0, 0, pos, PostBlend::Add, 1.0F);
  }
  if (anyNeg)
    postQuad(kWidth, kHeight, nullptr, 0, 0, 0, 0, neg, PostBlend::Sub);
  const u8 mixAmt = fx.gradingMixAmount();
  if (mixAmt > 0) {
    const u8* m = fx.gradingMixColor();
    const unsigned char mix[4] = {
        m[0], m[1], m[2],
        static_cast<unsigned char>(std::min(mixAmt * 255 / 128, 255))};
    postQuad(kWidth, kHeight, nullptr, 0, 0, 0, 0, mix, PostBlend::Alpha);
  }
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

// Heat haze (docs/xbox-target.md, "Heat haze"): each source's screen box is
// copied out of the frame, then drawn back as a grid whose texture
// coordinates wobble (sines rising up the box), still at the box's border so
// no seam shows. Sources come in world space; the box is the sphere's.
struct HazeBuffer {
  void* color = nullptr;
  void* depth = nullptr;
  DWORD pitch = 0;
  bool failed = false;
} hazeBuf;

// nxdk's floor/ceil (PDCLib x87 asm) and/or 32 bits into a 16-bit stack
// slot holding the FPU control word: avoided. Whole pixels, the plain way.
float floorPx(float v) {
  const float t = static_cast<float>(static_cast<int>(v));
  return t > v ? t - 1.0F : t;
}
float ceilPx(float v) {
  const float t = static_cast<float>(static_cast<int>(v));
  return t < v ? t + 1.0F : t;
}

bool hazeAlloc() {
  if (hazeBuf.color) return true;
  if (hazeBuf.failed) return false;
  hazeBuf.pitch = static_cast<DWORD>(kWidth * 4);
  const SIZE_T bytes = static_cast<SIZE_T>(hazeBuf.pitch) * kHeight;
  hazeBuf.color = MmAllocateContiguousMemoryEx(
      bytes, 0, 0x03FFAFFF, 0x1000, PAGE_WRITECOMBINE | PAGE_READWRITE);
  hazeBuf.depth = MmAllocateContiguousMemoryEx(
      bytes, 0, 0x03FFAFFF, 0x1000, PAGE_WRITECOMBINE | PAGE_READWRITE);
  if (!hazeBuf.color || !hazeBuf.depth) {
    if (hazeBuf.color) MmFreeContiguousMemory(hazeBuf.color);
    if (hazeBuf.depth) MmFreeContiguousMemory(hazeBuf.depth);
    hazeBuf.color = hazeBuf.depth = nullptr;
    hazeBuf.failed = true;
    printf("TyraX Xbox: no memory for heat haze\n");
    return false;
  }
  return true;
}

void postHeatHaze(RendererCore* core, const RendererCorePostFx& fx) {
  // No 3D drawn yet this frame (a splash): no camera to place sources.
  if (!frameViewProjSet || core->renderer3D.isForeignViewActive() ||
      !hazeAlloc())
    return;
  const auto& settings = core->getSettings();
  // World -> NDC as drawStaticBag projects (without the depth flip).
  const float sx = settings.getProjectionScale() / settings.getRasterWidthF() *
                   settings.getAspectRatio() / screenAspect;
  const float sy = -settings.getProjectionScale() / settings.getRasterHeightF();
  const float* vp = frameViewProj;
  const float t = static_cast<float>(GetTickCount() % 600000) / 1000.0F;
  const float W = static_cast<float>(kWidth), H = static_cast<float>(kHeight);
  const LinearTex frame = postFrameTex();
  const LinearTex copy = {reinterpret_cast<DWORD>(hazeBuf.color),
                          static_cast<DWORD>(kWidth),
                          static_cast<DWORD>(kHeight), hazeBuf.pitch};
  const float fu = static_cast<float>(frame.w) / W;  // frame texels a pixel
  const float fv = static_cast<float>(frame.h) / H;
  const RendererCorePostFx::HeatHazeSource* src = fx.getHeatHazeSources();
  for (int i = 0; i < RendererCorePostFx::maxHeatHazeSources; i++) {
    const auto& h = src[i];
    if (h.strength == 0 || h.radius <= 0.0F) continue;
    float c[4];
    for (int r = 0; r < 4; r++)
      c[r] = vp[r] * h.x + vp[4 + r] * h.y + vp[8 + r] * h.z + vp[12 + r];
    if (c[3] <= h.radius * 0.5F) continue;  // behind or around the camera
    // The sphere's screen size from the row's scale (world units -> clip).
    const float kx = std::sqrt(vp[0] * vp[0] + vp[4] * vp[4] + vp[8] * vp[8]);
    const float ky = std::sqrt(vp[1] * vp[1] + vp[5] * vp[5] + vp[9] * vp[9]);
    const float cx = (c[0] * sx / c[3] * 0.5F + 0.5F) * W;
    const float cy = (c[1] * -sy / c[3] * 0.5F + 0.5F) * H;  // raster y is down
    const float rx = h.radius * kx * std::fabs(sx) / c[3] * 0.5F * W;
    const float ry = h.radius * ky * std::fabs(sy) / c[3] * 0.5F * H;
    float x0 = std::max(0.0F, floorPx(cx - rx));
    float y0 = std::max(0.0F, floorPx(cy - ry));
    float x1 = std::min(W, ceilPx(cx + rx));
    float y1 = std::min(H, ceilPx(cy + ry));
    if (x1 - x0 < 4.0F || y1 - y0 < 4.0F) continue;
    // Copy the box (the frame stays readable: it is the copy that wobbles).
    targetSurface(reinterpret_cast<DWORD>(hazeBuf.color),
                      reinterpret_cast<DWORD>(hazeBuf.depth), kWidth, kHeight,
                      hazeBuf.pitch, hazeBuf.pitch, kHeight, 0);
    glViewport(0, 0, kWidth, kHeight);
    glDisable(GL_SCISSOR_TEST);
    postOrtho(kWidth, kHeight);
    {
      const Vec4 pos[4] = {Vec4(x0, y0, 0.0F, 1.0F), Vec4(x1, y0, 0.0F, 1.0F),
                           Vec4(x1, y1, 0.0F, 1.0F), Vec4(x0, y1, 0.0F, 1.0F)};
      const unsigned char white[16] = {255, 255, 255, 255, 255, 255, 255, 255,
                                       255, 255, 255, 255, 255, 255, 255, 255};
      const float uv[8] = {x0 * fu, y0 * fv, x1 * fu, y0 * fv,
                           x1 * fu, y1 * fv, x0 * fu, y1 * fv};
      glDisable(GL_BLEND);
      glEnable(GL_TEXTURE_2D);
      glBindTexture(GL_TEXTURE_2D, dxtStandIn());
      glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
      pendingLinear = frame;
      drawInline(GL_QUADS, 4, pos, white, uv);
      endPendingTexture();
    }
    // Back into the frame: an n x n grid, interior vertices displaced.
    postTargetFrame();
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    // 8 columns x 16 rows: the shimmer is mostly sideways, in thin bands.
    constexpr int nx = 8, ny = 16;
    const float amp = 2.5F * (W / 640.0F) * (fx.getHeatHaze() / 128.0F) *
                      (h.strength / 128.0F);
    static std::vector<Vec4> pos;
    static std::vector<float> uv;
    static std::vector<unsigned char> col;
    pos.clear();
    uv.clear();
    col.assign(static_cast<size_t>(nx) * ny * 4 * 4, 255);
    auto vert = [&](int gx, int gy) {
      const float px = x0 + (x1 - x0) * gx / nx, py = y0 + (y1 - y0) * gy / ny;
      pos.push_back(Vec4(px, py, 0.0F, 1.0F));
      // Round edges stay put; the middle wobbles most. Bands rise.
      const float k = amp * std::sin(3.14159F * gx / nx) *
                      std::sin(3.14159F * gy / ny);
      const float ph = static_cast<float>(gy) * 1.3F + t * 7.0F + i * 2.1F;
      const float du = (std::sin(ph) + 0.5F * std::sin(ph * 2.3F + gx * 0.9F)) * k;
      const float dv = std::sin(ph * 0.7F + gx * 1.3F) * k * 0.35F;
      uv.push_back(px + du);
      uv.push_back(py + dv);
    };
    for (int gy = 0; gy < ny; gy++)
      for (int gx = 0; gx < nx; gx++) {
        vert(gx, gy);
        vert(gx + 1, gy);
        vert(gx + 1, gy + 1);
        vert(gx, gy + 1);
      }
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, dxtStandIn());
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    pendingLinear = copy;
    drawInline(GL_QUADS, static_cast<u32>(pos.size()), pos.data(), col.data(),
               uv.data());
    endPendingTexture();
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    hazeBoxes++;
  }
}

// Texturing as the GS does it: texel * colour / 128. GL 1.x vertex colours
// stop at 1.0, so the colour goes in at half (c / 256) and the combiner
// doubles the result (RGB_SCALE / ALPHA_SCALE 2).
void setModulate2x(bool on) {
  if (on) {
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_ALPHA, GL_PRIMARY_COLOR);
    glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 2.0F);
    glTexEnvf(GL_TEXTURE_ENV, GL_ALPHA_SCALE, 2.0F);
  } else {
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
  }
}

}  // namespace

// Bump mapping's per-vertex half (drawInlineBump): for each vertex, its
// triangle's tangent frame from positions and UVs (T along +u, B up the
// image, N facing the camera), the light's direction in it, and the
// light's cone x falloff, all into bumpLight as specular colour bytes.
// `s` is one light's constants as drawStaticBag builds them.
namespace {

// --- The shadow mask on the stencil buffer, as pc_platform.cpp runs it
// (RendererCoreAlphaMask on the GS): bit 7 = the framebuffer alpha's mask
// bit (1 = shadow), bits 0-6 = the count target. pbGL keeps the stencil
// state but never sends STENCIL_FUNC_REF, so the reference goes out raw.

void setStencilRef(DWORD ref) {
  if (ref == stencilRef) return;
  stencilRef = ref;
  uint32_t* p = pb_begin();
  p = pb_push1(p, NV097_SET_STENCIL_FUNC_REF, ref);
  pb_end(p);
}

// Back to what every other draw expects: colour on, no stencil test.
void maskIdle() {
  maskGate = false;
  if (!stencilOn) return;
  stencilOn = false;
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glDisable(GL_STENCIL_TEST);
}

// One quad over the whole viewport, untextured and depth-blind: the
// stencil-only clears and the count resolve. pbGL's z for z 0 is mid-range;
// with the depth test off it does not matter.
void stencilQuad() {
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  glDisable(GL_TEXTURE_2D);
  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glDisable(GL_ALPHA_TEST);
  glDisable(GL_BLEND);
  glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
  glEnable(GL_STENCIL_TEST);
  pendingDxt = nullptr;
  const Vec4 pos[4] = {Vec4(-1.0F, -1.0F, 0.0F, 1.0F),
                       Vec4(1.0F, -1.0F, 0.0F, 1.0F),
                       Vec4(1.0F, 1.0F, 0.0F, 1.0F),
                       Vec4(-1.0F, 1.0F, 0.0F, 1.0F)};
  const unsigned char white[16] = {255, 255, 255, 255, 255, 255, 255, 255,
                                   255, 255, 255, 255, 255, 255, 255, 255};
  drawInline(GL_QUADS, 4, pos, white, nullptr);
  glDepthMask(GL_TRUE);
  stencilOn = true;
  maskIdle();
}

// Zero the stencil bits in `bits` only (a CLEAR_SURFACE takes all eight).
void clearStencilBits(DWORD bits) {
  glStencilMask(bits);
  glStencilFunc(GL_ALWAYS, 0, 0xFF);
  glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
  setStencilRef(0);
  stencilQuad();
}

// The bag's stencil state; true = the bag only writes the mask.
bool applyMaskState(const StaPipBag* bag) {
  const PipelineInfoBag* info = bag->info;
  if (maskMode == MaskMode::Convex) {
    // Camera-front faces carry alpha 0x80 (set the bit), back faces 0
    // (clear it), where they pass the depth test.
    float a = 128.0F;
    if (bag->color && bag->color->single) a = bag->color->single->a;
    else if (bag->color && bag->color->many) a = bag->color->many[0].a;
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glEnable(GL_STENCIL_TEST);
    glStencilMask(0x80);
    glStencilFunc(GL_ALWAYS, 0, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    setStencilRef(a >= 64.0F ? 0x80 : 0);
    stencilOn = true;
    frameMaskDraws++;
    return true;
  }
  if (maskMode == MaskMode::Count) {
    // Front faces add (additiveBlendFix), back faces subtract. Saturating,
    // like the GS's count (which clamps at 0): in xemu the wrapping ops the
    // PC uses left stray counts around the casters.
    const bool down = info && info->subtractiveBlendFix != 0;
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glEnable(GL_STENCIL_TEST);
    glStencilMask(0x7F);
    glStencilFunc(GL_ALWAYS, 0, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, down ? GL_DECR : GL_INCR);
    stencilOn = true;
    frameMaskDraws++;
    return true;
  }
  if (info && info->dateLit) {
    // TEST.DATE: draw only where the mask bit is 0 (no shadow).
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_STENCIL_TEST);
    glStencilMask(0);
    glStencilFunc(GL_EQUAL, 0, 0x80);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    setStencilRef(0);
    stencilOn = true;
    maskGate = true;
  } else {
    maskIdle();
  }
  return false;
}
}  // namespace

static void buildBumpLight(const float* s, bool strip, u32 n, const Vec4* pos,
                    const float* m, const float* uv, const float* view) {
  bumpLight.resize(static_cast<size_t>(n) * 4);
  // The camera's world position: -R^T t of the view matrix.
  float eye[3];
  for (int j = 0; j < 3; j++)
    eye[j] = -(view[j * 4 + 0] * view[12] + view[j * 4 + 1] * view[13] +
               view[j * 4 + 2] * view[14]);
  auto world = [&](u32 i, float* w) {
    const Vec4& v = pos[i];
    for (int r = 0; r < 3; r++)
      w[r] = m[r] * v.x + m[4 + r] * v.y + m[8 + r] * v.z + m[12 + r];
  };
  auto dot = [](const float* a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
  };
  auto normalize = [&](float* a) {
    const float l2 = dot(a, a);
    if (l2 < 1e-20F) return false;
    const float k = 1.0F / std::sqrt(l2);
    a[0] *= k; a[1] *= k; a[2] *= k;
    return true;
  };
  float T[3] = {1, 0, 0}, B[3] = {0, 1, 0}, N[3] = {0, 0, 1};
  int frameTri = -1;
  for (u32 i = 0; i < n; i++) {
    const u32 end = stripRun ? std::min(n, i - i % stripRun + stripRun) : n;
    const int tri = strip ? static_cast<int>(std::min(i, end >= 3 ? end - 3 : 0))
                          : static_cast<int>(i / 3) * 3;
    if (tri != frameTri && static_cast<u32>(tri) + 2 < n) {
      float p0[3], p1[3], p2[3];
      world(tri, p0); world(tri + 1, p1); world(tri + 2, p2);
      const float e1[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]};
      const float e2[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
      const float du1 = uv[(tri + 1) * 2] - uv[tri * 2];
      const float dv1 = uv[(tri + 1) * 2 + 1] - uv[tri * 2 + 1];
      const float du2 = uv[(tri + 2) * 2] - uv[tri * 2];
      const float dv2 = uv[(tri + 2) * 2 + 1] - uv[tri * 2 + 1];
      float n2[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
                     e1[0] * e2[1] - e1[1] * e2[0]};
      const float det = du1 * dv2 - du2 * dv1;
      if (normalize(n2) && std::fabs(det) > 1e-12F) {
        const float r = 1.0F / det;
        float t2[3], bv[3];  // dP/du, dP/dv
        for (int k = 0; k < 3; k++) {
          t2[k] = (e1[k] * dv2 - e2[k] * dv1) * r;
          bv[k] = (e2[k] * du1 - e1[k] * du2) * r;
        }
        const float toEye[3] = {eye[0] - p0[0], eye[1] - p0[1], eye[2] - p0[2]};
        if (dot(n2, toEye) < 0.0F)
          for (float& c : n2) c = -c;
        // Gram-Schmidt T against N; "up the image" is -v (rows go down).
        const float tn = dot(t2, n2);
        for (int k = 0; k < 3; k++) t2[k] -= n2[k] * tn;
        if (normalize(t2)) {
          float b2[3] = {n2[1] * t2[2] - n2[2] * t2[1],
                         n2[2] * t2[0] - n2[0] * t2[2],
                         n2[0] * t2[1] - n2[1] * t2[0]};
          if (dot(b2, bv) > 0.0F)
            for (float& c : b2) c = -c;
          for (int k = 0; k < 3; k++) {
            T[k] = t2[k]; B[k] = b2[k]; N[k] = n2[k];
          }
        }
      }
      frameTri = tri;
    }
    float w[3];
    world(i, w);
    const float d[3] = {w[0] - s[0], w[1] - s[1], w[2] - s[2]};
    const float dist2 = dot(d, d);
    const float t = std::max(d[0] * s[4] + d[1] * s[5] + d[2] * s[6], 0.0F);
    const float cone = std::clamp((t * t - s[7] * dist2) * s[3], 0.0F, 1.0F);
    const float axial = std::clamp(1.0F - dist2 * s[11], 0.0F, 1.0F);
    float L[3] = {-d[0], -d[1], -d[2]};
    if (!normalize(L)) L[2] = 1.0F;
    // The vector is the light's sideways lean along the surface, plus 1 up
    // the normal: a flat texel (0, 0, 1) then gets exactly the light the PS2
    // adds (no N.L in its colour paths), and a tilted one more or less as
    // it faces the light along the surface.
    const float k = 127.5F * cone * axial;
    unsigned char* o = &bumpLight[static_cast<size_t>(i) * 4];
    o[0] = toByte(127.5F + k * dot(L, T));
    o[1] = toByte(127.5F + k * dot(L, B));
    o[2] = toByte(127.5F + k);
    o[3] = 255;
  }
}

// Dynamic lights (spot and point: the flashlight, lamps) as the PC's vertex
// shader adds them: on unlit, non-env bags, cone and distance falloff added
// to the vertex colour, no N.L (the colour paths have no normals).
void drawStaticBag(RendererCore* core, const StaPipBag* bag,
                   const RendererCoreSpotLight* const* lights,
                   unsigned int lightCount) {
  // Billboard bags (rain, particles) carry centres; VU1 expands them into
  // quads, so expand them here (platform/billboard_expand.hpp).
  static Platform::BillboardExpander billboards;
  const bool billboard = bag && bag->billboard;
  bag = billboards.expand(bag);
  pendingDxt = nullptr;
  if (!bag || bag->count == 0 || !bag->vertices) return;
  const u32 n = bag->count;
  const StripRunScope runs(bag->stripped && bag->packageSize < n ? bag->packageSize : 0);
  const auto& settings = core->getSettings();
  if (targetSize > 0 && probe.frame) {
    // A render target's camera, kept for the room probe (RoomProbe::aim).
    const float* view = core->renderer3D.getView().data;
    TargetEye& te = targetEyes[activeTarget];
    for (int j = 0; j < 3; j++)
      te.eye[j] = -(view[j * 4 + 0] * view[12] + view[j * 4 + 1] * view[13] +
                    view[j * 4 + 2] * view[14]);
    te.frame = probe.frame;
  }

  // Projection: Tyra's view-projection in raster units, re-aimed at GL clip
  // space exactly as the PC vertex shader does (x/y scale, depth flipped).
  // The shape is the TV's (screenAspect), not the buffer's: a widescreen
  // 640x480 picture is squeezed here and stretched back by the TV.
  float sx = settings.getProjectionScale() / settings.getRasterWidthF() *
             settings.getAspectRatio() / screenAspect;
  float sy = -settings.getProjectionScale() / settings.getRasterHeightF();
  if (targetSize > 0) {
    // Inside a render target the raster is targetSize square; the buffer's
    // first row is the image's top, as on the PS2.
    sx = settings.getProjectionScale() / static_cast<float>(targetSize);
    sy = -settings.getProjectionScale() / static_cast<float>(targetSize);
  }
  const float* vp = core->renderer3D.getViewProj().data;
  if (targetSize == 0 && !core->renderer3D.isForeignViewActive()) {
    std::memcpy(frameViewProj, vp, sizeof(frameViewProj));
    frameViewProjSet = true;
  }
  float proj[16];
  for (int c = 0; c < 4; c++) {
    proj[c * 4 + 0] = vp[c * 4 + 0] * sx;
    proj[c * 4 + 1] = vp[c * 4 + 1] * sy;
    proj[c * 4 + 2] = -vp[c * 4 + 2];
    proj[c * 4 + 3] = vp[c * 4 + 3];
  }
  static const M4x4 identity = M4x4::Identity;
  const M4x4* model = bag->info && bag->info->model ? bag->info->model
                                                    : &identity;
  glMatrixMode(GL_PROJECTION);
  glLoadMatrixf(proj);
  glMatrixMode(GL_MODELVIEW);
  glLoadMatrixf(model->data);


  const bool textured =
      bag->texture && bag->texture->coordinates && bag->texture->texture;
  // Colour in 0..255 GS units, per vertex: single, many, then lighting.
  const Color single = bag->color && bag->color->single
                           ? *bag->color->single
                           : Color(128.0F, 128.0F, 128.0F, 128.0F);
  const bool lit =
      bag->lighting && bag->lighting->normals && bag->lighting->dirLights;
  Vec4 dirs[3], cols[4];
  float ambientFloor = 0.0F;
  if (lit) {
    Vec4* d = bag->lighting->dirLights->getLightDirections();
    Vec4* c = bag->lighting->dirLights->getLightColors();
    for (int i = 0; i < 3; i++) dirs[i] = d[i];
    for (int i = 0; i < 4; i++) cols[i] = c[i];
    ambientFloor = bag->lighting->dirLights->signedSH ? -1.0F : 0.0F;
  }
  const float* m = model->data;  // column-major
  // Normals go to world through the bag's light matrix where it has one
  // (an animated part's animLightMat), as VU1 does; else the model's.
  const float* lm = lit && bag->lighting->lightMatrix
                        ? bag->lighting->lightMatrix->data
                        : m;
  // Lit bags light on the GPU (drawInlineLit); TYRA_XBOX_CPU_LIGHTING keeps
  // the CPU loop below for comparing the two.
#if defined(TYRA_XBOX_CPU_LIGHTING)
  const bool gpuLit = false;
#else
  const bool gpuLit = lit;
#endif
  // A part SkelInstance left to the GPU (platform/xbox_skin.hpp) holds its
  // bind pose: the skin program draws it, and any other pass skins its
  // positions here first.
  const XboxSkin::DrawPart* skin = XboxSkin::find(bag->vertices, n);
  const Vec4* positions = bag->vertices;
  if (skin && !gpuLit) {
    skinned.resize(n);
    XboxSkin::skinPositions(*skin, n, skinned.data());
    positions = skinned.data();
  }
  // The dynamic lights' constants, as pc_platform.cpp builds them (up to 5).
  const bool env = textured && bag->texture->coordinatesAreNormals;
  float spot[5][12];
  unsigned int spots = 0;
  for (unsigned int i = 0; !lit && !env && i < lightCount && spots < 5; i++) {
    const RendererCoreSpotLight& l = *lights[i];
    if (!l.enabled || l.range <= 0.0F) continue;
    const float range2 = l.range * l.range;
    float* o = spot[spots++];
    o[0] = l.position.x; o[1] = l.position.y; o[2] = l.position.z;
    if (l.point) {
      o[3] = 1.0e4F / range2;
      o[4] = o[5] = o[6] = 0.0F;
      o[7] = -1.0F;
    } else {
      const float cos2 = l.cosCutoff * l.cosCutoff;
      constexpr float kFullBrightAt = 0.18F;
      const float coneBase =
          range2 * kFullBrightAt * kFullBrightAt * (1.0F - cos2);
      o[3] = coneBase > 1e-10F ? l.softness / coneBase : 0.0F;
      o[4] = l.direction.x; o[5] = l.direction.y; o[6] = l.direction.z;
      o[7] = cos2;
    }
    o[8] = l.color.r; o[9] = l.color.g; o[10] = l.color.b;
    o[11] = 1.0F / range2;
  }

  // Bump mapping: the first dynamic light goes per pixel through the
  // texture's normal map (drawInlineBump) instead of into the colours.
  const XboxDxt::Texture* normalMap =
      spots && textured && !gpuLit ? normalMapFor(bag->texture->texture)
                                   : nullptr;
  const unsigned int firstVertexSpot = normalMap ? 1 : 0;
  if (normalMap && spots > 1) {
    // The bump light is the one that reaches this bag most (sampled).
    float best = -1.0F;
    unsigned int bestK = 0;
    for (unsigned int k = 0; k < spots; k++) {
      const float* s = spot[k];
      float sum = 0.0F;
      for (u32 i = 0; i < n; i += 7) {
        const Vec4& v = positions[i];
        const float dx = m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12] - s[0];
        const float dy = m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13] - s[1];
        const float dz = m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] - s[2];
        const float dist2 = dx * dx + dy * dy + dz * dz;
        const float t = std::max(dx * s[4] + dy * s[5] + dz * s[6], 0.0F);
        sum += std::clamp((t * t - s[7] * dist2) * s[3], 0.0F, 1.0F) *
               std::clamp(1.0F - dist2 * s[11], 0.0F, 1.0F);
      }
      sum *= s[8] + s[9] + s[10];
      if (sum > best) {
        best = sum;
        bestK = k;
      }
    }
    for (int c = 0; c < 12; c++) std::swap(spot[0][c], spot[bestK][c]);
  }

  // The GS's blend FIX goes up to 255 (x2); the NV2A's blend constant stops
  // at 1.0 (pbGL turns 257/255 into a byte that wraps to 1: a FIX 129 light
  // pool vanished). Above 128 the rest of the FIX rides in the colour.
  const u8 blendFix = bag->info ? (bag->info->additiveBlendFix
                                       ? bag->info->additiveBlendFix
                                       : bag->info->subtractiveBlendFix)
                                : 0;
  const float fixBoost = blendFix > 128 ? blendFix / 128.0F : 1.0F;
  colors.resize(static_cast<size_t>(gpuLit ? 0 : n) * 4);
  for (u32 i = 0; i < (gpuLit ? 0U : n); i++) {
    float r, g, b, a;
    if (bag->color && bag->color->many) {
      const Color& c = bag->color->many[i];
      r = c.r; g = c.g; b = c.b; a = c.a;
    } else {
      r = single.r; g = single.g; b = single.b; a = single.a;
    }
    if (lit) {
      // CalculateTyraDirectionalLights: n_w = M * n, i = D^T n clamped to
      // [ambient floor, 1], colour = ambient + sum(colour_j * i_j).
      const Vec4& nm = bag->lighting->normals[i];
      const float nx = lm[0] * nm.x + lm[4] * nm.y + lm[8] * nm.z;
      const float ny = lm[1] * nm.x + lm[5] * nm.y + lm[9] * nm.z;
      const float nz = lm[2] * nm.x + lm[6] * nm.y + lm[10] * nm.z;
      float in[3];
      for (int j = 0; j < 3; j++) {
        const float v = dirs[0].xyzw[j] * nx + dirs[1].xyzw[j] * ny +
                        dirs[2].xyzw[j] * nz;
        in[j] = std::clamp(v, ambientFloor, 1.0F);
      }
      r = cols[3].x + cols[0].x * in[0] + cols[1].x * in[1] + cols[2].x * in[2];
      g = cols[3].y + cols[0].y * in[0] + cols[1].y * in[1] + cols[2].y * in[2];
      b = cols[3].z + cols[0].z * in[0] + cols[1].z * in[1] + cols[2].z * in[2];
      a = 128.0F;
    }
    if (spots) {
      const Vec4& v = positions[i];
      const float wx = m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12];
      const float wy = m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13];
      const float wz = m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14];
      for (unsigned int k = firstVertexSpot; k < spots; k++) {
        const float* s = spot[k];
        const float dx = wx - s[0], dy = wy - s[1], dz = wz - s[2];
        const float dist2 = dx * dx + dy * dy + dz * dz;
        const float t = std::max(dx * s[4] + dy * s[5] + dz * s[6], 0.0F);
        const float cone =
            std::clamp((t * t - s[7] * dist2) * s[3], 0.0F, 1.0F);
        const float axial = std::clamp(1.0F - dist2 * s[11], 0.0F, 1.0F);
        r += s[8] * cone * axial;
        g += s[9] * cone * axial;
        b += s[10] * cone * axial;
      }
    }
    r *= fixBoost;
    g *= fixBoost;
    b *= fixBoost;
    unsigned char* o = &colors[static_cast<size_t>(i) * 4];
    if (textured) {
      // Half scale; the combiner doubles it (setModulate2x).
      o[0] = toByte(r * 255.0F / 256.0F);
      o[1] = toByte(g * 255.0F / 256.0F);
      o[2] = toByte(b * 255.0F / 256.0F);
      o[3] = toByte(a * 255.0F / 256.0F);
    } else {
      o[0] = toByte(r);
      o[1] = toByte(g);
      o[2] = toByte(b);
      o[3] = toByte(a * 2.0F);
    }
  }

  // A live reflection (an env pass whose map is the engine's rendered
  // target, "@sky") reads the room probe once it has all six faces: per
  // vertex the reflection vector, mirrored about the normal. Painted sphere
  // maps keep their look.
  const bool liveEnv = env && shownTargets.count(bag->texture->texture);
  const bool cube = liveEnv && probeReady();
  DWORD uvSize = 2;  // texcoords a vertex: 3 = cube, 4 = projective (S T 0 Q)
  if (liveEnv && probe.frame) {
    probe.wantedAt = probe.frame;
    auto te = targetEyes.find(shownTargets[bag->texture->texture]);
    if (te != targetEyes.end() && probe.frame - te->second.frame < 30) {
      std::memcpy(probe.aim, te->second.eye, sizeof(probe.aim));
      probe.aimAt = te->second.frame;
    }
  }
  if (cube) {
    const float* view = core->renderer3D.getView().data;
    float eye[3];
    for (int j = 0; j < 3; j++)
      eye[j] = -(view[j * 4 + 0] * view[12] + view[j * 4 + 1] * view[13] +
                 view[j * 4 + 2] * view[14]);
    uvs.resize(static_cast<size_t>(n) * 3);
    const bool strip = bag->stripped;
    // Floor test: the top, up-facing faces are one level plane and
    // nothing of the surface rises above it (a slab's sides may hang under).
    float upLo = 1e30F, upHi = -1e30F, yHi = -1e30F;
    for (u32 i = 0; i < n; i++) {
      const Vec4& v = positions[i];
      Vec4 t = bag->texture->coordinates[i];
      // "Rounded normals" (the PS2's matcap trick for flat faces) would
      // bend a flat mirror: where the given normal leans over 25 degrees
      // off the vertex's triangle, the triangle's own normal is used.
      const u32 t0 = strip ? i - std::min<u32>(stripRun ? i % stripRun : i, 2)
                           : i - i % 3;
      if (t0 + 2 < n) {
        const Vec4& a = positions[t0];
        const Vec4& b = positions[t0 + 1];
        const Vec4& c2 = positions[t0 + 2];
        const float e1[3] = {b.x - a.x, b.y - a.y, b.z - a.z};
        const float e2[3] = {c2.x - a.x, c2.y - a.y, c2.z - a.z};
        float f[3] = {e1[1] * e2[2] - e1[2] * e2[1],
                      e1[2] * e2[0] - e1[0] * e2[2],
                      e1[0] * e2[1] - e1[1] * e2[0]};
        float fw[3];  // to world (no scale assumed beyond uniform)
        for (int j = 0; j < 3; j++)
          fw[j] = m[j] * f[0] + m[4 + j] * f[1] + m[8 + j] * f[2];
        const float fl = fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2];
        const float tl = t.x * t.x + t.y * t.y + t.z * t.z;
        if (fl > 1e-20F && tl > 1e-20F) {
          float cosA = (fw[0] * t.x + fw[1] * t.y + fw[2] * t.z) /
                       std::sqrt(fl * tl);
          const float sign = cosA < 0.0F ? -1.0F : 1.0F;
          if (std::fabs(cosA) < 0.906F) {  // cos 25 degrees
            const float k = sign / std::sqrt(fl);
            t = Vec4(fw[0] * k, fw[1] * k, fw[2] * k, 0.0F);
          }
        }
      }
      float d[3];
      for (int j = 0; j < 3; j++)
        d[j] = m[j] * v.x + m[4 + j] * v.y + m[8 + j] * v.z + m[12 + j] -
               eye[j];
      yHi = std::max(yHi, d[1]);
      const float nn = t.x * t.x + t.y * t.y + t.z * t.z;
      if (t.y > 0.0F && t.y * t.y > 0.96F * nn) {
        upLo = std::min(upLo, d[1]);
        upHi = std::max(upHi, d[1]);
      }
      const float k = nn > 1e-12F ? 2.0F * (d[0] * t.x + d[1] * t.y +
                                            d[2] * t.z) / nn
                                  : 0.0F;
      uvs[i * 3 + 0] = d[0] - k * t.x;
      uvs[i * 3 + 1] = d[1] - k * t.y;
      uvs[i * 3 + 2] = d[2] - k * t.z;
    }
    // Is this surface a floor for the next frame's probe (floor mode)?
    if (targetSize == 0) {
      const bool isFloor = upHi >= upLo && upHi - upLo < 0.02F &&
                           yHi < upHi + 0.01F && upHi < -0.1F;
      const float y = upHi + eye[1];
      if (!isFloor || probe.floorSeen < 0) {
        probe.floorSeen = -1;
      } else if (probe.floorSeen == 0 || std::fabs(y - probe.floorSeenY) < 0.02F) {
        probe.floorSeen = 1;
        probe.floorSeenY = y;
      } else {
        probe.floorSeen = -1;  // two floor heights: room mode
      }
    }
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, dxtStandIn());  // the real one: the cube
    pendingCube = true;
    setModulate2x(true);
  } else if (textured) {
    // S, T, Q: Q is 1 for a plain texture and the light's depth for a
    // projected one (the flashlight pool, projected shadows), which the GS
    // divides per pixel. The fixed path hands Q to the texture stage (its
    // 2D program is projective: s/q, t/q per pixel); the vertex-program and
    // bump paths divide per vertex.
    const Vec4* tc = bag->texture->coordinates;
    bool projective = false;
    for (u32 i = 0; !env && i < n; i++) {
      const float q = tc[i].z;
      if (std::fabs(q) > 1e-6F && std::fabs(q - 1.0F) > 1e-6F) {
        projective = true;
        break;
      }
    }
    if (projective && !gpuLit && !normalMap) uvSize = 4;
    uvs.resize(static_cast<size_t>(n) * uvSize);
    const Vec4& er = bag->texture->envRight;
    const Vec4& eu = bag->texture->envUp;
    for (u32 i = 0; i < n; i++) {
      const Vec4& t = tc[i];
      float* o = &uvs[i * uvSize];
      if (env) {
        o[0] = 0.5F + 0.5F * (t.x * er.x + t.y * er.y + t.z * er.z);
        o[1] = 0.5F - 0.5F * (t.x * eu.x + t.y * eu.y + t.z * eu.z);
      } else if (uvSize == 4) {
        o[0] = t.x;
        o[1] = t.y;
        o[2] = 0.0F;
        o[3] = std::fabs(t.z) < 1e-6F ? 1.0F : t.z;
      } else if (projective) {
        const float q = std::fabs(t.z) < 1e-6F ? 1.0F : t.z;
        o[0] = t.x / q;
        o[1] = t.y / q;
      } else {
        o[0] = t.x;
        o[1] = t.y;
      }
    }
    glEnable(GL_TEXTURE_2D);
    const XboxDxt::Texture* dxt = dxtFor(bag->texture->texture);
    glBindTexture(GL_TEXTURE_2D,
                  dxt ? dxtStandIn() : textureFor(bag->texture->texture));
    pendingDxt = dxt;
    setModulate2x(true);
  } else {
    glDisable(GL_TEXTURE_2D);
  }

  const auto zType = bag->info ? bag->info->zTestType : PipelineZTest_Standard;
  if (zType == PipelineZTest_AllPass) {
    glDisable(GL_DEPTH_TEST);
  } else {
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
  }
  glDepthMask(zType == PipelineZTest_TestOnly ? GL_FALSE : GL_TRUE);
  // The GS alpha test (pc_platform.cpp's uAlphaTest): clear cutout texels
  // write neither colour nor depth. Alpha 1.0 here is the GS's 128.
  pendingAlphaKill = zType == PipelineZTest_Standard;
  if (zType == PipelineZTest_Standard) {
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GEQUAL, 1.0F / 128.0F);
  } else {
    glDisable(GL_ALPHA_TEST);
  }

  const u8 addFix = bag->info ? bag->info->additiveBlendFix : 0;
  const u8 subFix = bag->info ? bag->info->subtractiveBlendFix : 0;
  if (addFix || subFix) {
    glEnable(GL_BLEND);
    glBlendColor(0.0F, 0.0F, 0.0F,
                 std::min((addFix ? addFix : subFix) / 128.0F, 1.0F));
    glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE);
    glBlendEquation(addFix ? GL_FUNC_ADD : GL_FUNC_REVERSE_SUBTRACT);
  } else if (!bag->info || bag->info->blendingEnabled) {
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  } else {
    glDisable(GL_BLEND);
  }
  // The shadow mask (alphaMask): volume bags write only the stencil.
  const bool maskOnly = applyMaskState(bag);
  if (maskOnly) {
    glDisable(GL_ALPHA_TEST);
    pendingAlphaKill = false;
  }
  // GS fog: F/255 = w * scale/255 + offset/255, as the NV2A's linear fog
  // p0 + w * p1 - 1 (pendingFog), in render targets too, as on the PC.
  const auto& fogState = core->fog;
  pendingFog.on = fogState.enabled && !maskOnly &&
                 !(bag->info && bag->info->fogDisabled);
  if (pendingFog.on) {
    pendingFog.p1 = fogState.scale / 255.0F;
    pendingFog.p0 = fogState.offset / 255.0F + 1.0F;
    pendingFog.color = static_cast<DWORD>(toByte(fogState.color.r)) |
                       (static_cast<DWORD>(toByte(fogState.color.g)) << 8) |
                       (static_cast<DWORD>(toByte(fogState.color.b)) << 16) |
                       0xFF000000u;
    pendingFog.textured = textured;
  }
  const GLenum prim = bag->stripped ? GL_TRIANGLE_STRIP : GL_TRIANGLES;
  // The room probe's face this frame (see RoomProbe): the same draw again
  // into the probe's surface, unfogged, with the face's camera.
  const XboxDxt::Texture* mainDxt = pendingDxt;
  // The torch's shadow map (TorchShadow): opaque bags in its cone cast.
  // Skinned bags stay out: the player holds the torch.
  const bool toTorch = torch.writing && targetSize == 0 && !env && !maskOnly &&
                       !billboard && !skin && !addFix && !subFix &&
                       zType == PipelineZTest_Standard &&
                       !(std::fabs(m[12] - torch.pos[0]) < 0.5F &&
                         std::fabs(m[13] - torch.pos[1]) < 2.0F &&
                         std::fabs(m[14] - torch.pos[2]) < 0.5F &&
                         n > 200) &&
                       torchSees(positions, n, m);
  const bool toProbe = probe.begun && targetSize == 0 && !env && !maskOnly &&
                       zType != PipelineZTest_AllPass &&
                       probeSees(positions, n, m,
                                 core->renderer3D.getView().data);
  auto probeFixed = [&]() {
    probeTarget();
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(probe.clip);
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(m);
    if (mainDxt) {
      glBindTexture(GL_TEXTURE_2D, dxtStandIn());
      pendingDxt = mainDxt;
    }
    drawInline(prim, n, positions, colors.data(),
               textured ? uvs.data() : nullptr, nullptr, uvSize);
    probeBack();
    frameProbeVerts += n;
  };
  if (!gpuLit) {
    const float* fogW = nullptr;
    if (pendingFog.on) {
      // The vertex's clip w: the 4th row of projection x model.
      float row[4];
      for (int k = 0; k < 4; k++)
        row[k] = proj[3] * m[k * 4 + 0] + proj[7] * m[k * 4 + 1] +
                 proj[11] * m[k * 4 + 2] + proj[15] * m[k * 4 + 3];
      fogWs.resize(n);
      for (u32 i = 0; i < n; i++) {
        const Vec4& v = positions[i];
        fogWs[i] = row[0] * v.x + row[1] * v.y + row[2] * v.z + row[3];
      }
      fogW = fogWs.data();
    }
    if (normalMap) {
      buildBumpLight(spot[0], prim == GL_TRIANGLE_STRIP, n, positions, m,
                     uvs.data(), core->renderer3D.getView().data);
      pendingNormalMap = normalMap;
      for (int k = 0; k < 3; k++)
        pendingBumpColor[k] = std::min(spot[0][8 + k] / 256.0F, 1.0F);
      drawInlineBump(prim, n, positions, colors.data(), bumpLight.data(),
                     uvs.data(), fogW);
      if (toProbe) probeFixed();
      if (toTorch) torchCaster(prim, n, positions, m);
      return;
    }
    if (uvSize == 4 && addFix &&
        torchBeam(positions, bag->texture->coordinates, n, m)) {
      torchLook.resize(static_cast<size_t>(n) * 4);
      torchLookup(positions, n, m, torchLook.data());
      drawInlineTorch(prim, n, positions, colors.data(), uvs.data(),
                      torchLook.data(), fogW);
    } else {
      drawInline(prim, n, positions, colors.data(),
                 textured ? uvs.data() : nullptr, fogW, cube ? 3 : uvSize);
    }
    if (toProbe) probeFixed();
    if (toTorch) torchCaster(prim, n, positions, m);
    return;
  }

  // The lit program's constants (shaders/xbox_lit.vp). Composite = pbGL's
  // viewport x projection x model, as pbGL builds it for the fixed pipeline.
  // splitView moves the window by a quarter of the frame (rows from the top).
  const float vx = 0.0F, vy = targetSize > 0 || splitHalf < 0 ? 0.0F
                              : splitHalf == 0 ? kHeight / -4.0F
                                               : kHeight / 4.0F;
  const float vw = targetSize > 0 ? static_cast<float>(targetSize) : kWidth;
  const float vh = targetSize > 0 ? static_cast<float>(targetSize) : kHeight;
  const float zMax = 16777215.0F;  // PBGL_Z_MAX, depth range 0..1
  float view[16] = {vw / 2.0F, 0, 0, 0,  0, -vh / 2.0F, 0, 0,
                    0, 0, zMax / 2.0F, 0,
                    vx + vw / 2.0F, vy + vh / 2.0F, zMax / 2.0F, 1.0F};
  auto mul = [](const float* a, const float* b, float* out) {  // a * b
    for (int c = 0; c < 4; c++)
      for (int r = 0; r < 4; r++) {
        float v = 0.0F;
        for (int k = 0; k < 4; k++) v += a[k * 4 + r] * b[c * 4 + k];
        out[c * 4 + r] = v;
      }
  };
  float vp2[16], full[16];
  mul(view, proj, vp2);
  mul(vp2, m, full);
  alignas(16) float c[kLitConstants * 4];
  for (int r = 0; r < 4; r++)
    for (int k = 0; k < 4; k++) c[r * 4 + k] = full[k * 4 + r];
  for (int r = 0; r < 3; r++) {
    c[(4 + r) * 4 + 0] = lm[0 + r];
    c[(4 + r) * 4 + 1] = lm[4 + r];
    c[(4 + r) * 4 + 2] = lm[8 + r];
    c[(4 + r) * 4 + 3] = 0.0F;
  }
  for (int j = 0; j < 3; j++) {
    c[(7 + j) * 4 + 0] = dirs[0].xyzw[j];
    c[(7 + j) * 4 + 1] = dirs[1].xyzw[j];
    c[(7 + j) * 4 + 2] = dirs[2].xyzw[j];
    c[(7 + j) * 4 + 3] = 0.0F;
  }
  for (int j = 0; j < 4; j++) {
    c[(10 + j) * 4 + 0] = cols[j].x;
    c[(10 + j) * 4 + 1] = cols[j].y;
    c[(10 + j) * 4 + 2] = cols[j].z;
    c[(10 + j) * 4 + 3] = 0.0F;
  }
  // The CPU path's bytes: textured r * 255/256 (the combiner doubles it),
  // alpha 128 -> 127; untextured r as is, alpha 255.
  c[14 * 4 + 0] = ambientFloor;
  c[14 * 4 + 1] = 1.0F;
  c[14 * 4 + 2] = (textured ? 1.0F / 256.0F : 1.0F / 255.0F) * fixBoost;
  c[14 * 4 + 3] = textured ? 127.0F / 255.0F : 1.0F;
  c[13 * 4 + 3] = 1e-12F;  // xbox_skin.vp: added to |n|^2 before RSQ
  if (skin) {
    drawInlineSkin(prim, n, *skin, textured ? uvs.data() : nullptr, c);
  } else {
    drawInlineLit(prim, n, bag->vertices, bag->lighting->normals,
                  textured ? uvs.data() : nullptr, c);
  }
  if (toTorch) torchCaster(prim, n, positions, m);
  if (!toProbe) return;
  probeComposite(m, c);
  probeTarget();
  if (mainDxt) {
    glBindTexture(GL_TEXTURE_2D, dxtStandIn());
    pendingDxt = mainDxt;
  }
  if (skin) {
    drawInlineSkin(prim, n, *skin, textured ? uvs.data() : nullptr, c);
  } else {
    drawInlineLit(prim, n, bag->vertices, bag->lighting->normals,
                  textured ? uvs.data() : nullptr, c);
  }
  probeBack();
  frameProbeVerts += n;
}

void forgetTexture(const Texture* texture) {
  auto it = textures.find(texture);
  if (it != textures.end()) {
    glDeleteTextures(1, &it->second);
    textures.erase(it);
  }
  shownTargets.erase(texture);
  auto dxt = dxtTextures.find(texture);
  if (dxt != dxtTextures.end()) {
    if (dxt->second.memory) dxtGraveyard.push_back(dxt->second);
    dxtTextures.erase(dxt);
  }
  auto nrm = normalMaps.find(texture);
  if (nrm != normalMaps.end()) {
    if (nrm->second.memory) dxtGraveyard.push_back(nrm->second);
    normalMaps.erase(nrm);
  }
}

// Post effects (RendererCore::applyPostFx): heat haze (Xbox only so far),
// bloom and colour grading as the PS2 draws them; motion blur, depth of field, god rays and film grain are
// not drawn on Xbox yet.
void postFx(RendererCore* core, const RendererCorePostFx& fx, int passes) {
  const bool bloom = (passes & RendererCorePostFx::PassBloom) &&
                     fx.getBloomStrength() > 0;
  const bool grading =
      (passes & RendererCorePostFx::PassGrading) && fx.gradingOn();
  const bool haze =
      (passes & RendererCorePostFx::PassHeatHaze) && fx.heatHazeOn();
  if (!bloom && !grading && !haze) return;
  Vif1Queue::beforeForeignWork();  // the 3D recorded before it goes first
  maskIdle();
  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glDisable(GL_ALPHA_TEST);
  glDisable(GL_FOG);
  if (haze) postHeatHaze(core, fx);  // scene first: glow and grade go over
  if (bloom && postAlloc()) postBloom(fx);
  if (grading) postGrading(fx);
  postTargetFrame();
  // Texturing off: endPendingTexture left pbGL's texture 0 bound, and the
  // HUD's draws after a mid-frame pass would sample it.
  glDisable(GL_TEXTURE_2D);
  glDisable(GL_BLEND);
  glBlendEquation(GL_FUNC_ADD);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_TRUE);
  postFxFrames++;
}

void drawSprite(RendererCore* core, const Sprite& sprite, Texture* texture) {
  Vif1Queue::beforeForeignWork();  // the 3D recorded before it goes first
  maskIdle();
  // Text is a sprite a letter, some 115 words each through pbGL: a page of it
  // after the last 3D draw is more than kPushSlack holds.
  reservePush(512);
  const auto& settings = core->getSettings();
  const float texW = static_cast<float>(texture->getWidth());
  const float texH = static_cast<float>(texture->getHeight());
  const float sizeX = sprite.mode == MODE_REPEAT ? sprite.size.x : texW;
  const float sizeY = sprite.mode == MODE_REPEAT ? sprite.size.y : texH;
  float s0 = sprite.offset.x, s1 = sizeX + sprite.offset.x;
  float t0 = sprite.offset.y, t1 = sizeY + sprite.offset.y;
  if (sprite.flipHorizontal) std::swap(s0, s1);
  if (sprite.flipVertical) std::swap(t0, t1);
  s0 /= texW; s1 /= texW; t0 /= texH; t1 /= texH;
  const float x0 = sprite.position.x, y0 = sprite.position.y;
  const float x1 = x0 + (sprite.drawSize.x > 0.0F ? sprite.drawSize.x
                                                  : sprite.size.x * sprite.scale);
  const float y1 = y0 + (sprite.drawSize.y > 0.0F ? sprite.drawSize.y
                                                  : sprite.size.y * sprite.scale);

  // A rectangle in the engine's framebuffer pixels, y down.
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  glOrtho(0.0, settings.getWidth(), settings.getHeight(), 0.0, -1.0, 1.0);
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  glDisableClientState(GL_VERTEX_ARRAY);
  glDisableClientState(GL_COLOR_ARRAY);
  glDisableClientState(GL_TEXTURE_COORD_ARRAY);
  glEnable(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, textureFor(texture));
  setModulate2x(true);
  glDisable(GL_DEPTH_TEST);
  glEnable(GL_BLEND);
  glBlendEquation(GL_FUNC_ADD);
  glBlendFunc(GL_SRC_ALPHA, sprite.additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
  // GS modulate: sprite colours are 0..255 with 128 = unchanged; half scale
  // and the combiner's x2, as in drawStaticBag.
  glColor4ub(toByte(sprite.color.r * 255.0F / 256.0F),
             toByte(sprite.color.g * 255.0F / 256.0F),
             toByte(sprite.color.b * 255.0F / 256.0F),
             toByte(sprite.color.a * 255.0F / 256.0F));
  glBegin(GL_QUADS);
  glTexCoord2f(s0, t0); glVertex2f(x0, y0);
  glTexCoord2f(s1, t0); glVertex2f(x1, y0);
  glTexCoord2f(s1, t1); glVertex2f(x1, y1);
  glTexCoord2f(s0, t1); glVertex2f(x0, y1);
  glEnd();
}

// The shadow mask steps (pc.hpp AlphaMaskStep), on the stencil buffer as on
// the PC: see the mask section above drawStaticBag.
void alphaMask(AlphaMaskStep step) {
  // Foreign GS work on the PS2 submits StaPip's recorded draws first: the
  // scene is drawn before the mask brackets, not inside them.
  Vif1Queue::beforeForeignWork();
  switch (step) {
    case AlphaMaskStep::Begin:
      clearStencilBits(0x80);
      maskMode = MaskMode::Convex;
      break;
    case AlphaMaskStep::MaskClear:
      clearStencilBits(0x80);
      break;
    case AlphaMaskStep::BeginKeep:
      maskMode = MaskMode::Convex;
      break;
    case AlphaMaskStep::CountBegin:
      clearStencilBits(0x7F);
      maskMode = MaskMode::Count;
      break;
    case AlphaMaskStep::CountResolve:
      // count != 0 -> set the mask bit (an OR, like the GS resolve sprite).
      glStencilMask(0x80);
      glStencilFunc(GL_NOTEQUAL, 0, 0x7F);
      glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
      setStencilRef(0x80);
      stencilQuad();
#ifdef TYRA_XBOX_MASK_DEBUG
      {
        glStencilMask(0);
        glStencilFunc(GL_EQUAL, 0, 0x80);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        setStencilRef(0x80);
        glMatrixMode(GL_PROJECTION); glLoadIdentity();
        glMatrixMode(GL_MODELVIEW); glLoadIdentity();
        glDisable(GL_TEXTURE_2D); glDisable(GL_DEPTH_TEST);
        glDisable(GL_ALPHA_TEST); glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_STENCIL_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        pendingDxt = nullptr;
        const Vec4 pos[4] = {Vec4(-1.0F, -1.0F, 0.0F, 1.0F), Vec4(1.0F, -1.0F, 0.0F, 1.0F),
                             Vec4(1.0F, 1.0F, 0.0F, 1.0F), Vec4(-1.0F, 1.0F, 0.0F, 1.0F)};
        const unsigned char red[16] = {255, 0, 0, 128, 255, 0, 0, 128, 255, 0, 0, 128, 255, 0, 0, 128};
        drawInline(GL_QUADS, 4, pos, red, nullptr);
      }
#endif
      maskMode = MaskMode::Colour;
      break;
    case AlphaMaskStep::End:
    case AlphaMaskStep::CountAbort:
      maskMode = MaskMode::Colour;
      break;
  }
  stencilOn = true;
  maskIdle();
}

}  // namespace Pc
}  // namespace Platform
}  // namespace Tyra

// The game's own screenshot reads GS memory through this; the Xbox has no
// copy of the frame to give it yet (the PC's is in pc_platform.cpp).
extern "C" int ps2_screenshot(void*, unsigned int, unsigned int, unsigned int,
                              unsigned int, unsigned int, unsigned int) {
  return 0;
}
