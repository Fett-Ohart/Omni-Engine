/*
# TyraX Xbox 360 target - screen, eDRAM, programs, textures and per-frame
# vertex memory on Xenos (docs/xbox360-target.md).
# Licensed under Apache License 2.0
*/

#include "x360_gpu.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "x360_shaders.h"
#include "xsdk/log.h"
#include "xsdk/present.h"

namespace TyraX360 {
namespace {

constexpr int kWidth = 1280, kHeight = 720;
// Two screens wait their turn while a third is drawn: a frame that runs a
// little late does not cost a whole refresh.
constexpr uint32_t kScreens = 3;
// The system's own menu can hold a frame up, and an emulator that has to make its
// programs first or draws without a graphics card is slow.
constexpr uint32_t kWaitMs = 120000;
constexpr uint32_t kStreamBytes = 16 * 1024 * 1024;  // each of two frames

Surface frame;
uint32_t edramFree = 0;
Surface current;

volatile uint32_t* streams[2] = {};
uint32_t streamUsed = 0;
uint32_t frames = 0;
uint32_t fences[2] = {};

const Program* active = nullptr;
Program filler;  // the sprite program, for clearing
Image fillerWhite;
uint32_t usedByTextures = 0;
double waitedFor = 0, finishedFor = 0;
uint32_t finishes = 0;

[[noreturn]] void stop(const char* what, NTSTATUS status) {
  std::printf("TyraX 360: %s (0x%08X)\n", what,
              static_cast<unsigned>(status));
  std::exit(1);
}

void load(Program& p, const XsdkBuiltShader& vertex,
          const XsdkBuiltShader& pixel, uint32_t inputs) {
  // Every input is four floats out of a stream of its own.
  static const uint32_t usage[3] = {XSDK_USAGE_POSITION, XSDK_USAGE_COLOR,
                                    XSDK_USAGE_TEXCOORD};
  XsdkVertexElement elements[3];
  std::memset(elements, 0, sizeof(elements));
  uint32_t strides[3];
  for (uint32_t i = 0; i < inputs; i++) {
    elements[i].usage = usage[i];
    elements[i].format = XSDK_VERTEX_FLOAT4;
    elements[i].stream = i;
    strides[i] = 16;
  }
  p.builtVertex = &vertex;
  p.builtPixel = &pixel;
  NTSTATUS s =
      xsdk_shader_load(&p.vertex, vertex.container, vertex.container_bytes);
  if (NT_SUCCESS(s))
    s = xsdk_shader_load(&p.pixel, pixel.container, pixel.container_bytes);
  if (NT_SUCCESS(s))
    s = xsdk_shader_set_vertex_layout(&p.vertex, elements, inputs, strides);
  if (!NT_SUCCESS(s)) stop("a shader program did not load", s);
}

}  // namespace

int screenWidth() { return kWidth; }
int screenHeight() { return kHeight; }
const Surface& backBuffer() { return frame; }
uint32_t spareTile() { return XSDK_EDRAM_TILES - edramFree; }
uint32_t spareTiles() { return edramFree; }
uint32_t textureBytes() { return usedByTextures; }
uint32_t frameNumber() { return frames; }
double waited() {
  // What xsdk waits for by itself: room for more orders, while drawing.
  XsdkGpuStats stats;
  xsdk_gpu_stats(&stats);
  return waitedFor + static_cast<double>(stats.waited_us) * 1e-6;
}
void forgetProgram() { active = nullptr; }

void openScreen() {
  if (frame.width) return;
  NTSTATUS s = xsdk_gpu_open();
  if (!NT_SUCCESS(s)) stop("the graphics chip did not start", s);
  uint32_t w = 0, h = 0;
  s = xsdk_present_open(XSDK_DISPLAY_720P, kScreens, 1, &w, &h);
  if (!NT_SUCCESS(s)) stop("no screen", s);
  const uint32_t tiles = xsdk_gpu_target_tiles(kWidth, kHeight);
  frame.width = kWidth;
  frame.height = kHeight;
  frame.colorTile = 0;
  frame.depthTile = tiles;
  edramFree = XSDK_EDRAM_TILES - tiles * 2;
  // Taken before the game loads anything: it must not find the memory gone.
  for (auto& half : streams) {
    half = xsdk_gpu_alloc(kStreamBytes);
    if (!half) stop("no memory for vertices", STATUS_NO_MEMORY);
  }
  loadSprite(filler);
  uint8_t white[4 * 4 * 4];
  std::memset(white, 255, sizeof(white));
  makeTexture(fillerWhite, white, 4, 4, false);
  std::printf("TyraX 360: screen %ux%u, %u eDRAM tiles free\n",
              static_cast<unsigned>(w), static_cast<unsigned>(h),
              static_cast<unsigned>(edramFree));
}

void setSurface(const Surface& s) {
  if (s.format == XSDK_TARGET_8_8_8_8) {
    xsdk_gpu_set_target_at(s.width, s.height, s.colorTile, s.depthTile);
  } else {
    const XsdkColorTarget color = {s.format, s.colorTile};
    xsdk_gpu_set_targets(s.width, s.height, &color, 1, s.depthTile);
  }
  current = s;
  active = nullptr;  // a resolve before this replaced the vertex program
  setWindow(s, -1);
}

void setWindow(const Surface& s, int half) {
  const int halfH = s.height / 2;
  const int shift = half < 0 ? 0 : half == 0 ? -(s.height / 4) : s.height / 4;
  // The middle of a pixel is at .5 for the engine, at a whole number here.
  xsdk_gpu_set_viewport(-0.5F, static_cast<float>(shift) - 0.5F,
                        static_cast<float>(s.width),
                        static_cast<float>(s.height), 0.0F, 1.0F);
  if (half < 0)
    xsdk_gpu_set_scissor(0, 0, s.width, s.height);
  else
    xsdk_gpu_set_scissor(0, half == 0 ? 0 : halfH, s.width,
                         half == 0 ? halfH : s.height - halfH);
}

// The chip clears by itself only while it copies a picture out, so a clear in
// the middle of a frame is a rectangle over everything.
void clearSurface(float r, float g, float b, float a, bool color, bool depth,
                  uint8_t stencilMask) {
  uint32_t address = 0;
  float* v = static_cast<float*>(stream(3 * 16, &address));
  if (!v) return;
  static const float corners[3][4] = {
      {-1, -1, 0, 0}, {3, -1, 0, 0}, {-1, 3, 0, 0}};
  std::memcpy(v, corners, sizeof(corners));
  use(filler);
  const float uniforms[8] = {r / 255.0F, g / 255.0F, b / 255.0F, a / 255.0F,
                             1.0F,       0.0F,       0.0F,       0.0F};
  xsdk_gpu_set_vertex_constants(X360_SPRITE_VERT_PUSH, uniforms, 2);
  bindTexture(fillerWhite, true, true);
  XsdkDepthStencil d;
  std::memset(&d, 0, sizeof(d));
  d.depth_test = d.depth_write = depth;
  d.depth_compare = XSDK_COMPARE_ALWAYS;
  d.stencil_test = stencilMask != 0;
  d.stencil_compare = XSDK_COMPARE_ALWAYS;
  d.stencil_pass = d.stencil_fail = d.stencil_depth_fail = XSDK_STENCIL_REPLACE;
  d.stencil_read_mask = 0xFF;
  d.stencil_write_mask = stencilMask;
  XsdkDepthStencilState ds;
  xsdk_gpu_depth_stencil_state(&ds, &d);
  xsdk_gpu_set_depth_stencil(&ds);
  const XsdkBlend plain = {XSDK_BLEND_ONE,
                           XSDK_BLEND_ZERO,
                           XSDK_BLEND_OP_ADD,
                           XSDK_BLEND_ONE,
                           XSDK_BLEND_ZERO,
                           XSDK_BLEND_OP_ADD,
                           color ? static_cast<uint32_t>(XSDK_WRITE_ALL) : 0U,
                           false};
  XsdkBlendState bs;
  xsdk_gpu_blend_state(&bs, &plain);
  xsdk_gpu_set_blend(&bs);
  xsdk_gpu_set_vertices(0, address, 3 * 16);
  xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, 3);
}

