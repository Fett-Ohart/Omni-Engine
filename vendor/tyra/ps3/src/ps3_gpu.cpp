/*
# TyraX PS3 target - screen, programs, textures and per-frame vertex memory
# on the RSX (docs/ps3-target.md).
# Licensed under Apache License 2.0
*/

#include "ps3_gpu.hpp"

#include <malloc.h>
#include <sysutil/sysutil.h>
#include <sysutil/video.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace TyraPs3 {
namespace {

constexpr u32 kCommandBytes = 1024 * 1024;
// Main memory the GPU may read: the command buffer, then the vertex stream,
// one half for each frame in flight.
constexpr u32 kSharedBytes = 32 * 1024 * 1024;
constexpr u32 kStreamBytes = (kSharedBytes - 2 * 1024 * 1024) / 2;
constexpr u8 kFrameLabel = 64;  // 0-63 are the system's

gcmContextData* context = nullptr;
u8* streamBase = nullptr;
u32 streamUsed = 0;
u32 frame = 0;

Surface screens[2];
Surface smooth;  // smoothEdges(): two samples a pixel; width 0 = off
int back = 0;
bool shownOne = false;
float aspect = 16.0F / 9.0F;
bool keepRunning = true;

void onSystem(u64 status, u64, void*) {
  if (status == SYSUTIL_EXIT_GAME) keepRunning = false;
}

volatile u32* frameLabel() {
  return reinterpret_cast<volatile u32*>(gcmGetLabelAddress(kFrameLabel));
}

void waitForFrame(u32 number) {
  while (static_cast<s32>(*frameLabel() - number) < 0) usleep(50);
}

void openVideo() {
  static const u32 modes[] = {VIDEO_RESOLUTION_720, VIDEO_RESOLUTION_480,
                              VIDEO_RESOLUTION_576};
  for (u32 mode : modes) {
    if (videoGetResolutionAvailability(VIDEO_PRIMARY, mode, VIDEO_ASPECT_AUTO,
                                       0) != 1)
      continue;
    videoResolution size;
    if (videoGetResolution(mode, &size) != 0) continue;
    videoConfiguration config;
    std::memset(&config, 0, sizeof(config));
    config.resolution = mode;
    config.format = VIDEO_BUFFER_FORMAT_XRGB;
    config.aspect = VIDEO_ASPECT_AUTO;
    config.pitch = size.width * 4;
    if (videoConfigure(VIDEO_PRIMARY, &config, nullptr, 0) != 0) continue;
    videoState state;
    if (videoGetState(VIDEO_PRIMARY, 0, &state) == 0)
      aspect = state.displayMode.aspect == VIDEO_ASPECT_4_3 ? 4.0F / 3.0F
                                                            : 16.0F / 9.0F;
    for (Surface& s : screens) {
      s.width = size.width;
      s.height = size.height;
    }
    return;
  }
  std::printf("TyraX PS3: no usable video mode\n");
  std::exit(1);
}

int log2of(int v) {
  int n = 0;
  while ((1 << n) < v) n++;
  return n;
}

// Bit-interleaved (Morton) order, x first; the longer side's extra bits
// follow on top. The RSX's own layout for power-of-two textures.
u32 swizzled(u32 x, u32 y, int bitsX, int bitsY) {
  u32 out = 0;
  int at = 0;
  for (int i = 0; i < bitsX || i < bitsY; i++) {
    if (i < bitsX) out |= ((x >> i) & 1) << at++;
    if (i < bitsY) out |= ((y >> i) & 1) << at++;
  }
  return out;
}

// RGBA bytes to the big-endian A8R8G8B8 word the RSX reads.
u32 argb(const u8* p) {
  return (static_cast<u32>(p[3]) << 24) | (static_cast<u32>(p[0]) << 16) |
         (static_cast<u32>(p[1]) << 8) | p[2];
}

}  // namespace

gcmContextData* gpu() { return context; }
int screenWidth() { return screens[0].width; }
int screenHeight() { return screens[0].height; }
float screenAspect() { return aspect; }
const Surface& backBuffer() { return smooth.width ? smooth : screens[back]; }
const Surface& nextShown() { return screens[back]; }
const Surface* frontBuffer() { return shownOne ? &screens[back ^ 1] : nullptr; }

bool running() {
  sysUtilCheckCallback();
  return keepRunning;
}

