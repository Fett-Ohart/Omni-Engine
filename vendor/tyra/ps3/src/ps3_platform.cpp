/*
# TyraX PS3 target - the engine's drawing hooks (platform/pc.hpp) on the RSX
# (docs/ps3-target.md).
# Licensed under Apache License 2.0
#
# The RSX is a programmable chip of the PC's own kind, so this follows
# vendor/tyra/pc/src/pc_platform.cpp step by step: the same uniforms, the same
# stencil shadow mask, the same blends. What differs is how the chip likes to
# be fed: a program for each kind of bag instead of one with switches, and
# vertices written into memory the chip reads (ps3_gpu.hpp, stream()).
*/

#include "platform/billboard_expand.hpp"
#include "platform/pc.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <utility>
#include <vector>

#include <sys/systime.h>

#include "pc_postfx.hpp"
#include "ps3_gpu.hpp"
#include "ps3_spu.hpp"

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

extern int tyraPcHardwareShadow;  // ps3_system.cpp

extern "C" {
extern const u8 ps3_bag_color_vpo[], ps3_bag_color_lights_vpo[],
    ps3_bag_lit_vpo[], ps3_bag_env_vpo[], ps3_sprite_vpo[];
extern const u8 ps3_textured_fpo[], ps3_plain_fpo[], ps3_sprite_fpo[];
}

