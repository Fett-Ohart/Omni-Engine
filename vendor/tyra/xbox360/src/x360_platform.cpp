/*
# TyraX Xbox 360 target - the engine's drawing hooks (platform/pc.hpp) on
# Xenos (docs/xbox360-target.md).
# Licensed under Apache License 2.0
#
# The PS3's version (vendor/tyra/ps3/src/ps3_platform.cpp) step by step: a
# program for each kind of bag, the same stencil shadow mask, the same blends.
# What differs is the chip: it has no alpha test (the pixel programs drop the
# pixel), and a picture that is read has to be copied out of eDRAM first.
*/

#include "platform/billboard_expand.hpp"
#include "platform/pc.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <utility>
#include <vector>

#include "pc_postfx.hpp"
#include "ps3_spu.hpp"
#include "x360_gpu.hpp"

#include "renderer/core/renderer_core.hpp"
#include "renderer/core/paths/path1/vif1_queue.hpp"
#include "renderer/core/2d/sprite/sprite.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_info_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_color_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_lighting_bag.hpp"
#include "renderer/3d/pipeline/static/core/bag/stapip_texture_bag.hpp"
#include "renderer/core/texture/models/texture.hpp"
#include "renderer/core/texture/texture_data.hpp"

extern int tyraPcHardwareShadow;  // x360_system.cpp

extern "C" size_t tyraX360FreeRamBytes(void);  // x360_system.cpp

namespace Tyra {
namespace Platform {
namespace Pc {
namespace {

using TyraX360::Image;
using TyraX360::Surface;

// --- programs: one for each kind of bag, with and without a texture ---
enum Kind { Colour, ColourLights, Lit, Env, kKinds };
TyraX360::Program programs[kKinds][2];
TyraX360::Program spriteProgram;
Image white;

// The vertex programs' push constants (shaders/x360_bag.glsl), in its order.
struct BagUniforms {
  float model[16], viewProj[16];
  float scale[4], fog[4], fogColor[4], single[4];
  union {
    struct {
      float dirs[3][4], cols[4][4];
    } lit;
    struct {
      float right[4], up[4];
    } env;
    float spot[15][4];
  } more;
};
constexpr unsigned int kCommon = 12;  // registers before `more`
constexpr unsigned int kMore[kKinds] = {0, 15, 7, 2};

void loadPrograms() {
  for (int k = 0; k < kKinds; k++)
    for (int t = 0; t < 2; t++) TyraX360::loadBag(programs[k][t], k, t != 0);
  TyraX360::loadSprite(spriteProgram);
  u8 all[4 * 4 * 4];
  std::memset(all, 255, sizeof(all));
  TyraX360::makeTexture(white, all, 4, 4, false);
}

// --- render targets: an image for each PS2 VRAM address ---
std::unordered_map<unsigned int, Image> renderTargets;
std::unordered_map<const Texture*, unsigned int> shownTargets;
Surface targetSurface;
unsigned int targetAddress = 0;
int targetSize = 0;
int splitHalf = -1;  // splitView: 0 top, 1 bottom, -1 the whole frame

std::unordered_map<const Texture*, Image> textures;

enum class MaskMode { Colour, Convex, Count };
MaskMode maskMode = MaskMode::Colour;

// --- the chip's state for one draw ---
struct Draw {
  bool depthTest = false, depthWrite = false;
  u32 depthFunc = XSDK_COMPARE_LESS_EQUAL;
  bool stencil = false;
  u32 stencilFunc = XSDK_COMPARE_ALWAYS, stencilPass = XSDK_STENCIL_KEEP;
  u8 stencilRef = 0, stencilRead = 0xFF, stencilWrite = 0;
  u32 writes = XSDK_WRITE_ALL;
  bool blend = false;
  u32 mine = XSDK_BLEND_ONE, theirs = XSDK_BLEND_ZERO;
  u32 mineAlpha = XSDK_BLEND_ONE, theirsAlpha = XSDK_BLEND_ZERO;
  u32 how = XSDK_BLEND_OP_ADD;