void openScreen() {
  if (context) return;
  void* shared = memalign(1024 * 1024, kSharedBytes);
  if (!shared || rsxInit(&context, kCommandBytes, kSharedBytes, shared) != 0) {
    std::printf("TyraX PS3: the graphics chip did not start\n");
    std::exit(1);
  }
  streamBase = static_cast<u8*>(shared) + 2 * 1024 * 1024;
  openVideo();
  sysUtilRegisterCallback(0, onSystem, nullptr);
  gcmSetFlipMode(GCM_FLIP_VSYNC);

  const int w = screens[0].width, h = screens[0].height;
  const u32 pitch = w * 4;
  void* depth = rsxMemalign(64, pitch * h);
  u32 depthOffset = 0;
  rsxAddressToOffset(depth, &depthOffset);
  for (int i = 0; i < 2; i++) {
    void* color = rsxMemalign(64, pitch * h);
    std::memset(color, 0, pitch * h);
    rsxAddressToOffset(color, &screens[i].colorOffset);
    screens[i].depthOffset = depthOffset;
    screens[i].colorPitch = screens[i].depthPitch = pitch;
    gcmSetDisplayBuffer(i, screens[i].colorOffset, pitch, w, h);
  }
  gcmResetFlipStatus();
  *frameLabel() = 0;
  std::printf("TyraX PS3: screen %dx%d\n", w, h);
}

bool smoothEdges() {
  if (smooth.width) return true;
  const Surface& one = screens[0];
  const u32 pitch = one.width * 2 * 4, bytes = pitch * one.height;
  void* color = rsxMemalign(64, bytes);
  void* depth = color ? rsxMemalign(64, bytes) : nullptr;
  if (!depth) {
    if (color) rsxFree(color);
    return false;
  }
  rsxAddressToOffset(color, &smooth.colorOffset);
  rsxAddressToOffset(depth, &smooth.depthOffset);
  smooth.colorPitch = smooth.depthPitch = pitch;
  smooth.width = one.width;
  smooth.height = one.height;
  smooth.samples = 2;
  return true;
}

void setSurface(const Surface& s) {
  gcmSurface sf;
  std::memset(&sf, 0, sizeof(sf));
  sf.colorFormat = GCM_SURFACE_A8R8G8B8;
  sf.colorTarget = GCM_SURFACE_TARGET_0;
  for (int i = 0; i < 4; i++) {
    sf.colorLocation[i] = GCM_LOCATION_RSX;
    sf.colorPitch[i] = 64;
  }
  sf.colorOffset[0] = s.colorOffset;
  sf.colorPitch[0] = s.colorPitch;
  sf.depthFormat = GCM_SURFACE_ZETA_Z24S8;
  sf.depthLocation = GCM_LOCATION_RSX;
  sf.depthOffset = s.depthOffset;
  sf.depthPitch = s.depthPitch;
  sf.type = GCM_SURFACE_TYPE_LINEAR;
  sf.antiAlias = s.samples == 2 ? GCM_SURFACE_DIAGONAL_CENTERED_2
                                : GCM_SURFACE_CENTER_1;
  sf.width = s.width;
  sf.height = s.height;
  rsxSetSurface(context, &sf);
  rsxSetAntialiasingControl(context, s.samples == 2 ? GCM_TRUE : GCM_FALSE,
                            GCM_FALSE, GCM_FALSE, 0xFFFF);
  setWindow(s, -1);
}

void setWindow(const Surface& s, int half) {
  // GL's conventions: x and y -1..1 with y up, depth -1..1 into 0..1.
  const float scale[4] = {s.width * 0.5F, s.height * -0.5F, 0.5F, 0.0F};
  const int halfH = s.height / 2;
  const int shift = half < 0 ? 0 : half == 0 ? -(s.height / 4) : s.height / 4;
  const float offset[4] = {s.width * 0.5F, s.height * 0.5F + shift, 0.5F, 0.0F};
  rsxSetViewport(context, 0, 0, s.width, s.height, 0.0F, 1.0F, scale, offset);
  if (half < 0)
    rsxSetScissor(context, 0, 0, s.width, s.height);
  else
    rsxSetScissor(context, 0, half == 0 ? 0 : halfH, s.width,
                  half == 0 ? halfH : s.height - halfH);
  for (int i = 0; i < 8; i++)
    rsxSetViewportClip(context, i, s.width, s.height);
}