namespace Tyra {
namespace Platform {
namespace Pc {
namespace {

using TyraPs3::gpu;

// --- programs: one for each kind of bag, with and without a texture ---
enum Kind { Colour, ColourLights, Lit, Env, kKinds };
struct BagProgram {
  TyraPs3::Program p;
  const rsxProgramConst *model, *viewProj, *scale, *fog, *fogColor;
  const rsxProgramConst *dirs[3], *cols[4], *spot[15], *envRight, *envUp;
};
BagProgram programs[kKinds][2];
TyraPs3::Program spriteProgram;
const rsxProgramConst* spriteColor = nullptr;
TyraPs3::TextureImage white;

void loadPrograms() {
  const u8* vps[kKinds] = {ps3_bag_color_vpo, ps3_bag_color_lights_vpo,
                           ps3_bag_lit_vpo, ps3_bag_env_vpo};
  char name[32];
  for (int k = 0; k < kKinds; k++)
    for (int t = 0; t < 2; t++) {
      BagProgram& b = programs[k][t];
      b.p.load(vps[k], t ? ps3_textured_fpo : ps3_plain_fpo);
      b.model = b.p.uniform("uModel");
      b.viewProj = b.p.uniform("uViewProj");
      b.scale = b.p.uniform("uScale");
      b.fog = b.p.uniform("uFog");
      b.fogColor = b.p.uniform("uFogColor");
      b.envRight = b.p.uniform("uEnvRight");
      b.envUp = b.p.uniform("uEnvUp");
      auto array = [&](const char* of, const rsxProgramConst** to, int n) {
        for (int i = 0; i < n; i++) {
          std::snprintf(name, sizeof(name), "%s[%d]", of, i);
          to[i] = b.p.uniform(name);
        }
      };
      array("uLightDirs", b.dirs, 3);
      array("uLightCols", b.cols, 4);
      array("uSpot", b.spot, 15);
    }
  spriteProgram.load(ps3_sprite_vpo, ps3_sprite_fpo);
  spriteColor = spriteProgram.uniform("uColor");
  u8 all[4 * 4 * 4];
  std::memset(all, 255, sizeof(all));
  TyraPs3::makeTexture(white, all, 4, 4, false);
}

// Cg takes matrices row by row, the engine keeps them column by column.
void setMatrix(const BagProgram& b, const rsxProgramConst* u, const M4x4& m) {
  float r[16];
  for (int y = 0; y < 4; y++)
    for (int x = 0; x < 4; x++) r[y * 4 + x] = m.data[x * 4 + y];
  b.p.set(u, r);
}

// --- render targets: an image for each PS2 VRAM address ---
struct RenderTarget {
  TyraPs3::Surface surface;
  TyraPs3::TextureImage image;
};
std::unordered_map<unsigned int, RenderTarget> renderTargets;
std::unordered_map<const Texture*, unsigned int> shownTargets;
int targetSize = 0;
int splitHalf = -1;  // splitView: 0 top, 1 bottom, -1 the whole frame

std::unordered_map<const Texture*, TyraPs3::TextureImage> textures;

enum class MaskMode { Colour, Convex, Count };
MaskMode maskMode = MaskMode::Colour;

constexpr u32 kAllColour = GCM_COLOR_MASK_R | GCM_COLOR_MASK_G |
                           GCM_COLOR_MASK_B | GCM_COLOR_MASK_A;

void stencil(bool on, u32 mask = 0, u32 func = GCM_ALWAYS, u32 ref = 0,
             u32 test = 0xFF, u32 pass = GCM_KEEP) {
  rsxSetStencilTestEnable(gpu(), on ? GCM_TRUE : GCM_FALSE);
  if (!on) return;
  rsxSetStencilMask(gpu(), mask);
  rsxSetStencilFunc(gpu(), func, ref, test);
  rsxSetStencilOp(gpu(), GCM_KEEP, GCM_KEEP, pass);
}

// The PC's applyMaskState: bit 7 of the stencil is the shadow, bits 0-6 the
// volume count.
void applyMaskState(const StaPipBag* bag) {
  const PipelineInfoBag* info = bag->info;
  if (maskMode == MaskMode::Convex) {
    float a = 128.0F;
    if (bag->color && bag->color->single) a = bag->color->single->a;
    else if (bag->color && bag->color->many) a = bag->color->many[0].a;
    rsxSetColorMask(gpu(), 0);
    stencil(true, 0x80, GCM_ALWAYS, a >= 64.0F ? 0x80 : 0, 0xFF, GCM_REPLACE);
    return;
  }
  if (maskMode == MaskMode::Count) {
    const bool down = info && info->subtractiveBlendFix != 0;
    rsxSetColorMask(gpu(), 0);
    stencil(true, 0x7F, GCM_ALWAYS, 0, 0xFF,
            down ? GCM_DECR_WRAP : GCM_INCR_WRAP);
    return;
  }
  rsxSetColorMask(gpu(), kAllColour);
  if (info && info->dateLit)
    stencil(true, 0, GCM_EQUAL, 0, 0x80);  // only where no shadow fell
  else
    stencil(false);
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

const TyraPs3::TextureImage& textureFor(Texture* tex, bool mipmaps) {
  auto shown = shownTargets.find(tex);
  if (shown != shownTargets.end()) {
    auto t = renderTargets.find(shown->second);
    if (t != renderTargets.end()) return t->second.image;
  }
  auto it = textures.find(tex);
  if (it != textures.end()) return it->second.memory ? it->second : white;
  TyraPs3::TextureImage image;
  if (tex->core && tex->core->data) {
    static std::vector<u8> rgba;  // kept: a scene loads many in a row
    toRgba(tex, rgba);
    TyraPs3::makeTexture(image, rgba.data(), tex->core->width,
                         tex->core->height, mipmaps);
    image.cutout = isCutout(rgba);
  }
  const auto& kept = textures[tex] = image;
  return kept.memory ? kept : white;
}

/** Returns whether the picture is a cutout. `whole`: shown once at most, so it
 * stops at its edge: with two samples a pixel the outermost ones ask for a
 * little more than the picture and would get its other side. */
bool bind(Texture* tex, bool mipmaps, bool whole = false) {
  const auto& image = textureFor(tex, mipmaps);
  const texwrap_t* w = tex->getWrapSettings();
  auto clamp = [](unsigned char m) { return m == Clamp || m == RegionClamp; };
  // The RSX repeats only swizzled (power of two) images.
  TyraPs3::bindTexture(0, image, whole || image.linear || clamp(w->horizontal),
                       whole || image.linear || clamp(w->vertical));
  return image.cutout;
}

// Vertices for the RSX; false when the frame's vertex memory is used up.
bool upload(int attribute, const void* data, u32 count) {
  u32 offset = 0;
  void* to = TyraPs3::stream(count * 16, &offset);
  if (!to) return false;
  std::memcpy(to, data, static_cast<size_t>(count) * 16);
  TyraPs3::bindVec4(attribute, offset);
  return true;
}

void restore() {
  rsxSetColorMask(gpu(), kAllColour);
  stencil(false);
}

/** What was drawn into a surface, as a texture. One with two samples a pixel
 * reads as a picture twice as wide; the middle of a pixel lies between its
 * two, so the linear filter averages them. */
TyraPs3::TextureImage seen(const TyraPs3::Surface& s) {
  TyraPs3::TextureImage t;
  t.offset = s.colorOffset;
  t.width = s.width * s.samples;
  t.height = s.height;
  t.pitch = s.colorPitch;
  t.linear = true;
  return t;
}

/** The picture with two samples a pixel into the one the TV shows. */
void showSmooth() {
  if (TyraPs3::backBuffer().samples == 1) return;
  gcmContextData* g = gpu();
  TyraPs3::setSurface(TyraPs3::nextShown());
  rsxInvalidateTextureCache(g, GCM_INVALIDATE_TEXTURE);
  stencil(false);
  rsxSetColorMask(g, kAllColour);
  rsxSetDepthTestEnable(g, GCM_FALSE);
  rsxSetDepthWriteEnable(g, GCM_FALSE);
  rsxSetAlphaTestEnable(g, GCM_FALSE);
  rsxSetBlendEnable(g, GCM_FALSE);
  TyraPs3::unbind(GCM_VERTEX_ATTRIB_COLOR0);
  TyraPs3::unbind(GCM_VERTEX_ATTRIB_NORMAL);
  TyraPs3::unbind(GCM_VERTEX_ATTRIB_TEX0);
  spriteProgram.use();
  const float color[4] = {1.0F, 1.0F, 1.0F, 1.0F};
  spriteProgram.set(spriteColor, color);
  TyraPs3::bindTexture(0, seen(TyraPs3::backBuffer()), true, true);
  const float quad[6][4] = {{-1, 1, 0, 0}, {1, 1, 1, 0}, {-1, -1, 0, 1},
                            {1, 1, 1, 0},  {1, -1, 1, 1}, {-1, -1, 0, 1}};
  if (!upload(GCM_VERTEX_ATTRIB_POS, quad, 6)) return;
  rsxInvalidateVertexCache(g);
  rsxDrawVertexArray(g, GCM_TYPE_TRIANGLES, 0, 6);
}

}  // namespace

float initWindow(RendererCore*) {
  if (!tyraPcHardwareShadow) return 1.0F;
  static bool open = false;
  if (!open) {
    open = true;
    TyraPs3::openScreen();
    loadPrograms();
#if TYRA_PS3_SMOOTH_EDGES
    if (!TyraPs3::smoothEdges())
      std::printf("TyraX PS3: no graphics memory for smoother edges\n");
#endif
    TyraPs3::beginScreen(0, 0, 0);
  }
  return TyraPs3::screenAspect();
}

void beginFrame(RendererCore*, const Color& clear) {
  splitHalf = -1;
  TyraPs3::beginScreen(clear.r, clear.g, clear.b);
}

// One line every five seconds, in RPCS3's TTY.log or over the network on a
// console: there is no other way to read a game's speed from outside.
void countFrame() {
  static u64 since = sysGetSystemTime(), last = since;
  static u32 frames = 0, slowest = 0, late = 0, later = 0;  // later than 60 and 30 a second allow
  const u64 now = sysGetSystemTime();
  const u32 took = static_cast<u32>(now - last);
  last = now;
  if (took > slowest) slowest = took;
  frames++;
  late += took > 17500, later += took > 34500;
  if (now - since < 5000000) return;
  TyraPs3::Spu::tellReport(frames);
  std::printf("TyraX PS3: %.1f frames a second, slowest %.1f ms, %u over 1/60 and %u over 1/30 of %u\n",
              frames * 1000000.0 / static_cast<double>(now - since),
              slowest / 1000.0, late, later, frames);
  since = now;
  frames = slowest = late = later = 0;
}

void endFrame(RendererCore*) {
  Vif1Queue::beforeForeignWork();
  showSmooth();
  TyraPs3::present();
  countFrame();
  if (!TyraPs3::running()) std::exit(0);
}

void splitView(int half) {
  Vif1Queue::beforeForeignWork();  // recorded draws belong to the last half
  splitHalf = half;
  if (targetSize == 0) TyraPs3::setWindow(TyraPs3::backBuffer(), half);
}

void beginTarget(Texture* target, unsigned int address,
                 unsigned int shownAddress, int size, const Color& clear,
                 bool doClear) {
  Vif1Queue::beforeForeignWork();
  RenderTarget& t = renderTargets[address];
  if (t.surface.width != size) {
    TyraPs3::freeTexture(t.image);
    const u32 pitch = static_cast<u32>(size) * 4;
    // Colour, then depth and stencil behind it, in one piece.
    void* memory = TyraPs3::cardRoom(pitch * size * 2);
    if (!memory) {
      std::printf("TyraX PS3: no memory for a %d render target\n", size);
      renderTargets.erase(address);
      return;
    }
    u32 offset = 0;
    rsxAddressToOffset(memory, &offset);
    t.surface = {offset, offset + pitch * size, pitch, pitch, size, size};
    t.image.memory = memory;
    t.image.offset = offset;
    t.image.width = t.image.height = size;
    t.image.linear = true;
  }
  if (target) shownTargets[target] = shownAddress;
  TyraPs3::setSurface(t.surface);
  targetSize = size;
  if (doClear)
    TyraPs3::clearSurface(clear.r, clear.g, clear.b,
                          clear.a >= 128.0F ? 255.0F : clear.a * 2.0F, true,
                          true, true, 0xFF);
}

void endTarget() {
  Vif1Queue::beforeForeignWork();
  TyraPs3::setSurface(TyraPs3::backBuffer());
  if (splitHalf >= 0) TyraPs3::setWindow(TyraPs3::backBuffer(), splitHalf);
  // The image is sampled next: nothing old may stay in the texture cache.
  rsxInvalidateTextureCache(gpu(), GCM_INVALIDATE_TEXTURE);
  targetSize = 0;
}

void showTarget(Texture* target, unsigned int shownAddress) {
  if (target) shownTargets[target] = shownAddress;
}

void forgetTexture(const Texture* texture) {
  auto it = textures.find(texture);
  if (it != textures.end()) {
    TyraPs3::freeTexture(it->second);
    textures.erase(it);
  }
  shownTargets.erase(texture);
}

void alphaMask(AlphaMaskStep step) {
  Vif1Queue::beforeForeignWork();
  switch (step) {
    case AlphaMaskStep::Begin:
    case AlphaMaskStep::MaskClear:
      TyraPs3::clearSurface(0, 0, 0, 0, false, false, true, 0x80);
      if (step == AlphaMaskStep::Begin) maskMode = MaskMode::Convex;
      break;
    case AlphaMaskStep::BeginKeep:
      maskMode = MaskMode::Convex;
      break;
    case AlphaMaskStep::CountBegin:
      TyraPs3::clearSurface(0, 0, 0, 0, false, false, true, 0x7F);
      maskMode = MaskMode::Count;
      break;
    case AlphaMaskStep::CountResolve: {
      // count != 0 -> set the mask bit, over the whole screen.
      static const float all[3][4] = {{-1, -1, 0, 0}, {3, -1, 0, 0}, {-1, 3, 0, 0}};
      static const float none[4] = {0, 0, 0, 0};
      spriteProgram.use();
      spriteProgram.set(spriteColor, none);
      TyraPs3::bindTexture(0, white, true, true);
      TyraPs3::unbind(GCM_VERTEX_ATTRIB_COLOR0);
      TyraPs3::unbind(GCM_VERTEX_ATTRIB_NORMAL);
      TyraPs3::unbind(GCM_VERTEX_ATTRIB_TEX0);
      rsxSetColorMask(gpu(), 0);
      rsxSetDepthTestEnable(gpu(), GCM_FALSE);
      rsxSetDepthWriteEnable(gpu(), GCM_FALSE);
      rsxSetAlphaTestEnable(gpu(), GCM_FALSE);
      rsxSetBlendEnable(gpu(), GCM_FALSE);
      stencil(true, 0x80, GCM_NOTEQUAL, 0x80, 0x7F, GCM_REPLACE);
      if (upload(GCM_VERTEX_ATTRIB_POS, all, 3)) {
        rsxInvalidateVertexCache(gpu());
        rsxDrawVertexArray(gpu(), GCM_TYPE_TRIANGLES, 0, 3);
      }
      maskMode = MaskMode::Colour;
      break;
    }
    case AlphaMaskStep::End:
    case AlphaMaskStep::CountAbort:
      maskMode = MaskMode::Colour;
      break;
  }
  restore();
}

void drawStaticBag(RendererCore* core, const StaPipBag* bag,
                   const RendererCoreSpotLight* const* lights,
                   unsigned int lightCount) {
  static Platform::BillboardExpander billboards;
  bag = billboards.expand(bag);
  if (!bag || bag->count == 0 || !bag->vertices) return;
  gcmContextData* g = gpu();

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
  const BagProgram& b = programs[kind][textured ? 1 : 0];
  b.p.use();

  const auto& settings = core->getSettings();
  const float projection = settings.getProjectionScale();
  float scale[4] = {projection / settings.getRasterWidthF() *
                        settings.getWindowAspect() / TyraPs3::screenAspect(),
                    -projection / settings.getRasterHeightF(), 1.0F, 1.0F};
  if (targetSize > 0) {
    // The RSX keeps the top row first, as the PS2 does: no turning over.
    scale[0] = projection / static_cast<float>(targetSize);
    scale[1] = -scale[0];
  }
  b.p.set(b.scale, scale);
  setMatrix(b, b.viewProj, core->renderer3D.getViewProj());
  static const M4x4 identity = M4x4::Identity;
  setMatrix(b, b.model,
            bag->info && bag->info->model ? *bag->info->model : identity);

  if (!upload(GCM_VERTEX_ATTRIB_POS, bag->vertices, bag->count)) return;

  if (lit) {
    TyraPs3::unbind(GCM_VERTEX_ATTRIB_COLOR0);
    if (!upload(GCM_VERTEX_ATTRIB_NORMAL, bag->lighting->normals, bag->count))
      return;
    Vec4* dirs = bag->lighting->dirLights->getLightDirections();
    Vec4* cols = bag->lighting->dirLights->getLightColors();
    for (int i = 0; i < 3; i++) b.p.set(b.dirs[i], dirs[i].xyzw);
    for (int i = 0; i < 3; i++) b.p.set(b.cols[i], cols[i].xyzw);
    const float ambient[4] = {
        cols[3].x, cols[3].y, cols[3].z,
        bag->lighting->dirLights->signedSH ? -1.0F : 0.0F};
    b.p.set(b.cols[3], ambient);
  } else {
    TyraPs3::unbind(GCM_VERTEX_ATTRIB_NORMAL);
    if (bag->color && bag->color->many) {
      if (!upload(GCM_VERTEX_ATTRIB_COLOR0, bag->color->many, bag->count))
        return;
    } else {
      // One colour for the bag: an attribute without an array keeps a value.
      const Color c = bag->color && bag->color->single
                          ? *bag->color->single
                          : Color(128.0F, 128.0F, 128.0F, 128.0F);
      const float v[4] = {c.r, c.g, c.b, c.a};
      TyraPs3::unbind(GCM_VERTEX_ATTRIB_COLOR0);
      rsxDrawVertex4f(g, GCM_VERTEX_ATTRIB_COLOR0, v);
    }
  }
  for (unsigned int i = 0; n && i < 15; i++) b.p.set(b.spot[i], spot[i]);

  bool cutout = false;
  if (textured) {
    if (!upload(GCM_VERTEX_ATTRIB_TEX0, bag->texture->coordinates, bag->count))
      return;
    cutout = bind(bag->texture->texture, true);
    if (env) {
      b.p.set(b.envRight, bag->texture->envRight.xyzw);
      b.p.set(b.envUp, bag->texture->envUp.xyzw);
    }
  } else {
    TyraPs3::unbind(GCM_VERTEX_ATTRIB_TEX0);
  }

  const auto& fog = core->fog;
  const bool fogged = fog.enabled && !(bag->info && bag->info->fogDisabled);
  const float fogv[4] = {fogged ? fog.scale : 0.0F,
                         fogged ? fog.offset : -1.0F, 0.0F, 0.0F};
  b.p.set(b.fog, fogv);
  const float fogc[4] = {fog.color.r / 255.0F, fog.color.g / 255.0F,
                         fog.color.b / 255.0F, 0.0F};
  b.p.set(b.fogColor, fogc);

  applyMaskState(bag);

  const auto zType = bag->info ? bag->info->zTestType : PipelineZTest_Standard;
  rsxSetDepthTestEnable(g, zType == PipelineZTest_AllPass ? GCM_FALSE : GCM_TRUE);
  rsxSetDepthFunc(g, GCM_LEQUAL);
  // As OpenGL does it: without the depth test nothing writes depth either.
  rsxSetDepthWriteEnable(g, zType == PipelineZTest_Standard ? GCM_TRUE : GCM_FALSE);
  // The GS's alpha test: a pixel whose alpha rounds to 0 of 128 is not there.
  rsxSetAlphaTestEnable(g, zType == PipelineZTest_Standard ? GCM_TRUE : GCM_FALSE);
  rsxSetAlphaFunc(g, GCM_GEQUAL, 2);

  const u8 addFix = bag->info ? bag->info->additiveBlendFix : 0;
  const u8 subFix = bag->info ? bag->info->subtractiveBlendFix : 0;
  if (addFix || subFix) {
    const u32 fix = (addFix ? addFix : subFix) * 255U / 128U;
    rsxSetBlendEnable(g, GCM_TRUE);
    rsxSetBlendColor(g, (fix > 255 ? 255 : fix) << 24, 0);
    rsxSetBlendFunc(g, GCM_CONSTANT_ALPHA, GCM_ONE, GCM_CONSTANT_ALPHA, GCM_ONE);
    const u16 how = addFix ? GCM_FUNC_ADD : GCM_FUNC_REVERSE_SUBTRACT;
    rsxSetBlendEquation(g, how, how);
  } else if (!bag->info || bag->info->blendingEnabled) {
    rsxSetBlendEnable(g, GCM_TRUE);
    rsxSetBlendEquation(g, GCM_FUNC_ADD, GCM_FUNC_ADD);
    rsxSetBlendFunc(g, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_SRC_ALPHA,
                    GCM_ONE_MINUS_SRC_ALPHA);
  } else {
    rsxSetBlendEnable(g, GCM_FALSE);
  }
  const u32 shape =
      bag->stripped ? GCM_TYPE_TRIANGLE_STRIP : GCM_TYPE_TRIANGLES;
  rsxInvalidateVertexCache(g);
  // A leaf's soft edge mixes with what is behind it now, and with its depth
  // kept, what is drawn there later stays hidden: a line of sky around every
  // leaf. So the solid part goes first and alone keeps its depth; the edge
  // follows where nothing solid is in front. The PS2 has the line too.
  if (cutout && zType == PipelineZTest_Standard && !addFix && !subFix &&
      (!bag->info || bag->info->blendingEnabled)) {
    const Color* tint = lit || !bag->color      ? nullptr
                        : bag->color->many      ? bag->color->many
                                                : bag->color->single;
    if (!tint || tint->a >= 127.0F) rsxSetBlendEnable(g, GCM_FALSE);
    rsxSetAlphaFunc(g, GCM_GEQUAL, 128);
    rsxDrawVertexArray(g, shape, 0, bag->count);
    rsxSetBlendEnable(g, GCM_TRUE);
    rsxSetAlphaFunc(g, GCM_GEQUAL, 2);
    rsxSetDepthWriteEnable(g, GCM_FALSE);
    rsxSetDepthFunc(g, GCM_LESS);
  }
  rsxDrawVertexArray(g, shape, 0, bag->count);
}

// --- the full-screen effects (pc_postfx.hpp has the list of rectangles) ---
namespace {

class PostDevice {
 public:
  bool hasPrevious() const { return TyraPs3::frontBuffer() != nullptr; }

