/*
# _____        ____   ___
#   |     \/   ____| |___|
#   |     |   |   \  |   |
#-----------------------------------------------------------------------
# Copyright 2022, tyra - https://github.com/h4570/tyra
# Licensed under Apache License 2.0
# Sandro Sobczyński <sandro.sobczynski@gmail.com>
# Modified by TyraX: link changes bump Texture::linkGeneration.
# Modified by TyraX: wrap changes move the stamp records' texture epoch.
*/

#include "renderer/core/draw_epochs.hpp"  // Modified by TyraX

#include <iomanip>
#include <draw_buffers.h>
#include <gs_psm.h>
#include <stdlib.h>
#include <malloc.h>
#include <string.h>
#include <fastmath.h>
#include <string>
#include <sstream>
#include "renderer/core/texture/models/texture.hpp"
#include "platform/pc.hpp"  // Modified by TyraX: PC target

namespace Tyra {

u32 Texture::linkGeneration = 1;

namespace TyraTexture {
u32 textureCounter = 1;
std::vector<u32> deletedIDs;
}  // namespace TyraTexture

Texture::Texture(TextureBuilderData* t_data) {
  if (TyraTexture::deletedIDs.empty() == false) {
    id = TyraTexture::deletedIDs.front();
    TyraTexture::deletedIDs.erase(TyraTexture::deletedIDs.begin());
  } else {
    id = TyraTexture::textureCounter++;
  }

  name = t_data->name;

  TYRA_ASSERT(t_data->width <= 512 && t_data->height <= 512,
              "Tyra supports only 512x512 textures max!");

  TYRA_ASSERT(t_data->width == 8 || t_data->width == 16 ||
                  t_data->width == 32 || t_data->width == 64 ||
                  t_data->width == 128 || t_data->width == 256 ||
                  t_data->width == 512,
              "Texture width/height should be 8/16/32/64/128/256/512!");

  TYRA_ASSERT(t_data->height == 8 || t_data->height == 16 ||
                  t_data->height == 32 || t_data->height == 64 ||
                  t_data->height == 128 || t_data->height == 256 ||
                  t_data->height == 512,
              "Texture width/height should be 8/16/32/64/128/256/512!");

  core = new TextureData(t_data->data, t_data->bpp, t_data->gsComponents,
                         t_data->width, t_data->height);

  clut =
      new TextureData(t_data->clut, t_data->clutBpp, t_data->clutGsComponents,
                      t_data->clutWidth, t_data->clutHeight);

  setDefaultWrapSettings();
}

Texture::Texture(const Texture* base, const unsigned char* rgba, int entries) {
  if (TyraTexture::deletedIDs.empty() == false) {
    id = TyraTexture::deletedIDs.front();
    TyraTexture::deletedIDs.erase(TyraTexture::deletedIDs.begin());
  } else {
    id = TyraTexture::textureCounter++;
  }
  TYRA_ASSERT(base != nullptr && base->clut != nullptr && base->clut->width > 0,
              "A palette variant needs a palettized base texture");
  name = base->name + "*";
  paletteBase = base;
  core = base->core;  // borrowed - see ~Texture
  const int w = base->clut->width, h = base->clut->height;
  const int count = w * h;
  auto* data = static_cast<unsigned char*>(memalign(128, count * 4));
  memset(data, 0, count * 4);
  for (int i = 0; i < count && i < entries; i++) {
    data[i * 4 + 0] = rgba[i * 4 + 0];
    data[i * 4 + 1] = rgba[i * 4 + 1];
    data[i * 4 + 2] = rgba[i * 4 + 2];
    // PngLoader's alpha: 0x80 opaque, trans >> 1 otherwise
    data[i * 4 + 3] = rgba[i * 4 + 3] == 255 ? 0x80 : rgba[i * 4 + 3] >> 1;
  }
  // the CSM1 order an 8-bit CLUT is stored in (PngLoader's "rotate clut")
  if (count == 256)
    for (int i = 0; i < 256; i++)
      if ((i & 0x18) == 8)
        for (int c = 0; c < 4; c++) {
          const unsigned char t = data[i * 4 + c];
          data[i * 4 + c] = data[(i + 8) * 4 + c];
          data[(i + 8) * 4 + c] = t;
        }
  clut = new TextureData(data, base->clut->bpp, base->clut->components, w, h);
  wrap = base->wrap;
}

Texture::~Texture() {
#if defined(TYRA_PC)
  Platform::Pc::forgetTexture(this);  // Modified by TyraX: PC target
#endif
  TyraTexture::deletedIDs.push_back(id);
  if (links.size() > 0) links.clear();
  ++linkGeneration;  // a cached pointer to this texture must not survive it
  if (core && !paletteBase) delete core;
  if (clut) delete clut;
  for (auto& m : mipChain)  // Modified by TyraX: world detail mip chain
    if (m.data) free(m.data);
}

const s32 Texture::getIndexOfLink(const u32& t_id) const {
  for (u32 i = 0; i < links.size(); i++)
    if (links[i].id == t_id) return i;
  return -1;
}

const u8 Texture::isLinkedWith(const u32& t_id) const {
  s32 index = getIndexOfLink(t_id);
  if (index != -1)
    return true;
  else
    return false;
}

void Texture::removeLinkByIndex(const u32& t_index) {
  links.erase(links.begin() + t_index);
  ++linkGeneration;
}

void Texture::removeLinkById(const u32& t_id) {
  s32 index = getIndexOfLink(t_id);
  TYRA_ASSERT(index != -1, "Cant remove link, because it was not found!");
  removeLinkByIndex(index);
}

float Texture::getSizeInMB() const {
  return (core->width / 100.0F) * (core->height / 100.0F) *
         (core->bpp / 100.0F) / 8.0F;
}

/** Based on gsKit code, thank you guys! */
u32 Texture::getTextureSize() const {
  int widthBlocks, heightBlocks;
  int widthAlign, heightAlign;

  // Calculate the number of blocks width and height
  // A block is 256 bytes in size
  switch (core->bpp) {
    case bpp32:
    case bpp24:
      // 1 block = 8x8 pixels
      widthBlocks = (core->width + 7) / 8;
      heightBlocks = (core->height + 7) / 8;
      break;

    case bpp8:
      // 1 block = 16x16 pixels
      widthBlocks = (core->width + 15) / 16;
      heightBlocks = (core->height + 15) / 16;
      break;
    case bpp4:
      // 1 block = 32x16 pixels
      widthBlocks = (core->width + 31) / 32;
      heightBlocks = (core->height + 15) / 16;
      break;
    default:
      TYRA_TRAP("Unknown texture bpp");
      return -1;
  }

  // Calculate the minimum block alignment
  if (core->bpp == bpp32 || core->bpp == bpp24 || core->bpp == bpp8) {
    // 8x4 blocks in a page.
    // block traversing order:
    // 0145....
    // 2367....
    // ........
    // ........
    if (widthBlocks <= 2 && heightBlocks <= 1) {
      widthAlign = 1;
      heightAlign = 1;
    } else if (widthBlocks <= 4 && heightBlocks <= 2) {
      widthAlign = 2;
      heightAlign = 2;
    } else if (widthBlocks <= 8 && heightBlocks <= 4) {
      widthAlign = 4;
      heightAlign = 4;
    } else {
      widthAlign = 8;
      heightAlign = 4;
    }
  } else {
    if (widthBlocks <= 1 && heightBlocks <= 2) {
      widthAlign = 1;
      heightAlign = 1;
    } else if (widthBlocks <= 2 && heightBlocks <= 2) {
      widthAlign = 2;
      heightAlign = 2;
    } else if (widthBlocks <= 2 && heightBlocks <= 8) {
      widthAlign = 2;
      heightAlign = 8;
    } else {
      widthAlign = 4;
      heightAlign = 8;
    }
  }

  widthBlocks = (-widthAlign) & (widthBlocks + widthAlign - 1);
  heightBlocks = (-heightAlign) & (heightBlocks + heightAlign - 1);

  return widthBlocks * heightBlocks * 256;
}

void Texture::setDefaultWrapSettings() {
  DrawEpochs::texturesChanged();  // Modified by TyraX: stamp records
  wrap.horizontal = WRAP_REPEAT;
  wrap.vertical = WRAP_REPEAT;
  wrap.maxu = 0;
  wrap.maxv = 0;
  wrap.minu = 0;
  wrap.minv = 0;
}

void Texture::setWrapSettings(const TextureWrap t_horizontal,
                              const TextureWrap t_vertical, int minu, int minv,
                              int maxu, int maxv) {
  DrawEpochs::texturesChanged();  // Modified by TyraX: stamp records
  wrap.horizontal = t_horizontal;
  wrap.vertical = t_vertical;
  wrap.minu = minu;
  wrap.minv = minv;
  wrap.maxu = maxu;
  wrap.maxv = maxv;
}

void Texture::addLink(const u32& t_id) {
  TextureLink link;
  link.id = t_id;
  links.push_back(link);
  ++linkGeneration;
}

void Texture::print() const {
  auto text = getPrint(nullptr);
  printf("%s\n", text.c_str());
}

void Texture::print(const char* name) const {
  auto text = getPrint(name);
  printf("%s\n", text.c_str());
}

std::string Texture::getPrint(const char* objectName) const {
  std::stringstream res;
  if (objectName) {
    res << objectName << "(";
  } else {
    res << "Texture(";
  }

  std::string wrapString;
  if (wrap.horizontal == WRAP_REPEAT)
    wrapString = "WRAP_REPEAT";
  else if (wrap.horizontal == WRAP_CLAMP)
    wrapString = "WRAP_CLAMP";

  res << "id: " << id << ", " << std::endl;
  res << "name: " << name << ", " << std::endl;
  res << "core: " << core->getPrint() << ", " << std::endl;
  if (clut != nullptr) res << "clut: " << clut->getPrint() << ", " << std::endl;
  if (links.size()) {
    for (size_t i = 0; i < links.size(); i++) {
      res << "link " << i << " for id: " << links[i].id << ", " << std::endl;
    }
  }
  res << "wrap: " << wrapString << ")";
  return res.str();
}

}  // namespace Tyra