void clearSurface(float r, float g, float b, float a, bool color, bool depth,
                  bool stencil, u32 stencilMask) {
  auto byte = [](float v) {
    return static_cast<u32>(v < 0.0F ? 0.0F : v > 255.0F ? 255.0F : v);
  };
  rsxSetColorMask(context, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G |
                               GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
  rsxSetDepthWriteEnable(context, GCM_TRUE);
  rsxSetStencilMask(context, stencilMask);
  rsxSetClearColor(context, (byte(a) << 24) | (byte(r) << 16) |
                                (byte(g) << 8) | byte(b));
  rsxSetClearDepthStencil(context, 0xffffff00);
  u32 what = 0;
  if (color) what |= GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A;
  if (depth) what |= GCM_CLEAR_Z;
  if (stencil) what |= GCM_CLEAR_S;
  rsxClearSurface(context, what);
}

void beginScreen(float r, float g, float b) {
  setSurface(backBuffer());
  rsxSetZMinMaxControl(context, GCM_FALSE, GCM_TRUE, GCM_FALSE);
  rsxSetUserClipPlaneControl(
      context, GCM_USER_CLIP_PLANE_DISABLE, GCM_USER_CLIP_PLANE_DISABLE,
      GCM_USER_CLIP_PLANE_DISABLE, GCM_USER_CLIP_PLANE_DISABLE,
      GCM_USER_CLIP_PLANE_DISABLE, GCM_USER_CLIP_PLANE_DISABLE);
  rsxSetShadeModel(context, GCM_SHADE_MODEL_SMOOTH);
  rsxSetCullFaceEnable(context, GCM_FALSE);
  rsxSetColorMaskMrt(context, 0);
  clearSurface(r, g, b, 255.0F, true, true, true, 0xFF);
}

void present() {
  // The flip before this one must have reached the TV: its buffer is the one
  // the next frame draws into.
  if (shownOne)
    while (gcmGetFlipStatus() != 0) usleep(200);
  gcmResetFlipStatus();
  shownOne = true;

  rsxSetWriteBackendLabel(context, kFrameLabel, ++frame);
  // Hand over what is written so far first: gcmSetFlip moves the graphics
  // chip's stop mark on by its own size alone, which is past the end of the
  // commands when some of them were not handed over yet.
  rsxFlushBuffer(context);
  gcmSetFlip(context, back);
  rsxFlushBuffer(context);
  gcmSetWaitFlip(context);
  back ^= 1;

  // The half of the stream the next frame fills was read by the frame
  // before this one.
  if (frame >= 2) waitForFrame(frame - 1);
  streamUsed = 0;
}

void finish() {
  static u32 reference = 1;
  rsxFinish(context, reference++);
}

void* stream(u32 bytes, u32* offset) {
  bytes = (bytes + 127) & ~127U;
  if (streamUsed + bytes > kStreamBytes) {
    static bool said = false;
    if (!said)
      std::printf("TyraX PS3: more than %u MB of vertices in one frame\n",
                  kStreamBytes >> 20);
    said = true;
    return nullptr;
  }
  u8* at = streamBase + (frame & 1) * kStreamBytes + streamUsed;
  streamUsed += bytes;
  rsxAddressToOffset(at, offset);
  return at;
}

void Program::load(const u8* vpo, const u8* fpo) {
  vp = reinterpret_cast<const rsxVertexProgram*>(vpo);
  fp = reinterpret_cast<const rsxFragmentProgram*>(fpo);
  u32 size = 0;
  rsxVertexProgramGetUCode(vp, &vpCode, &size);
  void* code = nullptr;
  rsxFragmentProgramGetUCode(fp, &code, &size);
  void* placed = rsxMemalign(64, size);
  std::memcpy(placed, code, size);
  rsxAddressToOffset(placed, &fpOffset);
}

void Program::use() const {
  rsxLoadVertexProgram(context, vp, vpCode);
  rsxLoadFragmentProgramLocation(context, fp, fpOffset, GCM_LOCATION_RSX);
}

const rsxProgramConst* Program::uniform(const char* name) const {
  return rsxVertexProgramGetConst(vp, name);
}

void Program::set(const rsxProgramConst* uniform, const float* values) const {
  if (uniform) rsxSetVertexProgramParameter(context, vp, uniform, values);
}

void bindVec4(int attribute, u32 offset, u32 stride) {
  rsxBindVertexArrayAttrib(context, attribute, 0, offset, stride, 4,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_CELL);
}

void unbind(int attribute) {
  rsxBindVertexArrayAttrib(context, attribute, 0, 0, 0, 0,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
}

bool makeTexture(TextureImage& out, const u8* rgba, int width, int height,
                 bool mipmaps) {
  const int bitsX = log2of(width), bitsY = log2of(height);
  out.linear = (1 << bitsX) != width || (1 << bitsY) != height;
  out.width = width;
  out.height = height;
  out.levels = 1;
  if (mipmaps && !out.linear) out.levels = 1 + (bitsX > bitsY ? bitsX : bitsY);

  u32 texels = 0;
  for (int l = 0; l < out.levels; l++) {
    const int w = width >> l, h = height >> l;
    texels += (w ? w : 1) * (h ? h : 1);
  }
  out.memory = rsxMemalign(128, texels * 4);
  if (!out.memory) {
    std::printf("TyraX PS3: out of graphics memory for a %dx%d texture\n",
                width, height);
    return false;
  }
  rsxAddressToOffset(out.memory, &out.offset);

  u32* to = static_cast<u32*>(out.memory);
  std::vector<u8> level, smaller;
  const u8* from = rgba;
  int w = width, h = height;
  for (int l = 0; l < out.levels; l++) {
    const int bx = log2of(w), by = log2of(h);
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++)
        to[out.linear ? static_cast<u32>(y * w + x) : swizzled(x, y, bx, by)] =
            argb(from + (static_cast<size_t>(y) * w + x) * 4);
    to += w * h;
    if (l + 1 == out.levels) break;
    const int nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;
    smaller.resize(static_cast<size_t>(nw) * nh * 4);
    for (int y = 0; y < nh; y++)
      for (int x = 0; x < nw; x++) {
        const int x0 = w > 1 ? x * 2 : 0, x1 = w > 1 ? x0 + 1 : 0;
        const int y0 = h > 1 ? y * 2 : 0, y1 = h > 1 ? y0 + 1 : 0;
        for (int c = 0; c < 4; c++)
          smaller[(static_cast<size_t>(y) * nw + x) * 4 + c] = static_cast<u8>(
              (from[(y0 * w + x0) * 4 + c] + from[(y0 * w + x1) * 4 + c] +
               from[(y1 * w + x0) * 4 + c] + from[(y1 * w + x1) * 4 + c] + 2) /
              4);
      }
    level.swap(smaller);
    from = level.data();
    w = nw;
    h = nh;
  }
  return true;
}

void freeTexture(TextureImage& t) {
  if (!t.memory) return;
  finish();  // the GPU may still be reading it
  rsxFree(t.memory);
  t.memory = nullptr;
}

void bindTexture(int unit, const TextureImage& t, bool clampS, bool clampT,
                 bool nearest) {
  gcmTexture tex;
  std::memset(&tex, 0, sizeof(tex));
  tex.format = GCM_TEXTURE_FORMAT_A8R8G8B8 |
               (t.linear ? GCM_TEXTURE_FORMAT_LIN : GCM_TEXTURE_FORMAT_SWZ);
  tex.mipmap = t.levels;
  tex.dimension = GCM_TEXTURE_DIMS_2D;
  tex.cubemap = GCM_FALSE;
  tex.remap =
      (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_B_SHIFT) |
      (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_G_SHIFT) |
      (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_R_SHIFT) |
      (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_A_SHIFT) |
      (GCM_TEXTURE_REMAP_COLOR_B << GCM_TEXTURE_REMAP_COLOR_B_SHIFT) |
      (GCM_TEXTURE_REMAP_COLOR_G << GCM_TEXTURE_REMAP_COLOR_G_SHIFT) |
      (GCM_TEXTURE_REMAP_COLOR_R << GCM_TEXTURE_REMAP_COLOR_R_SHIFT) |
      (GCM_TEXTURE_REMAP_COLOR_A << GCM_TEXTURE_REMAP_COLOR_A_SHIFT);
  tex.width = t.width;
  tex.height = t.height;
  tex.depth = 1;
  tex.location = GCM_LOCATION_RSX;
  tex.pitch = !t.linear ? 0 : t.pitch ? t.pitch : t.width * 4;
  tex.offset = t.offset;
  rsxLoadTexture(context, unit, &tex);
  rsxTextureControl(context, unit, GCM_TRUE, 0 << 8, (t.levels - 1) << 8,
                    t.levels > 1 ? GCM_TEXTURE_MAX_ANISO_4
                                 : GCM_TEXTURE_MAX_ANISO_1);
  const u8 mag = nearest ? GCM_TEXTURE_NEAREST : GCM_TEXTURE_LINEAR;
  rsxTextureFilter(context, unit, 0,
                   t.levels > 1 ? GCM_TEXTURE_LINEAR_MIPMAP_LINEAR : mag, mag,
                   GCM_TEXTURE_CONVOLUTION_QUINCUNX);
  auto wrap = [](bool clamp) -> u8 {
    return clamp ? GCM_TEXTURE_CLAMP_TO_EDGE : GCM_TEXTURE_REPEAT;
  };
  rsxTextureWrapMode(context, unit, wrap(clampS), wrap(clampT),
                     GCM_TEXTURE_CLAMP_TO_EDGE, 0, GCM_TEXTURE_ZFUNC_LESS, 0);
}

}  // namespace TyraPs3