  void mix(u32 a, u32 b, u32 op = XSDK_BLEND_OP_ADD) {
    blend = true;
    mine = mineAlpha = a;
    theirs = theirsAlpha = b;
    how = op;
  }
  void apply() const {
    XsdkDepthStencil d;
    std::memset(&d, 0, sizeof(d));
    d.depth_test = depthTest;
    d.depth_write = depthWrite;
    d.depth_compare = depthFunc;
    d.stencil_test = stencil;
    d.stencil_compare = stencilFunc;
    d.stencil_pass = stencilPass;
    d.stencil_reference = stencilRef;
    d.stencil_read_mask = stencilRead;
    d.stencil_write_mask = stencilWrite;
    XsdkDepthStencilState ds;
    xsdk_gpu_depth_stencil_state(&ds, &d);
    xsdk_gpu_set_depth_stencil(&ds);
    XsdkBlend b;
    std::memset(&b, 0, sizeof(b));
    b.color_source = blend ? mine : static_cast<u32>(XSDK_BLEND_ONE);
    b.color_dest = blend ? theirs : static_cast<u32>(XSDK_BLEND_ZERO);
    b.color_op = blend ? how : static_cast<u32>(XSDK_BLEND_OP_ADD);
    b.alpha_source = blend ? mineAlpha : static_cast<u32>(XSDK_BLEND_ONE);
    b.alpha_dest = blend ? theirsAlpha : static_cast<u32>(XSDK_BLEND_ZERO);
    b.alpha_op = b.color_op;
    b.write_mask = writes;
    XsdkBlendState bs;
    xsdk_gpu_blend_state(&bs, &b);
    xsdk_gpu_set_blend(&bs);
  }
};

void blendConstant(float alpha) {
  const float c[4] = {0.0F, 0.0F, 0.0F, alpha > 1.0F ? 1.0F : alpha};
  xsdk_gpu_set_blend_constants(c);
}

// The PC's applyMaskState: bit 7 of the stencil is the shadow, bits 0-6 the
// volume count.
void applyMaskState(Draw& to, const StaPipBag* bag) {
  const PipelineInfoBag* info = bag->info;
  if (maskMode == MaskMode::Convex) {
    float a = 128.0F;
    if (bag->color && bag->color->single) a = bag->color->single->a;
    else if (bag->color && bag->color->many) a = bag->color->many[0].a;
    to.writes = 0;
    to.stencil = true;
    to.stencilWrite = 0x80;
    to.stencilRef = a >= 64.0F ? 0x80 : 0;
    to.stencilPass = XSDK_STENCIL_REPLACE;
  } else if (maskMode == MaskMode::Count) {
    const bool down = info && info->subtractiveBlendFix != 0;
    to.writes = 0;
    to.stencil = true;
    to.stencilWrite = 0x7F;
    to.stencilPass =
        down ? XSDK_STENCIL_DECREMENT_WRAP : XSDK_STENCIL_INCREMENT_WRAP;
  } else if (info && info->dateLit) {
    to.stencil = true;  // only where no shadow fell
    to.stencilFunc = XSDK_COMPARE_EQUAL;
    to.stencilRead = 0x80;
  }
}

// The PS2 pixel formats as RGBA8, the GS's alpha 128 as 255 (pc_platform.cpp).
void toRgba(const Texture* tex, std::vector<u8>& out) {
  const TextureData* d = tex->core;
  const int count = d->width * d->height;
  out.assign(static_cast<size_t>(count) * 4, 255);
  auto alpha = [](u8 a) -> u8 {
    return a >= 128 ? 255 : static_cast<u8>(a * 2);
  };
  const u8* src = d->data;
  const u8* clut = tex->clut ? tex->clut->data : nullptr;
  for (int i = 0; i < count; i++) {
    u8* o = &out[static_cast<size_t>(i) * 4];
    const u8* c = nullptr;
    if (d->bpp == bpp32) {
      c = src + i * 4;
    } else if (d->bpp == bpp24) {
      std::memcpy(o, src + i * 3, 3);
      continue;
    } else if (clut && (d->bpp == bpp8 || d->bpp == bpp4)) {
      int index = d->bpp == bpp8 ? src[i]
                                 : ((i & 1) ? src[i / 2] >> 4 : src[i / 2] & 15);
      // The GS's CSM1 order swaps the middle two groups of 8 in every 32.
      if (d->bpp == bpp8 && (index & 0x18) == 0x08) index += 8;
      else if (d->bpp == bpp8 && (index & 0x18) == 0x10) index -= 8;
      c = clut + index * 4;
    }
    if (!c) continue;
    o[0] = c[0];
    o[1] = c[1];
    o[2] = c[2];
    o[3] = alpha(c[3]);
  }
}

/** Leaves, grass, a fence: nearly every pixel is there or is not. */
bool isCutout(const std::vector<u8>& rgba) {
  size_t clear = 0, solid = 0;
  const size_t count = rgba.size() / 4;
  for (size_t i = 0; i < count; i++) {
    const u8 a = rgba[i * 4 + 3];
    if (a <= 8) clear++;
    if (a >= 247) solid++;
  }
  return clear * 20 > count && solid * 20 > count &&
         (clear + solid) * 20 > count * 17;
}

const Image& textureFor(Texture* tex, bool mipmaps) {
  auto shown = shownTargets.find(tex);
  if (shown != shownTargets.end()) {
    auto t = renderTargets.find(shown->second);
    if (t != renderTargets.end()) return t->second;
  }
  auto it = textures.find(tex);
  if (it != textures.end()) return it->second.ready ? it->second : white;
  Image image;
  if (!tex->sourcePath.empty() && tex->core &&
      TyraX360::loadPacked(image, tex->sourcePath.c_str(), tex->core->width,
                           tex->core->height, mipmaps)) {
  } else if (tex->core && tex->core->data) {
    static std::vector<u8> rgba;  // kept: a scene loads many in a row
    toRgba(tex, rgba);
    TyraX360::makeTexture(image, rgba.data(), tex->core->width,
                          tex->core->height, mipmaps);
    image.cutout = isCutout(rgba);
  }
  const auto& kept = textures[tex] = image;
  return kept.ready ? kept : white;
}

/** Returns whether the picture is a cutout. `whole`: shown once at most, so it
 * stops at its edge. */
bool bind(Texture* tex, bool mipmaps, bool whole = false) {
  const auto& image = textureFor(tex, mipmaps);
  const texwrap_t* w = tex->getWrapSettings();
  auto clamp = [](unsigned char m) { return m == Clamp || m == RegionClamp; };
  TyraX360::bindTexture(image, whole || clamp(w->horizontal),
                        whole || clamp(w->vertical));
  return image.cutout;
}

// A vec4 stream for the chip; false when the frame's vertex memory is used up.
bool upload(const void* data, u32 count, u32* address) {
  void* to = TyraX360::stream(count * 16, address);
  if (!to) return false;
  std::memcpy(to, data, static_cast<size_t>(count) * 16);
  return true;
}

/** Two triangles of the sprite program: x, y, u, v at each of six corners. */
void drawRectangle(const float quad[6][4], const float color[4], float depth) {
  u32 address = 0;
  if (!upload(quad, 6, &address)) return;
  const float uniforms[8] = {color[0], color[1], color[2], color[3],
                             depth,    0.0F,     0.0F,     0.0F};
  xsdk_gpu_set_vertex_constants(0, uniforms, 2);
  xsdk_gpu_set_vertices(0, address, 6 * 16);
  xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, 6);
}

const float kWholeScreen[6][4] = {{-1, 1, 0, 0}, {1, 1, 1, 0}, {-1, -1, 0, 1},
                                  {1, 1, 1, 0},  {1, -1, 1, 1}, {-1, -1, 0, 1}};
const float kPlain[4] = {1.0F, 1.0F, 1.0F, 1.0F};

/** A picture over the whole surface: what an earlier copy-out left behind. */
void putBack(const Image& image) {
  TyraX360::use(spriteProgram);
  TyraX360::bindTexture(image, true, true, true);
  Draw().apply();
  drawRectangle(kWholeScreen, kPlain, 0.0F);
}

// One line every five seconds: there is no other way to read a game's speed
// from outside.
void countFrame() {
  using Clock = std::chrono::steady_clock;
  static Clock::time_point since = Clock::now(), last = since;
  static u32 frames = 0;
  static double slowest = 0.0;
  const auto now = Clock::now();
  const double took =
      std::chrono::duration<double, std::milli>(now - last).count();
  last = now;
  if (took > slowest) slowest = took;
  frames++;
  const double all = std::chrono::duration<double>(now - since).count();
  if (all < 5.0) return;
  // Every part of the game shares one memory: watch it from the first scene on.
  static size_t least = ~static_cast<size_t>(0);
  const size_t memory = tyraX360FreeRamBytes();
  if (memory < least) least = memory;
  std::printf("TyraX 360: %.1f frames a second, slowest %.1f ms, "
              "%.1f MB of textures, %.0f MB of memory free (least %.0f)\n",
              frames / all, slowest, TyraX360::textureBytes() / 1048576.0,
              memory / 1048576.0, least / 1048576.0);
  static TyraX360::Waits told = {};
  const TyraX360::Waits w = TyraX360::waits();
  std::printf("TyraX 360: each picture: %.1f ms waiting for its turn, %.1f ms in %.1f "
              "stops for the chip, %.1f ms for room for orders; %.0f KB of orders\n",
              (w.turn - told.turn) * 1000 / frames,
              (w.finish - told.finish) * 1000 / frames,
              static_cast<double>(w.finishes - told.finishes) / frames,
              (w.room - told.room) * 1000 / frames,
              static_cast<double>(w.words - told.words) / 256 / frames);
  told = w;
  TyraPs3::Spu::tellReport(frames);
  std::fflush(stdout);
  since = now;
  frames = 0;
  slowest = 0.0;
}

// --- the full-screen effects (pc_postfx.hpp has the list of rectangles) ---
class PostDevice {
 public:
  bool hasPrevious() {
    wantPrevious = true;
    return previousReady;
  }