  /** Before the first rectangle of a pass. False without the memory. */
  bool begin(const RendererSettings& settings) {
    const int w = static_cast<int>(settings.getWidth());
    const int h = static_cast<int>(settings.getHeight());
    const TyraPs3::Surface& frame = TyraPs3::backBuffer();
    if (failed || !size(PostFx::Image::Half, w / 2, h / 2) ||
        !size(PostFx::Image::Low0, w / 8, h / 8) ||
        !size(PostFx::Image::Low1, w / 8, h / 8) ||
        !size(PostFx::Image::Copy, frame.width, frame.height)) {
      if (!failed) std::printf("TyraX PS3: no memory for the screen effects\n");
      failed = true;
      return false;
    }
    if (!noise.memory) {
      static u8 pixels[64 * 64 * 4];
      PostFx::noise(pixels);
      TyraPs3::makeTexture(noise, pixels, 64, 64, false);
    }
    gcmContextData* g = gpu();
    stencil(false);
    rsxSetColorMask(g, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B);
    rsxSetDepthWriteEnable(g, GCM_FALSE);
    rsxSetDepthFunc(g, GCM_LEQUAL);
    rsxSetAlphaTestEnable(g, GCM_FALSE);
    TyraPs3::unbind(GCM_VERTEX_ATTRIB_COLOR0);
    TyraPs3::unbind(GCM_VERTEX_ATTRIB_NORMAL);
    TyraPs3::unbind(GCM_VERTEX_ATTRIB_TEX0);
    into = PostFx::Image::Frame;
    TyraPs3::setSurface(frame);
    return true;
  }