void beginScreen(float r, float g, float b) {
  // What the chip's vertex cache still holds of this half is two frames old.
  xsdk_gpu_invalidate(xsdk_gpu_address(streams[frames & 1]), kStreamBytes);
  setSurface(frame);
  clearSurface(r, g, b, 255.0F, true, true, 0xFF);
}

void present() {
  using Clock = std::chrono::steady_clock;
  const auto before = Clock::now();
  uint32_t address = 0;
  const NTSTATUS s = xsdk_present_begin(&address, kWaitMs);
  if (!NT_SUCCESS(s)) stop("the screen stopped answering", s);
  xsdk_gpu_set_target_at(frame.width, frame.height, frame.colorTile,
                         frame.depthTile);
  // Clearing the depth here is free and starts the chip's fast rejection of
  // hidden pixels for the next frame.
  xsdk_gpu_set_resolve_clears(true, true);
  xsdk_gpu_resolve(address, frame.width, frame.height, 0xFF000000U);
  xsdk_present_end();
  active = nullptr;
  fences[frames & 1] = xsdk_gpu_fence();
  frames++;
  // The half the next frame fills was read by the frame before this one.
  if (frames >= 2) {
    const NTSTATUS w = xsdk_gpu_wait(fences[frames & 1], kWaitMs);
    if (!NT_SUCCESS(w)) stop("the graphics chip stopped", w);
  }
  streamUsed = 0;
  waitedFor += std::chrono::duration<double>(Clock::now() - before).count();
}