  /** Before the first rectangle of a pass. False without the memory. */
  bool begin(const RendererSettings& settings) {
    const int w = static_cast<int>(settings.getWidth());
    const int h = static_cast<int>(settings.getHeight());
    const Surface& frame = TyraX360::backBuffer();
    if (failed || !size(PostFx::Image::Frame, frame.width, frame.height) ||
        !size(PostFx::Image::Copy, frame.width, frame.height) ||
        !size(PostFx::Image::Half, w / 2, h / 2) ||
        !size(PostFx::Image::Low0, w / 8, h / 8) ||
        !size(PostFx::Image::Low1, w / 8, h / 8)) {
      if (!failed) std::printf("TyraX 360: no memory for the screen effects\n");
      failed = true;
      return false;
    }
    // The small pictures side by side in what the frame leaves of eDRAM.
    u32 tile = TyraX360::spareTile();
    for (PostFx::Image i :
         {PostFx::Image::Half, PostFx::Image::Low0, PostFx::Image::Low1}) {
      Surface& s = of(i).surface;
      s.colorTile = tile;
      s.depthTile = frame.depthTile;  // no depth test and no depth writes
      tile += xsdk_gpu_target_tiles(s.width, s.height);
    }
    of(PostFx::Image::Frame).surface = frame;
    if (tile > XSDK_EDRAM_TILES) {
      std::printf("TyraX 360: the screen effects do not fit in eDRAM\n");
      failed = true;
      return false;
    }
    if (!noise.ready) {
      static u8 pixels[64 * 64 * 4];
      PostFx::noise(pixels);
      TyraX360::makeTexture(noise, pixels, 64, 64, false);
    }
    into = PostFx::Image::Frame;
    TyraX360::setSurface(frame);
    of(into).fresh = false;  // drawn into since it was last copied out
    return true;
  }