  void end() {
    if (into != PostFx::Image::Frame)
      TyraPs3::setSurface(TyraPs3::backBuffer());
    if (splitHalf >= 0) TyraPs3::setWindow(TyraPs3::backBuffer(), splitHalf);
    restore();
  }

  void draw(const PostFx::Quad& q) {
    using PostFx::Image;
    using PostFx::Mix;
    gcmContextData* g = gpu();
    if (q.to != into) {
      into = q.to;
      TyraPs3::setSurface(into == Image::Frame ? TyraPs3::backBuffer()
                                               : of(into).surface);
      // What was drawn until now is read next.
      rsxInvalidateTextureCache(g, GCM_INVALIDATE_TEXTURE);
    }
    spriteProgram.use();
    const float color[4] = {q.color[0], q.color[1], q.color[2], 1.0F};
    spriteProgram.set(spriteColor, color);
    TyraPs3::TextureImage image;
    if (q.from == Image::Frame) image = seen(TyraPs3::backBuffer());
    else if (q.from == Image::Previous) image = seen(*TyraPs3::frontBuffer());
    else if (q.from == Image::Noise) image = noise;
    else if (q.from == Image::White) image = white;
    else image = seen(of(q.from).surface);
    const bool clamp = q.from != Image::Noise;
    const bool pairs = q.from == Image::Frame && TyraPs3::backBuffer().samples == 2;
    TyraPs3::bindTexture(0, image, clamp, clamp, !q.linear && !pairs);

    if (q.mix == Mix::Put) {
      rsxSetBlendEnable(g, GCM_FALSE);
    } else {
      rsxSetBlendEnable(g, GCM_TRUE);
      const u16 how = q.mix == Mix::Sub ? GCM_FUNC_REVERSE_SUBTRACT
                                        : GCM_FUNC_ADD;
      rsxSetBlendEquation(g, how, how);
      u16 mine = GCM_ONE, theirs = GCM_ONE;
      if (q.mix == Mix::Lerp) {
        rsxSetBlendColor(g, static_cast<u32>(q.amount * 255.0F + 0.5F) << 24, 0);
        mine = GCM_CONSTANT_ALPHA;
        theirs = GCM_ONE_MINUS_CONSTANT_ALPHA;
      } else if (q.mix == Mix::Gain) {
        mine = GCM_DST_COLOR;
        theirs = GCM_SRC_COLOR;
      }
      rsxSetBlendFunc(g, mine, theirs, GCM_ONE, GCM_ZERO);
    }
    rsxSetDepthTestEnable(g, q.depth >= 0.0F ? GCM_TRUE : GCM_FALSE);

    const float x0 = q.x0 * 2.0F - 1.0F, x1 = q.x1 * 2.0F - 1.0F;
    const float y0 = 1.0F - q.y0 * 2.0F, y1 = 1.0F - q.y1 * 2.0F;
    const float corners[6][4] = {{x0, y0, q.u0, q.v0}, {x1, y0, q.u1, q.v0},
                                 {x0, y1, q.u0, q.v1}, {x1, y0, q.u1, q.v0},
                                 {x1, y1, q.u1, q.v1}, {x0, y1, q.u0, q.v1}};
    if (!upload(GCM_VERTEX_ATTRIB_POS, corners, 6)) return;
    if (q.depth >= 0.0F) atDepth(q.depth);
    rsxInvalidateVertexCache(g);
    rsxDrawVertexArray(g, GCM_TYPE_TRIANGLES, 0, 6);
    if (q.depth >= 0.0F) TyraPs3::setWindow(TyraPs3::backBuffer(), -1);
  }