// ===== Modified by TyraX: the world detail mip chain (docs/world-detail.md)

namespace Tyra {

namespace {

int mipBitsPerTexel(u32 psm) {
  switch (psm) {
    case GS_PSM_32:
      return 32;
    case GS_PSM_24:
      return 24;
    case GS_PSM_8:
      return 8;
    case GS_PSM_4:
      return 4;
    default:
      return 0;
  }
}

inline u32 mipGetIndex(const unsigned char* d, int w, int x, int y, int bits) {
  if (bits == 8) return d[y * w + x];
  const u8 b = d[(y * w + x) >> 1];
  return (x & 1) ? (b >> 4) : (b & 0xF);
}

inline void mipSetIndex(unsigned char* d, int w, int x, int y, int bits,
                        u32 v) {
  if (bits == 8) {
    d[y * w + x] = static_cast<u8>(v);
    return;
  }
  u8& b = d[(y * w + x) >> 1];
  if (x & 1)
    b = static_cast<u8>((b & 0x0F) | (v << 4));
  else
    b = static_cast<u8>((b & 0xF0) | (v & 0xF));
}

// A 256-entry CLUT is stored CSM1-swizzled (PngLoader swaps index bits 3
// and 4); a 16-entry one is linear.
inline const u8* mipClutEntry(const unsigned char* clut, int entries, u32 i) {
  if (entries == 256) {
    const u32 sw = i & 0x18;
    if (sw == 0x08)
      i += 8;
    else if (sw == 0x10)
      i -= 8;
  }
  return clut + i * 4;
}

}  // namespace

// GS manual, TEX1.MTBA; PCSX2 GSState::GIFRegHandlerTEX0 mirrors it: level
// 1 starts width*width*bpp/2048 blocks after TBP0 (24-bit stored as 32),
// each next level a quarter of that (at least one block) further, the
// buffer width halving from width/64 (at least 1). Height plays no part.
void Texture::mipLayout(int offsetsBlocks[3], int widths[3]) const {
  int bits = mipBitsPerTexel(core->psm);
  if (bits == 24) bits = 32;
  int bp = 0;
  int bw = core->width >> 6;
  if (bw < 1) bw = 1;
  int texSize = (core->width * core->width * (bits >> 2)) >> 9;
  for (int n = 0; n < 3; n++) {
    bp += texSize;
    bw >>= 1;
    if (bw < 1) bw = 1;
    texSize >>= 2;
    if (texSize < 1) texSize = 1;
    offsetsBlocks[n] = bp;
    widths[n] = bw * 64;
  }
}

int Texture::buildMipChain(int maxLevels) const {
  if (mipTried) return mipLevels;
  mipTried = true;
  if (paletteBase != nullptr || vramResident != nullptr || core == nullptr ||
      core->data == nullptr)
    return 0;
  const int bits = mipBitsPerTexel(core->psm);
  const int w0 = core->width, h0 = core->height;
  // GS automatic mip addressing (TEX1.MTBA) needs TW >= 5 and lays levels
  // out by WIDTH squared, so a texture taller than wide would overlap its
  // own level 1. Power-of-two sides only (TW/TH are log2).
  if (bits == 0 || w0 < 32 || h0 > w0 || (w0 & (w0 - 1)) != 0 ||
      (h0 & (h0 - 1)) != 0)
    return 0;
  if (maxLevels > 3) maxLevels = 3;

  const bool indexed = bits <= 8;
  const int entries = bits == 8 ? 256 : 16;
  const unsigned char* clutData =
      indexed && clut != nullptr ? clut->data : nullptr;
  if (indexed && clutData == nullptr) return 0;

  const unsigned char* src = core->data;
  int sw = w0, sh = h0;
  int built = 0;
  for (int level = 0; level < maxLevels; level++) {
    const int dw = sw >> 1, dh = sh > 1 ? sh >> 1 : 1;
    if (dw < 4) break;
    const int bytes = (dw * dh * bits + 7) / 8;
    // An IMAGE transfer moves whole quadwords, and the GS wants palettized
    // transfer widths of 8 texels or more.
    if ((bytes & 15) != 0 || (indexed && dw < 8)) break;
    auto* dst = static_cast<unsigned char*>(memalign(128, (bytes + 127) & ~127));
    if (dst == nullptr) break;
    memset(dst, 0, bytes);
    for (int y = 0; y < dh; y++) {
      const int y0 = y * 2, y1 = sh > 1 ? y * 2 + 1 : y * 2;
      for (int x = 0; x < dw; x++) {
        const int x0 = x * 2, x1 = x * 2 + 1;
        if (indexed) {
          const u32 idx[4] = {mipGetIndex(src, sw, x0, y0, bits),
                              mipGetIndex(src, sw, x1, y0, bits),
                              mipGetIndex(src, sw, x0, y1, bits),
                              mipGetIndex(src, sw, x1, y1, bits)};
          // Pixel art keeps its palette: the index seen most (2+ of 4)
          // wins outright; only a 4-way tie averages and re-quantizes.
          int best = -1, bestCount = 1;
          for (int a = 0; a < 4; a++) {
            int c = 0;
            for (int b = 0; b < 4; b++) c += idx[a] == idx[b];
            if (c > bestCount) {
              bestCount = c;
              best = a;
            }
          }
          u32 out;
          if (best >= 0) {
            out = idx[best];
          } else {
            int acc[4] = {0, 0, 0, 0};
            for (int a = 0; a < 4; a++) {
              const u8* e = mipClutEntry(clutData, entries, idx[a]);
              for (int c = 0; c < 4; c++) acc[c] += e[c];
            }
            for (int c = 0; c < 4; c++) acc[c] = (acc[c] + 2) >> 2;
            int bestDist = 0x7FFFFFFF;
            out = idx[0];
            for (int i = 0; i < entries; i++) {
              const u8* e = mipClutEntry(clutData, entries, i);
              int d = 0;
              for (int c = 0; c < 4; c++) {
                const int t = e[c] - acc[c];
                d += t * t;
              }
              if (d < bestDist) {
                bestDist = d;
                out = static_cast<u32>(i);
                if (d == 0) break;
              }
            }
          }
          mipSetIndex(dst, dw, x, y, bits, out);
        } else {
          const int bpp = bits / 8;
          const u8* p[4] = {src + (y0 * sw + x0) * bpp, src + (y0 * sw + x1) * bpp,
                            src + (y1 * sw + x0) * bpp, src + (y1 * sw + x1) * bpp};
          u8* o = dst + (y * dw + x) * bpp;
          for (int c = 0; c < bpp; c++)
            o[c] = static_cast<u8>((p[0][c] + p[1][c] + p[2][c] + p[3][c] + 2) >> 2);
        }
      }
    }
    mipChain[level].width = dw;
    mipChain[level].height = dh;
    mipChain[level].data = dst;
    built++;
    src = dst;
    sw = dw;
    sh = dh;
  }
  mipLevels = static_cast<u8>(built);
  return built;
}

}  // namespace Tyra