  void end() {
    TyraX360::setSurface(TyraX360::backBuffer());
    if (splitHalf >= 0)
      TyraX360::setWindow(TyraX360::backBuffer(), splitHalf);
  }

  /** The frame as it will be shown, for the next frame's motion blur. */
  void keep() {
    if (!wantPrevious) return;
    const Surface& frame = TyraX360::backBuffer();
    if (!previous.ready &&
        !TyraX360::makeTarget(previous, frame.width, frame.height)) {
      wantPrevious = false;
      return;
    }
    TyraX360::setSurface(frame);
    TyraX360::resolve(previous);
    previousReady = true;
    wantPrevious = false;
  }

  void draw(const PostFx::Quad& q) {
    using PostFx::Mix;
    using Name = PostFx::Image;
    if (q.to == Name::Copy) {
      // Only ever the whole frame, as it is: that is what copying out does.
      select(Name::Frame);
      TyraX360::resolve(of(Name::Copy).image);
      TyraX360::setSurface(of(into).surface);
      return;
    }
    const bool drawn = q.from == Name::Frame || q.from == Name::Half ||
                       q.from == Name::Low0 || q.from == Name::Low1;
    if (drawn && !of(q.from).fresh) {
      select(q.from);
      TyraX360::resolve(of(q.from).image);
      of(q.from).fresh = true;
      TyraX360::setSurface(of(into).surface);
    }
    select(q.to);
    of(q.to).fresh = false;

    TyraX360::use(spriteProgram);
    const Image& image = q.from == Name::Noise      ? noise
                         : q.from == Name::White    ? white
                         : q.from == Name::Previous ? previous
                                                    : of(q.from).image;
    const bool clamp = q.from != Name::Noise;
    TyraX360::bindTexture(image, clamp, clamp, !q.linear);

    Draw d;
    d.writes = XSDK_WRITE_RED | XSDK_WRITE_GREEN | XSDK_WRITE_BLUE;
    if (q.mix == Mix::Add) {
      d.mix(XSDK_BLEND_ONE, XSDK_BLEND_ONE);
    } else if (q.mix == Mix::Sub) {
      d.mix(XSDK_BLEND_ONE, XSDK_BLEND_ONE, XSDK_BLEND_OP_REVERSE_SUBTRACT);
    } else if (q.mix == Mix::Lerp) {
      blendConstant(q.amount);
      d.mix(XSDK_BLEND_CONSTANT_ALPHA, XSDK_BLEND_ONE_MINUS_CONSTANT_ALPHA);
    } else if (q.mix == Mix::Gain) {
      d.mix(XSDK_BLEND_DST_COLOR, XSDK_BLEND_SRC_COLOR);
      d.mineAlpha = XSDK_BLEND_ONE;
      d.theirsAlpha = XSDK_BLEND_ZERO;
    }
    d.depthTest = q.depth >= 0.0F;
    d.apply();

    const float x0 = q.x0 * 2.0F - 1.0F, x1 = q.x1 * 2.0F - 1.0F;
    const float y0 = 1.0F - q.y0 * 2.0F, y1 = 1.0F - q.y1 * 2.0F;
    const float corners[6][4] = {{x0, y0, q.u0, q.v0}, {x1, y0, q.u1, q.v0},
                                 {x0, y1, q.u0, q.v1}, {x1, y0, q.u1, q.v0},
                                 {x1, y1, q.u1, q.v1}, {x0, y1, q.u0, q.v1}};
    const float color[4] = {q.color[0], q.color[1], q.color[2], 1.0F};
    drawRectangle(corners, color, q.depth >= 0.0F ? q.depth : 0.0F);
  }