 private:
  struct Picture {
    TyraPs3::Surface surface;
    void* memory = nullptr;
  };
  Picture pictures[8];
  TyraPs3::TextureImage noise;
  PostFx::Image into = PostFx::Image::Frame;
  bool failed = false;

  Picture& of(PostFx::Image i) { return pictures[static_cast<int>(i)]; }

  /** The sprite program draws at depth 0; the window puts that where the
   * rectangle belongs. */
  static void atDepth(float depth) {
    const TyraPs3::Surface& s = TyraPs3::backBuffer();
    const float scale[4] = {s.width * 0.5F, s.height * -0.5F, 0.0F, 0.0F};
    const float offset[4] = {s.width * 0.5F, s.height * 0.5F, depth, 0.0F};
    rsxSetViewport(gpu(), 0, 0, s.width, s.height, 0.0F, 1.0F, scale, offset);
  }

  bool size(PostFx::Image image, int w, int h) {
    Picture& p = of(image);
    if (p.memory && p.surface.width == w && p.surface.height == h) return true;
    if (p.memory) {
      TyraPs3::finish();
      TyraPs3::freeCardRoom(p.memory);
    }
    const u32 pitch = (static_cast<u32>(w) * 4 + 63) & ~63U;
    p.memory = TyraPs3::cardRoom(pitch * h);
    if (!p.memory) return false;
    u32 offset = 0;
    rsxAddressToOffset(p.memory, &offset);
    // No depth test and no depth writes here: the screen's depth will do.
    p.surface = {offset, TyraPs3::nextShown().depthOffset, pitch,
                 TyraPs3::nextShown().depthPitch, w, h};
    return true;
  }
};

PostDevice postDevice;

}  // namespace

void postFx(RendererCore* core, const RendererCorePostFx& fx, int passes) {
  if (targetSize > 0) return;
  Vif1Queue::beforeForeignWork();  // the 3D recorded before it goes first
  const auto& settings = core->getSettings();
  if (!postDevice.begin(settings)) return;
  PostFx::run(postDevice, core, fx, passes,
              settings.getWindowAspect() / TyraPs3::screenAspect());
  postDevice.end();
}

void drawSprite(RendererCore* core, const Sprite& sprite, Texture* texture) {
  Vif1Queue::beforeForeignWork();
  gcmContextData* g = gpu();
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
  spriteProgram.use();
  const float colour[4] = {sprite.color.r * 2.0F / 255.0F,
                           sprite.color.g * 2.0F / 255.0F,
                           sprite.color.b * 2.0F / 255.0F,
                           sprite.color.a * 2.0F / 255.0F};
  spriteProgram.set(spriteColor, colour);
  auto within = [](float v) { return v >= 0.0F && v <= 1.0F; };
  bind(texture, false, within(s0) && within(s1) && within(t0) && within(t1));
  TyraPs3::unbind(GCM_VERTEX_ATTRIB_COLOR0);
  TyraPs3::unbind(GCM_VERTEX_ATTRIB_NORMAL);
  TyraPs3::unbind(GCM_VERTEX_ATTRIB_TEX0);
  if (!upload(GCM_VERTEX_ATTRIB_POS, quad, 6)) return;
  restore();
  rsxSetDepthTestEnable(g, GCM_FALSE);
  rsxSetDepthWriteEnable(g, GCM_FALSE);
  rsxSetAlphaTestEnable(g, GCM_FALSE);
  rsxSetBlendEnable(g, GCM_TRUE);
  rsxSetBlendEquation(g, GCM_FUNC_ADD, GCM_FUNC_ADD);
  const u16 over = sprite.additive ? GCM_ONE : GCM_ONE_MINUS_SRC_ALPHA;
  rsxSetBlendFunc(g, GCM_SRC_ALPHA, over, GCM_SRC_ALPHA, over);
  rsxInvalidateVertexCache(g);
  rsxDrawVertexArray(g, GCM_TYPE_TRIANGLES, 0, 6);
}

}  // namespace Pc
}  // namespace Platform
}  // namespace Tyra

// The devkit's picture grab (pc_platform.cpp has the PC's): not on PS3 yet.
extern "C" int ps2_screenshot(void*, unsigned int, unsigned int, unsigned int,
                              unsigned int, unsigned int, unsigned int) {
  return 0;
}
