/*
# ______       ____   ___
#   |     \/   ____| |___|
#   |     |   |   \  |   |
#-----------------------------------------------------------------------
# Copyright 2026, tyra - https://github.com/h4570/tyrav2
# Licensed under Apache License 2.0
*/

// DXT1 / DXT5 encoding and upload (xbox_dxt.hpp). The encoder fits each
// 4x4 block's colours along their main axis (power iteration on the
// covariance), pulls the ends in by 1/16 of the range, and picks the
// nearest of the block's palette per texel - the usual "range fit". It
// runs once per texture at load.

#include "xbox_dxt.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

#if !defined(TYRA_XBOX_DXT_HOST_TEST)
#include <pbkit/pbkit.h>
#include <pbkit/nv_regs.h>
#include <xboxkrnl/xboxkrnl.h>
#endif

namespace Tyra {
namespace Platform {
namespace XboxDxt {
namespace {

uint32_t gCompressed = 0, gRgba = 0, gCount = 0;

uint16_t to565(const float c[3]) {
  auto q = [](float v, int bits) {
    const int max = (1 << bits) - 1;
    int i = static_cast<int>(v * max / 255.0F + 0.5F);
    return std::clamp(i, 0, max);
  };
  return static_cast<uint16_t>((q(c[0], 5) << 11) | (q(c[1], 6) << 5) |
                               q(c[2], 5));
}

void from565(uint16_t v, int out[3]) {
  const int r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
  out[0] = (r << 3) | (r >> 2);
  out[1] = (g << 2) | (g >> 4);
  out[2] = (b << 3) | (b >> 2);
}

// One colour block (8 bytes). `use` marks the texels that count (the
// opaque ones); `threeColour` asks for DXT1's 3-colour + clear mode, where
// unused texels get index 3 (clear).
void colourBlock(const unsigned char px[16][4], const bool use[16],
                 bool threeColour, unsigned char out[8]) {
  float mean[3] = {0, 0, 0};
  int n = 0;
  for (int i = 0; i < 16; i++)
    if (use[i]) {
      for (int c = 0; c < 3; c++) mean[c] += px[i][c];
      n++;
    }
  if (n == 0) {  // all clear
    std::memset(out, 0, 4);
    std::memset(out + 4, 0xFF, 4);
    return;
  }
  for (float& m : mean) m /= n;
  float cov[6] = {0, 0, 0, 0, 0, 0};  // rr rg rb gg gb bb
  for (int i = 0; i < 16; i++) {
    if (!use[i]) continue;
    const float r = px[i][0] - mean[0], g = px[i][1] - mean[1],
                b = px[i][2] - mean[2];
    cov[0] += r * r; cov[1] += r * g; cov[2] += r * b;
    cov[3] += g * g; cov[4] += g * b; cov[5] += b * b;
  }
  float axis[3] = {1.0F, 1.0F, 1.0F};
  for (int it = 0; it < 6; it++) {
    const float x = cov[0] * axis[0] + cov[1] * axis[1] + cov[2] * axis[2];
    const float y = cov[1] * axis[0] + cov[3] * axis[1] + cov[4] * axis[2];
    const float z = cov[2] * axis[0] + cov[4] * axis[1] + cov[5] * axis[2];
    const float m = std::max(std::max(std::abs(x), std::abs(y)), std::abs(z));
    if (m < 1e-6F) break;
    axis[0] = x / m; axis[1] = y / m; axis[2] = z / m;
  }
  float lo = 1e30F, hi = -1e30F;
  for (int i = 0; i < 16; i++) {
    if (!use[i]) continue;
    const float t = (px[i][0] - mean[0]) * axis[0] +
                    (px[i][1] - mean[1]) * axis[1] +
                    (px[i][2] - mean[2]) * axis[2];
    lo = std::min(lo, t);
    hi = std::max(hi, t);
  }
  const float len2 = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
  const float inset = (hi - lo) / 16.0F;
  lo += inset;
  hi -= inset;
  float e0[3], e1[3];
  for (int c = 0; c < 3; c++) {
    const float a = len2 > 1e-12F ? axis[c] / len2 : 0.0F;
    e0[c] = std::clamp(mean[c] + a * hi, 0.0F, 255.0F);
    e1[c] = std::clamp(mean[c] + a * lo, 0.0F, 255.0F);
  }
  uint16_t c0 = to565(e0), c1 = to565(e1);
  if (threeColour ? c0 > c1 : c0 < c1) std::swap(c0, c1);

  int pal[4][3];
  from565(c0, pal[0]);
  from565(c1, pal[1]);
  const bool four = c0 > c1;
  for (int c = 0; c < 3; c++) {
    if (four) {
      pal[2][c] = (2 * pal[0][c] + pal[1][c]) / 3;
      pal[3][c] = (pal[0][c] + 2 * pal[1][c]) / 3;
    } else {
      pal[2][c] = (pal[0][c] + pal[1][c]) / 2;
      pal[3][c] = 0;
    }
  }
  uint32_t bits = 0;
  for (int i = 0; i < 16; i++) {
    int best = 0;
    if (!use[i] && threeColour) {
      best = 3;
    } else {
      int bestD = 1 << 30;
      for (int k = 0; k < (four ? 4 : 3); k++) {
        const int dr = px[i][0] - pal[k][0], dg = px[i][1] - pal[k][1],
                  db = px[i][2] - pal[k][2];
        const int d = dr * dr + dg * dg + db * db;
        if (d < bestD) { bestD = d; best = k; }
      }
    }
    bits |= static_cast<uint32_t>(best) << (i * 2);
  }
  out[0] = c0 & 0xFF; out[1] = c0 >> 8;
  out[2] = c1 & 0xFF; out[3] = c1 >> 8;
  std::memcpy(out + 4, &bits, 4);
}

// DXT5's alpha half (8 bytes): 8-value mode between the block's extremes.
void alphaBlock(const unsigned char px[16][4], unsigned char out[8]) {
  int a0 = 0, a1 = 255;
  for (int i = 0; i < 16; i++) {
    a0 = std::max(a0, static_cast<int>(px[i][3]));
    a1 = std::min(a1, static_cast<int>(px[i][3]));
  }
  out[0] = static_cast<unsigned char>(a0);
  out[1] = static_cast<unsigned char>(a1);
  int pal[8] = {a0, a1};
  for (int k = 1; k < 7; k++) pal[k + 1] = ((7 - k) * a0 + k * a1) / 7;
  uint64_t bits = 0;
  for (int i = 0; i < 16; i++) {
    int best = 0, bestD = 1 << 30;
    if (a0 != a1)
      for (int k = 0; k < 8; k++) {
        const int d = std::abs(px[i][3] - pal[k]);
        if (d < bestD) { bestD = d; best = k; }
      }
    bits |= static_cast<uint64_t>(best) << (i * 3);
  }
  for (int b = 0; b < 6; b++) out[2 + b] = (bits >> (b * 8)) & 0xFF;
}

// One level down: 2x2 box. A DXT1 (cutout) texture keeps clear-or-opaque
// alpha and averages only the opaque texels' colour, so leaves neither
// grow dark fringes nor fade away at a distance.
std::vector<unsigned char> halve(const std::vector<unsigned char>& src, int w,
                                 int h, bool cutout) {
  const int nw = std::max(1, w / 2), nh = std::max(1, h / 2);
  std::vector<unsigned char> dst(static_cast<size_t>(nw) * nh * 4);
  for (int y = 0; y < nh; y++)
    for (int x = 0; x < nw; x++) {
      int sum[4] = {0, 0, 0, 0}, wsum = 0, opaque = 0;
      for (int dy = 0; dy < 2; dy++)
        for (int dx = 0; dx < 2; dx++) {
          const int sx = std::min(x * 2 + dx, w - 1);
          const int sy = std::min(y * 2 + dy, h - 1);
          const unsigned char* p = &src[(static_cast<size_t>(sy) * w + sx) * 4];
          const int wt = cutout ? (p[3] >= 128 ? 1 : 0) : p[3] + 1;
          for (int c = 0; c < 3; c++) sum[c] += p[c] * wt;
          wsum += wt;
          sum[3] += p[3];
          opaque += p[3] >= 128;
        }
      unsigned char* o = &dst[(static_cast<size_t>(y) * nw + x) * 4];
      if (wsum == 0) {  // a cutout cell with nothing opaque: plain average
        for (int dy = 0; dy < 2; dy++)
          for (int dx = 0; dx < 2; dx++) {
            const int sx = std::min(x * 2 + dx, w - 1);
            const int sy = std::min(y * 2 + dy, h - 1);
            const unsigned char* p =
                &src[(static_cast<size_t>(sy) * w + sx) * 4];
            for (int c = 0; c < 3; c++) sum[c] += p[c];
          }
        wsum = 4;
      }
      for (int c = 0; c < 3; c++) o[c] = static_cast<unsigned char>(sum[c] / wsum);
      o[3] = cutout ? (opaque >= 2 ? 255 : 0)
                    : static_cast<unsigned char>(sum[3] / 4);
    }
  return dst;
}

int log2i(int v) {
  int l = 0;
  while ((1 << l) < v) l++;
  return l;
}

}  // namespace

// The encoder alone (host-testable): every level, base first.
std::vector<unsigned char> encodeAll(const unsigned char* rgba, int width,
                                     int height, bool* dxt5, int* levels) {
  bool smooth = false;
  for (int i = 0; i < width * height; i++) {
    const unsigned char a = rgba[i * 4 + 3];
    if (a != 0 && a != 255) { smooth = true; break; }
  }
  *dxt5 = smooth;
  const int blockBytes = smooth ? 16 : 8;
  std::vector<unsigned char> out;
  std::vector<unsigned char> level(rgba, rgba + static_cast<size_t>(width) * height * 4);
  int w = width, h = height, count = 0;
  for (;;) {
    const int bw = std::max(1, (w + 3) / 4), bh = std::max(1, (h + 3) / 4);
    const size_t base = out.size();
    out.resize(base + static_cast<size_t>(bw) * bh * blockBytes);
    for (int by = 0; by < bh; by++)
      for (int bx = 0; bx < bw; bx++) {
        unsigned char px[16][4];
        bool use[16];
        for (int i = 0; i < 16; i++) {
          const int x = std::min(bx * 4 + (i & 3), w - 1);
          const int y = std::min(by * 4 + (i >> 2), h - 1);
          std::memcpy(px[i], &level[(static_cast<size_t>(y) * w + x) * 4], 4);
          use[i] = smooth || px[i][3] >= 128;
        }
        unsigned char* o = &out[base + (static_cast<size_t>(by) * bw + bx) * blockBytes];
        if (smooth) {
          alphaBlock(px, o);
          colourBlock(px, use, false, o + 8);
        } else {
          bool anyClear = false;
          for (bool u : use) anyClear |= !u;
          colourBlock(px, use, anyClear, o);
        }
      }
    count++;
    if (w == 1 && h == 1) break;
    level = halve(level, w, h, !smooth);
    w = std::max(1, w / 2);
    h = std::max(1, h / 2);
  }
  *levels = count;
  return out;
}

#if !defined(TYRA_XBOX_DXT_HOST_TEST)

bool make(const unsigned char* rgba, int width, int height, Texture* out) {
  const bool pow2 = width >= 4 && height >= 4 && (width & (width - 1)) == 0 &&
                    (height & (height - 1)) == 0 && width <= 4096 &&
                    height <= 4096;
  if (!pow2) return false;
  bool dxt5 = false;
  int levels = 0;
  const auto data = encodeAll(rgba, width, height, &dxt5, &levels);
  void* mem = MmAllocateContiguousMemoryEx(
      data.size(), 0, 0x03FFAFFF, 128, PAGE_WRITECOMBINE | PAGE_READWRITE);
  if (!mem) return false;
  std::memcpy(mem, data.data(), data.size());

  auto mask = [](uint32_t m, uint32_t v) {
    return (v << (__builtin_ffs(static_cast<int>(m)) - 1)) & m;
  };
  out->offset = reinterpret_cast<uint32_t>(mem) & 0x03FFFFFF;
  out->dxt5 = dxt5;
  out->bytes = static_cast<uint32_t>(data.size());
  out->memory = mem;
  out->rgbaBytes = static_cast<uint32_t>(width) * height * 4;
  out->format =
      mask(NV097_SET_TEXTURE_FORMAT_CONTEXT_DMA, 2) |  // DMA B, as pbGL
      mask(NV097_SET_TEXTURE_FORMAT_BORDER_SOURCE,
           NV097_SET_TEXTURE_FORMAT_BORDER_SOURCE_COLOR) |
      mask(NV097_SET_TEXTURE_FORMAT_DIMENSIONALITY, 2) |
      mask(NV097_SET_TEXTURE_FORMAT_COLOR,
           dxt5 ? NV097_SET_TEXTURE_FORMAT_COLOR_L_DXT45_A8R8G8B8
                : NV097_SET_TEXTURE_FORMAT_COLOR_L_DXT1_A1R5G5B5) |
      mask(NV097_SET_TEXTURE_FORMAT_MIPMAP_LEVELS, levels) |
      mask(NV097_SET_TEXTURE_FORMAT_BASE_SIZE_U, log2i(width)) |
      mask(NV097_SET_TEXTURE_FORMAT_BASE_SIZE_V, log2i(height)) |
      mask(NV097_SET_TEXTURE_FORMAT_BASE_SIZE_P, 0);
  gCompressed += out->bytes;
  gRgba += out->rgbaBytes;
  gCount++;
  return true;
}

void release(Texture* t) {
  if (!t || !t->memory) return;
  MmFreeContiguousMemory(t->memory);
  gCompressed -= t->bytes;
  gRgba -= t->rgbaBytes;
  gCount--;
  *t = Texture{};
}

uint32_t* push(uint32_t* p, const Texture& t, bool alphaKill, unsigned unit) {
  auto mask = [](uint32_t m, uint32_t v) {
    return (v << (__builtin_ffs(static_cast<int>(m)) - 1)) & m;
  };
  // pbGL's own constants (texture.c): wrap = 1 on U and V (GL_REPEAT);
  // filter min 6 = trilinear, mag 2 = bilinear, kernel 1 = quincunx. The
  // mip bias (signed, 1/256 steps) leans half a level sharper: the PS2
  // draws without mipmaps, and plain trilinear read as soft next to it.
  constexpr uint32_t kWrap = 1u | (1u << 8) | (1u << 16);
  constexpr uint32_t kLodBias = 0x2000u - 128u;  // -0.5
  const uint32_t filter = mask(NV097_SET_TEXTURE_FILTER_MIPMAP_LOD_BIAS,
                               kLodBias) |
                          mask(NV097_SET_TEXTURE_FILTER_MIN, 6) |
                          mask(NV097_SET_TEXTURE_FILTER_MAG, 2) |
                          mask(0x0000E000, 1);
  uint32_t control = mask(NV097_SET_TEXTURE_CONTROL0_ENABLE, 1) |
                     mask(NV097_SET_TEXTURE_CONTROL0_MIN_LOD_CLAMP, 0) |
                     mask(NV097_SET_TEXTURE_CONTROL0_MAX_LOD_CLAMP, 4095);
  if (alphaKill) control |= mask(NV097_SET_TEXTURE_CONTROL0_ALPHA_KILL_ENABLE, 1);
  const uint32_t u = unit * 64;  // the next unit's methods start 0x40 on
  p = pb_push1(p, NV097_SET_TEXTURE_OFFSET + u, t.offset);
  p = pb_push1(p, NV097_SET_TEXTURE_FORMAT + u, t.format);
  p = pb_push1(p, NV097_SET_TEXTURE_PALETTE + u, 0);
  p = pb_push1(p, NV097_SET_TEXTURE_ADDRESS + u, kWrap);
  p = pb_push1(p, NV097_SET_TEXTURE_CONTROL0 + u, control);
  p = pb_push1(p, NV097_SET_TEXTURE_FILTER + u, filter);
  return p;
}

void totals(uint32_t* compressed, uint32_t* rgba, uint32_t* count) {
  *compressed = gCompressed;
  *rgba = gRgba;
  *count = gCount;
}

#endif

}  // namespace XboxDxt
}  // namespace Platform
}  // namespace Tyra