 private:
  struct Picture {
    Surface surface;
    Image image;  // the copy in main memory
    bool fresh = false;
  };
  Picture pictures[8];
  Image noise, previous;
  PostFx::Image into = PostFx::Image::Frame;
  bool failed = false, wantPrevious = false, previousReady = false;

  Picture& of(PostFx::Image i) { return pictures[static_cast<int>(i)]; }

  void select(PostFx::Image i) {
    if (i == into) return;
    into = i;
    TyraX360::setSurface(of(i).surface);
  }

  bool size(PostFx::Image name, int w, int h) {
    Picture& p = of(name);
    if (p.image.ready && p.image.width == w && p.image.height == h) return true;
    TyraX360::freeTexture(p.image);
    p.surface.width = w;
    p.surface.height = h;
    return TyraX360::makeTarget(p.image, w, h);
  }
};

PostDevice postDevice;

}  // namespace

float initWindow(RendererCore*) {
  if (!tyraPcHardwareShadow) return 1.0F;
  static bool open = false;
  if (!open) {
    open = true;
    TyraX360::openScreen();
    loadPrograms();
    TyraX360::beginScreen(0, 0, 0);
  }
  return TyraX360::screenAspect();
}

void beginFrame(RendererCore*, const Color& clear) {
  splitHalf = -1;
  TyraX360::beginScreen(clear.r, clear.g, clear.b);
}

void endFrame(RendererCore*) {
  Vif1Queue::beforeForeignWork();
  postDevice.keep();
  TyraX360::present();
  countFrame();
}

void splitView(int half) {
  Vif1Queue::beforeForeignWork();  // recorded draws belong to the last half
  splitHalf = half;
  if (targetSize == 0) TyraX360::setWindow(TyraX360::backBuffer(), half);
}

void beginTarget(Texture* target, unsigned int address,
                 unsigned int shownAddress, int size, const Color& clear,
                 bool doClear) {
  Vif1Queue::beforeForeignWork();
  const u32 tiles = xsdk_gpu_target_tiles(size, size);
  if (tiles * 2 > TyraX360::spareTiles()) {
    // TODO: a larger one would need the frame copied out and put back.
    std::printf("TyraX 360: a %d render target does not fit beside the frame\n",
                size);
    return;
  }
  Image& t = renderTargets[address];
  const bool fresh = !t.ready || t.width != size;
  if (fresh) {
    TyraX360::freeTexture(t);
    if (!TyraX360::makeTarget(t, size, size)) {
      std::printf("TyraX 360: no memory for a %d render target\n", size);
      renderTargets.erase(address);
      return;
    }
  }
  if (target) shownTargets[target] = shownAddress;
  targetSurface.width = targetSurface.height = size;
  targetSurface.colorTile = TyraX360::spareTile();
  targetSurface.depthTile = targetSurface.colorTile + tiles;
  targetSize = size;
  targetAddress = address;
  TyraX360::setSurface(targetSurface);
  // eDRAM holds the last target drawn there, whichever that was: without a
  // clear this one's own picture goes back first.
  TyraX360::clearSurface(clear.r, clear.g, clear.b,
                         clear.a >= 128.0F ? 255.0F : clear.a * 2.0F,
                         doClear || fresh, true, 0xFF);
  if (!doClear && !fresh) putBack(t);
}

void endTarget() {
  Vif1Queue::beforeForeignWork();
  if (targetSize == 0) return;
  TyraX360::resolve(renderTargets[targetAddress]);
  targetSize = 0;
  TyraX360::setSurface(TyraX360::backBuffer());
  if (splitHalf >= 0) TyraX360::setWindow(TyraX360::backBuffer(), splitHalf);
}

void showTarget(Texture* target, unsigned int shownAddress) {
  if (target) shownTargets[target] = shownAddress;
}

void forgetTexture(const Texture* texture) {
  auto it = textures.find(texture);
  if (it != textures.end()) {
    TyraX360::freeTexture(it->second);
    textures.erase(it);
  }
  shownTargets.erase(texture);
}

void alphaMask(AlphaMaskStep step) {
  Vif1Queue::beforeForeignWork();
  switch (step) {
    case AlphaMaskStep::Begin:
    case AlphaMaskStep::MaskClear:
      TyraX360::clearSurface(0, 0, 0, 0, false, false, 0x80);
      if (step == AlphaMaskStep::Begin) maskMode = MaskMode::Convex;
      break;
    case AlphaMaskStep::BeginKeep:
      maskMode = MaskMode::Convex;
      break;
    case AlphaMaskStep::CountBegin:
      TyraX360::clearSurface(0, 0, 0, 0, false, false, 0x7F);
      maskMode = MaskMode::Count;
      break;
    case AlphaMaskStep::CountResolve: {
      // count != 0 -> set the mask bit, over the whole screen.
      TyraX360::use(spriteProgram);
      TyraX360::bindTexture(white, true, true);
      Draw d;
      d.writes = 0;
      d.stencil = true;
      d.stencilWrite = 0x80;
      d.stencilRead = 0x7F;
      d.stencilFunc = XSDK_COMPARE_NOT_EQUAL;
      d.stencilRef = 0x80;
      d.stencilPass = XSDK_STENCIL_REPLACE;
      d.apply();
      drawRectangle(kWholeScreen, kPlain, 0.0F);
      maskMode = MaskMode::Colour;
      break;
    }
    case AlphaMaskStep::End:
    case AlphaMaskStep::CountAbort:
      maskMode = MaskMode::Colour;
      break;
  }
}

void drawStaticBag(RendererCore* core, const StaPipBag* bag,
                   const RendererCoreSpotLight* const* lights,
                   unsigned int lightCount) {
  static Platform::BillboardExpander billboards;
  bag = billboards.expand(bag);
  if (!bag || bag->count == 0 || !bag->vertices) return;

  const bool textured =
      bag->texture && bag->texture->coordinates && bag->texture->texture;
  const bool env = textured && bag->texture->coordinatesAreNormals;
  const bool lit = !env && bag->lighting && bag->lighting->normals &&
                   bag->lighting->dirLights;

  // Dynamic lights, in world space (pc_platform.cpp, drawStaticBag).
  float spot[15][4] = {};
  unsigned int n = 0;
  for (unsigned int i = 0; !env && !lit && i < lightCount && n < 5; i++) {
    const RendererCoreSpotLight& l = *lights[i];
    if (!l.enabled || l.range <= 0.0F) continue;
    const float range2 = l.range * l.range;
    float* o = spot[n * 3];
    o[0] = l.position.x; o[1] = l.position.y; o[2] = l.position.z;
    if (l.point) {
      o[3] = 1.0e4F / range2;
      o[7] = -1.0F;
    } else {
      const float cos2 = l.cosCutoff * l.cosCutoff;
      constexpr float kFullBrightAt = 0.18F;
      const float cone = range2 * kFullBrightAt * kFullBrightAt * (1.0F - cos2);
      o[3] = cone > 1e-10F ? l.softness / cone : 0.0F;
      o[4] = l.direction.x; o[5] = l.direction.y; o[6] = l.direction.z;
      o[7] = cos2;
    }
    o[8] = l.color.r; o[9] = l.color.g; o[10] = l.color.b;
    o[11] = 1.0F / range2;
    n++;
  }

  const Kind kind = env ? Env : lit ? Lit : n ? ColourLights : Colour;
  TyraX360::use(programs[kind][textured ? 1 : 0]);

  BagUniforms u;
  static const M4x4 identity = M4x4::Identity;
  const M4x4& model =
      bag->info && bag->info->model ? *bag->info->model : identity;
  std::memcpy(u.model, model.data, sizeof(u.model));
  std::memcpy(u.viewProj, core->renderer3D.getViewProj().data,
              sizeof(u.viewProj));
  const auto& settings = core->getSettings();
  const float projection = settings.getProjectionScale();
  u.scale[0] = projection / settings.getRasterWidthF() *
               settings.getWindowAspect() / TyraX360::screenAspect();
  u.scale[1] = -projection / settings.getRasterHeightF();
  if (targetSize > 0) {
    // The chip keeps the top row first, as the PS2 does: no turning over.
    u.scale[0] = projection / static_cast<float>(targetSize);
    u.scale[1] = -u.scale[0];
  }
  u.scale[2] = u.scale[3] = 1.0F;
  const auto& fog = core->fog;
  const bool fogged = fog.enabled && !(bag->info && bag->info->fogDisabled);
  u.fog[0] = fogged ? fog.scale : 0.0F;
  u.fog[1] = fogged ? fog.offset : -1.0F;
  u.fog[2] = u.fog[3] = 0.0F;
  u.fogColor[0] = fog.color.r / 255.0F;
  u.fogColor[1] = fog.color.g / 255.0F;
  u.fogColor[2] = fog.color.b / 255.0F;
  u.fogColor[3] = 0.0F;

  // Three streams: place, colour or normal, texture place. One a bag does not
  // have points at the places, and its program does not look at it.
  const u32 bytes = bag->count * 16;
  u32 streams[3];
  if (!upload(bag->vertices, bag->count, &streams[0])) return;
  streams[1] = streams[2] = streams[0];
  u.single[0] = u.single[1] = u.single[2] = u.single[3] = -1.0F;
  if (lit) {
    if (!upload(bag->lighting->normals, bag->count, &streams[1])) return;
    const Vec4* dirs = bag->lighting->dirLights->getLightDirections();
    const Vec4* cols = bag->lighting->dirLights->getLightColors();
    for (int i = 0; i < 3; i++)
      std::memcpy(u.more.lit.dirs[i], dirs[i].xyzw, 16);
    for (int i = 0; i < 4; i++)
      std::memcpy(u.more.lit.cols[i], cols[i].xyzw, 16);
    u.more.lit.cols[3][3] = bag->lighting->dirLights->signedSH ? -1.0F : 0.0F;
  } else if (bag->color && bag->color->many) {
    if (!upload(bag->color->many, bag->count, &streams[1])) return;
  } else {
    const Color c = bag->color && bag->color->single
                        ? *bag->color->single
                        : Color(128.0F, 128.0F, 128.0F, 128.0F);
    u.single[0] = c.r;
    u.single[1] = c.g;
    u.single[2] = c.b;
    u.single[3] = c.a > 0.0F ? c.a : 0.0F;
  }
  if (kind == ColourLights) std::memcpy(u.more.spot, spot, sizeof(spot));

  bool cutout = false;
  if (textured) {
    if (!upload(bag->texture->coordinates, bag->count, &streams[2])) return;
    cutout = bind(bag->texture->texture, true);
    if (env) {
      std::memcpy(u.more.env.right, bag->texture->envRight.xyzw, 16);
      std::memcpy(u.more.env.up, bag->texture->envUp.xyzw, 16);
    }
  }
  xsdk_gpu_set_vertex_constants(0, u.model, kCommon + kMore[kind]);

  Draw d;
  applyMaskState(d, bag);
  const auto zType = bag->info ? bag->info->zTestType : PipelineZTest_Standard;
  // As OpenGL does it: without the depth test nothing writes depth either.
  d.depthTest = zType != PipelineZTest_AllPass;
  d.depthWrite = zType == PipelineZTest_Standard;

  const u8 addFix = bag->info ? bag->info->additiveBlendFix : 0;
  const u8 subFix = bag->info ? bag->info->subtractiveBlendFix : 0;
  if (addFix || subFix) {
    blendConstant((addFix ? addFix : subFix) / 128.0F);
    d.mix(XSDK_BLEND_CONSTANT_ALPHA, XSDK_BLEND_ONE,
          addFix ? XSDK_BLEND_OP_ADD : XSDK_BLEND_OP_REVERSE_SUBTRACT);
  } else if (!bag->info || bag->info->blendingEnabled) {
    d.mix(XSDK_BLEND_SRC_ALPHA, XSDK_BLEND_ONE_MINUS_SRC_ALPHA);
  }

  auto draw = [&](float leastAlpha) {
    d.apply();
    const float cut[4] = {leastAlpha, 0.0F, 0.0F, 0.0F};
    xsdk_gpu_set_pixel_constants(0, cut, 1);
    // One packet holds 65535 corners: a whole number of triangles, and an even
    // number of steps along a strip, which begins again two corners back.
    constexpr u32 kMost = 65532;
    const u32 again = bag->stripped ? 2 : 0;
    for (u32 at = 0; at + again < bag->count; at += kMost - again) {
      const u32 count = bag->count - at < kMost ? bag->count - at : kMost;
      for (u32 s = 0; s < 3; s++)
        xsdk_gpu_set_vertices(s, streams[s] + at * 16, bytes - at * 16);
      xsdk_gpu_draw(bag->stripped ? XSDK_PRIMITIVE_TRIANGLE_STRIP
                                  : XSDK_PRIMITIVE_TRIANGLE_LIST,
                    count);
    }
  };
  // The GS's alpha test: a pixel whose alpha rounds to 0 of 128 is not there.
  const float least = zType == PipelineZTest_Standard ? 1.5F / 255.0F : -1.0F;
  // A leaf's soft edge mixes with what is behind it now, and with its depth
  // kept, what is drawn there later stays hidden: a line of sky around every
  // leaf. So the solid part goes first and alone keeps its depth; the edge
  // follows where nothing solid is in front. The PS2 has the line too.
  if (cutout && zType == PipelineZTest_Standard && !addFix && !subFix &&
      (!bag->info || bag->info->blendingEnabled)) {
    const Color* tint = lit || !bag->color      ? nullptr
                        : bag->color->many      ? bag->color->many
                                                : bag->color->single;
    d.blend = tint && tint->a < 127.0F;
    draw(127.5F / 255.0F);
    d.blend = true;
    d.depthWrite = false;
    d.depthFunc = XSDK_COMPARE_LESS;
  }
  draw(least);
}

void postFx(RendererCore* core, const RendererCorePostFx& fx, int passes) {
  if (targetSize > 0) return;
  Vif1Queue::beforeForeignWork();  // the 3D recorded before it goes first
  const auto& settings = core->getSettings();
  if (!postDevice.begin(settings)) return;
  PostFx::run(postDevice, core, fx, passes,
              settings.getWindowAspect() / TyraX360::screenAspect());
  postDevice.end();
}

void drawSprite(RendererCore* core, const Sprite& sprite, Texture* texture) {
  Vif1Queue::beforeForeignWork();
  const auto& settings = core->getSettings();
  const float texW = static_cast<float>(texture->getWidth());
  const float texH = static_cast<float>(texture->getHeight());
  const bool repeat = sprite.mode == MODE_REPEAT;
  const float sizeX = repeat ? sprite.size.x : texW;
  const float sizeY = repeat ? sprite.size.y : texH;
  float s0 = sprite.offset.x, s1 = sizeX + sprite.offset.x;
  float t0 = sprite.offset.y, t1 = sizeY + sprite.offset.y;
  if (sprite.flipHorizontal) std::swap(s0, s1);
  if (sprite.flipVertical) std::swap(t0, t1);
  s0 /= texW; s1 /= texW; t0 /= texH; t1 /= texH;
  float x0 = sprite.position.x, y0 = sprite.position.y;
  float x1 = x0 + (sprite.drawSize.x > 0.0F ? sprite.drawSize.x
                                            : sprite.size.x * sprite.scale);
  float y1 = y0 + (sprite.drawSize.y > 0.0F ? sprite.drawSize.y
                                            : sprite.size.y * sprite.scale);
  const float toX = 2.0F / settings.getWidth(), toY = 2.0F / settings.getHeight();
  x0 = x0 * toX - 1.0F;
  x1 = x1 * toX - 1.0F;
  y0 = 1.0F - y0 * toY;
  y1 = 1.0F - y1 * toY;
  const float quad[6][4] = {{x0, y0, s0, t0}, {x1, y0, s1, t0},
                            {x0, y1, s0, t1}, {x1, y0, s1, t0},
                            {x1, y1, s1, t1}, {x0, y1, s0, t1}};
  auto within = [](float v) { return v >= 0.0F && v <= 1.0F; };
  TyraX360::use(spriteProgram);
  bind(texture, false, within(s0) && within(s1) && within(t0) && within(t1));
  Draw d;
  d.mix(XSDK_BLEND_SRC_ALPHA,
        sprite.additive ? XSDK_BLEND_ONE : XSDK_BLEND_ONE_MINUS_SRC_ALPHA);
  d.apply();
  const float colour[4] = {sprite.color.r * 2.0F / 255.0F,
                           sprite.color.g * 2.0F / 255.0F,
                           sprite.color.b * 2.0F / 255.0F,
                           sprite.color.a * 2.0F / 255.0F};
  drawRectangle(quad, colour, 0.0F);
}

}  // namespace Pc
}  // namespace Platform
}  // namespace Tyra

// The devkit's picture grab (pc_platform.cpp has the PC's): not here yet.
extern "C" int ps2_screenshot(void*, unsigned int, unsigned int, unsigned int,
                              unsigned int, unsigned int, unsigned int) {
  return 0;
}