void finish() {
  const auto before = std::chrono::steady_clock::now();
  xsdk_gpu_wait(xsdk_gpu_fence(), kWaitMs);
  const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count();
  waitedFor += took, finishedFor += took, finishes++;
}
Waits waits() {
  XsdkGpuStats stats;
  xsdk_gpu_stats(&stats);
  return {waitedFor - finishedFor, finishedFor, static_cast<double>(stats.waited_us) * 1e-6, finishes, stats.dwords};
}

void* stream(uint32_t bytes, uint32_t* address) {
  // Whole cache lines, so no draw shares one with vertices not written yet.
  bytes = (bytes + 127) & ~127U;
  if (streamUsed + bytes > kStreamBytes) {
    static bool said = false;
    if (!said)
      std::printf("TyraX 360: more than %u MB of vertices in one frame\n",
                  static_cast<unsigned>(kStreamBytes >> 20));
    said = true;
    return nullptr;
  }
  volatile uint32_t* at = streams[frames & 1] + streamUsed / 4;
  *address = xsdk_gpu_address(at);
  streamUsed += bytes;
  // xsdk's memcpy keeps to the stores this memory takes.
  return const_cast<uint32_t*>(at);
}

void loadBag(Program& p, int kind, bool textured) {
  static const XsdkBuiltShader* const vertex[4] = {
      &x360_bag_color_vert, &x360_bag_lights_vert, &x360_bag_lit_vert,
      &x360_bag_env_vert};
  load(p, *vertex[kind], textured ? x360_textured_frag : x360_plain_frag, 3);
}

void loadSprite(Program& p) { load(p, x360_sprite_vert, x360_sprite_frag, 1); }

void use(const Program& p) {
  if (active == &p) return;
  active = &p;
  xsdk_gpu_set_shaders(&p.vertex, &p.pixel);
  xsdk_built_shader_set_literals(static_cast<const XsdkBuiltShader*>(p.builtVertex));
  xsdk_built_shader_set_literals(static_cast<const XsdkBuiltShader*>(p.builtPixel));
}

void halve(const uint8_t* from, int w, int h, std::vector<uint8_t>& to) {
  const int nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;
  to.resize(static_cast<size_t>(nw) * nh * 4);
  for (int y = 0; y < nh; y++)
    for (int x = 0; x < nw; x++) {
      const int x0 = w > 1 ? x * 2 : 0, x1 = w > 1 ? x0 + 1 : 0;
      const int y0 = h > 1 ? y * 2 : 0, y1 = h > 1 ? y0 + 1 : 0;
      for (int c = 0; c < 4; c++)
        to[(static_cast<size_t>(y) * nw + x) * 4 + c] = static_cast<uint8_t>(
            (from[(y0 * w + x0) * 4 + c] + from[(y0 * w + x1) * 4 + c] +
             from[(y1 * w + x0) * 4 + c] + from[(y1 * w + x1) * 4 + c] + 2) /
            4);
    }
}

bool makeTexture(Image& out, const uint8_t* rgba, int width, int height,
                 bool mipmaps) {
  uint32_t levels = 1;
  if (mipmaps)
    while ((width >> levels) || (height >> levels)) levels++;
  const NTSTATUS s = xsdk_texture_create(&out.texture, XSDK_FORMAT_A8R8G8B8,
                                         width, height, levels, true);
  if (!NT_SUCCESS(s)) {
    std::printf("TyraX 360: no graphics memory for a %dx%d texture\n", width,
                height);
    return false;
  }
  usedByTextures += out.texture.size_bytes;
  out.width = width;
  out.height = height;
  out.ready = true;

  std::vector<uint8_t> level, smaller;
  std::vector<uint32_t> words;
  const uint8_t* from = rgba;
  int w = width, h = height;
  for (uint32_t l = 0;; l++) {
    words.resize(static_cast<size_t>(w) * h);
    for (size_t i = 0; i < words.size(); i++) {
      const uint8_t* p = from + i * 4;
      words[i] = (static_cast<uint32_t>(p[3]) << 24) |
                 (static_cast<uint32_t>(p[0]) << 16) |
                 (static_cast<uint32_t>(p[1]) << 8) | p[2];
    }
    xsdk_texture_upload(&out.texture, l, words.data(), w * 4);
    if (l + 1 == levels) break;
    const int nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;
    halve(from, w, h, smaller);
    level.swap(smaller);
    from = level.data();
    w = nw;
    h = nh;
  }
  xsdk_gpu_invalidate(out.texture.address, out.texture.size_bytes);
  return true;
}

bool loadPacked(Image& out, const char* png, int width, int height,
                bool mipmaps) {
  std::FILE* f = std::fopen((std::string(png) + ".dds").c_str(), "rb");
  if (!f) return false;
  uint8_t head[128];
  auto little = [&](int at) {
    return head[at] | head[at + 1] << 8 | head[at + 2] << 16 |
           static_cast<uint32_t>(head[at + 3]) << 24;
  };
  const bool ours = std::fread(head, 1, sizeof(head), f) == sizeof(head) &&
                    std::memcmp(head + 32, "OMNI", 4) == 0 &&
                    little(12) == static_cast<uint32_t>(height) &&
                    little(16) == static_cast<uint32_t>(width);
  const bool alpha = std::memcmp(head + 84, "DXT5", 4) == 0;
  const uint32_t levels = mipmaps ? little(28) : 1;
  if (!ours ||
      !NT_SUCCESS(xsdk_texture_create(
          &out.texture, alpha ? XSDK_FORMAT_DXT5 : XSDK_FORMAT_DXT1, width,
          height, levels, true))) {
    std::fclose(f);
    return false;
  }
  usedByTextures += out.texture.size_bytes;
  std::vector<uint16_t> blocks;
  int w = width, h = height;
  bool whole = true;
  for (uint32_t l = 0; l < levels && whole; l++) {
    const size_t row = static_cast<size_t>((w + 3) / 4) * (alpha ? 8 : 4);
    blocks.resize(row * ((h + 3) / 4));
    whole = std::fread(blocks.data(), 2, blocks.size(), f) == blocks.size();
    for (uint16_t& b : blocks) b = __builtin_bswap16(b);  // the file: little end
    xsdk_texture_upload(&out.texture, l, blocks.data(), row * 2);
    w = w > 1 ? w / 2 : 1;
    h = h > 1 ? h / 2 : 1;
  }
  std::fclose(f);
  out.ready = true;
  if (!whole) {
    std::printf("TyraX 360: %s.dds is cut short\n", png);
    freeTexture(out);
    return false;
  }
  out.width = width;
  out.height = height;
  out.cutout = little(36) != 0;
  xsdk_gpu_invalidate(out.texture.address, out.texture.size_bytes);
  return true;
}

bool makeTarget(Image& out, int width, int height) {
  NTSTATUS s = xsdk_texture_create(&out.texture, XSDK_FORMAT_A8R8G8B8, width,
                                   height, 1, true);
  if (!NT_SUCCESS(s)) return false;
  xsdk_texture_base_at_corner(&out.texture);  // where a resolve writes
  usedByTextures += out.texture.size_bytes;
  out.width = width;
  out.height = height;
  out.ready = true;
  return true;
}

void freeTexture(Image& t) {
  if (!t.ready) return;
  finish();  // the chip may still be reading it
  usedByTextures -= t.texture.size_bytes;
  xsdk_texture_free(&t.texture);
  t.ready = false;
}

void resolve(const Image& to) {
  xsdk_gpu_set_resolve_clears(false, false);
  xsdk_gpu_resolve_texture(&to.texture, 0);
  active = nullptr;
}

void bindTexture(const Image& t, bool clampS, bool clampT, bool nearest) {
  // Eight samplers, each worked out once.
  static XsdkSamplerState states[8];
  static bool made[8] = {};
  const int n = (clampS ? 1 : 0) | (clampT ? 2 : 0) | (nearest ? 4 : 0);
  if (!made[n]) {
    made[n] = true;
    XsdkSampler s;
    std::memset(&s, 0, sizeof(s));
    s.mag_filter = s.min_filter = s.mip_filter =
        nearest ? XSDK_FILTER_POINT : XSDK_FILTER_LINEAR;
    s.address_u = clampS ? XSDK_ADDRESS_CLAMP : XSDK_ADDRESS_WRAP;
    s.address_v = clampT ? XSDK_ADDRESS_CLAMP : XSDK_ADDRESS_WRAP;
    s.max_anisotropy = nearest ? 0 : 4;
    xsdk_texture_sampler_state(&states[n], &s);
  }
  xsdk_gpu_set_texture(0, &t.texture, &states[n]);
}

}  // namespace TyraX360
