/*
 * What is drawn flat on the screen: smooth text and simple shapes, as one list
 * of coloured triangles. Nothing here knows of the graphics card; only
 * pc_modern_vk.cpp includes it, and draws the list over the picture.
 */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "modern_fonts.h"
#define STB_RECT_PACK_IMPLEMENTATION
#define STBRP_STATIC
#include "stb_rect_pack.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

namespace Tyra {
namespace Platform {
namespace Modern {
namespace {

struct ScreenVertex {
  float x, y, u, v;  // u below 0: plain colour
  uint8_t color[4];
};
struct ScreenBatch {
  int page;  // whose letters, -1 = any, below that picture -2 - page
  uint32_t first, count;
};
std::vector<ScreenVertex> screenList;
std::vector<ScreenBatch> screenBatches;
Mood screenColours;

// The letters of one font at one size, drawn at just that size to be sharp.
// Those over kExact, as titles are on a 4K screen, share one big page each.
#ifdef TYRA_PS3
constexpr bool kWholeDots = true;  // 720 lines: letters start on a dot, or small ones look smeared
#else
constexpr bool kWholeDots = false;
#endif
struct FontPage {
  static constexpr int kExact = 90, kBig = 180;
  int side = 1024;
  int texture = -1;  // and `set` in pc_modern_vk.cpp
  float rise = 0;    // from the top of a line to the letters' feet
  std::map<int, stbtt_packedchar> letters;
};
std::vector<FontPage> fontPages;
std::map<int, int> fontPageOf;  // size * 2 + bold -> page

// Western Europe's letters, and the marks a text editor likes to put in.
constexpr struct {
  int from, count;
} kLetters[] = {{0x20, 95}, {0xA0, 224}, {0x2013, 2}, {0x2018, 2}, {0x201C, 2}, {0x2022, 1}, {0x2026, 1}, {0x20AC, 1}};

int fontPage(int px, bool bold) {
  px = px > FontPage::kExact ? FontPage::kBig : std::max(px, 8);
  const auto [at, fresh] = fontPageOf.try_emplace(px * 2 + bold, static_cast<int>(fontPages.size()));
  if (!fresh) return at->second;
  const unsigned char* file = bold ? modern_font_bold : modern_font_plain;
  // The smallest page they fit on: with a dozen sizes in use, a megabyte for
  // each is a lot on a console.
  FontPage p;
  const int wide = px < 28 && !kWholeDots ? 2 : 1;
  int side = 256;
  while (side < 2048 && static_cast<float>(side) * side < 328 * (0.5F * px * wide + 2) * (0.8F * px + 2)) side *= 2;
  std::vector<unsigned char> gray;
  for (bool fits = false; !fits; side *= 2) {
    p.side = side, fits = true;
    gray.assign(static_cast<size_t>(side) * side, 0);
    stbtt_pack_context pack;
    stbtt_PackBegin(&pack, gray.data(), side, side, 0, 2, nullptr);
    if (wide > 1) stbtt_PackSetOversampling(&pack, 2, 1);
    for (const auto& l : kLetters) {
      std::vector<stbtt_packedchar> got(static_cast<size_t>(l.count));
      fits = stbtt_PackFontRange(&pack, file, 0, static_cast<float>(px), l.from, l.count, got.data()) && fits;
      for (int k = 0; k < l.count; k++) p.letters[l.from + k] = got[static_cast<size_t>(k)];
    }
    stbtt_PackEnd(&pack);
    fits = fits || side >= 2048;
  }
  stbtt_fontinfo info;
  stbtt_InitFont(&info, file, 0);
  int up, down, gap;
  stbtt_GetFontVMetrics(&info, &up, &down, &gap);
  p.rise = static_cast<float>(up) * stbtt_ScaleForPixelHeight(&info, static_cast<float>(px));
  std::vector<unsigned char> rgba(gray.size() * 4, 255);
  for (size_t k = 0; k < gray.size(); k++) rgba[k * 4 + 3] = gray[k];
  p.texture = makeTexture(p.side, p.side, rgba.data());
  fontPages.push_back(p);
  return at->second;
}
// How much larger than on their page the letters are to be.
float fontGrows(float px) {
  const auto size = static_cast<float>(std::lround(px));
  return size > FontPage::kExact ? size / FontPage::kBig : 1;
}

// One letter from UTF-8, moving `k` on.
int nextLetter(const std::string& s, size_t& k) {
  const auto b = static_cast<unsigned char>(s[k++]);
  const int more = b >= 0xF0 ? 3 : b >= 0xE0 ? 2 : b >= 0xC0 ? 1 : 0;
  int c = more == 3 ? b & 7 : more == 2 ? b & 15 : more == 1 ? b & 31 : b;
  for (int q = 0; q < more && k < s.size(); q++) c = c << 6 | (static_cast<unsigned char>(s[k++]) & 63);
  return c;
}

ScreenVertex inked(float x, float y, float u, float v, const float c[4], float part = 1) {
  ScreenVertex o{x, y, u, v, {}};
  const float* m = screenColours.m;
  for (int k = 0; k < 3; k++, m += 4) o.color[k] = static_cast<uint8_t>(std::clamp(m[0] * c[0] + m[1] * c[1] + m[2] * c[2] + m[3], 0.0F, 1.0F) * 255 + 0.5F);
  o.color[3] = static_cast<uint8_t>(std::clamp(c[3] * part, 0.0F, 1.0F) * 255 + 0.5F);
  return o;
}
void screenPut(int page, const ScreenVertex* v, uint32_t n) {
  if (screenBatches.empty() || (page != -1 && screenBatches.back().page != -1 && screenBatches.back().page != page))
    screenBatches.push_back({page, static_cast<uint32_t>(screenList.size()), 0});
  if (page != -1) screenBatches.back().page = page;
  screenList.insert(screenList.end(), v, v + n);
  screenBatches.back().count += n;
}

}  // namespace

void screenMood(const Mood& m) { screenColours = m; }

Mood Mood::then(const Mood& n) const {
  Mood r;
  for (int y = 0; y < 3; y++)
    for (int x = 0; x < 4; x++) {
      r.m[y * 4 + x] = x == 3 ? n.m[y * 4 + 3] : 0;
      for (int k = 0; k < 3; k++) r.m[y * 4 + x] += n.m[y * 4 + k] * m[k * 4 + x];
    }
  return r;
}
Mood Mood::part(float how) const {
  Mood r;
  for (int k = 0; k < 12; k++) r.m[k] += (m[k] - r.m[k]) * how;
  return r;
}
Mood mood(float red, float green, float blue, float saturation, float contrast) {
  const float tint[3] = {red, green, blue}, gray[3] = {0.299F, 0.587F, 0.114F};
  Mood r;
  for (int y = 0; y < 3; y++) {
    for (int x = 0; x < 3; x++) r.m[y * 4 + x] = (gray[x] * (1 - saturation) + (x == y ? saturation : 0)) * tint[y] * contrast;
    r.m[y * 4 + 3] = 0.5F * (1 - contrast);
  }
  return r;
}
// What somebody with that sight sees (Machado, Oliveira and Fernandes, 2009);
// the difference they miss is put where they can see it.
Mood tellApart(int kind, float strong) {
  static const float seen[3][9] = {{0.152286F, 1.052583F, -0.204868F, 0.114503F, 0.786281F, 0.099216F, -0.003882F, -0.048116F, 1.051998F},
                                   {0.367322F, 0.860646F, -0.227968F, 0.280085F, 0.672501F, 0.047413F, -0.011820F, 0.042940F, 0.968881F},
                                   {1.255528F, -0.076749F, -0.178779F, -0.078411F, 0.930809F, 0.147602F, 0.004733F, 0.691367F, 0.303900F}};
  static const float moved[2][9] = {{0, 0, 0, 0.7F, 1, 0, 0.7F, 0, 1}, {1, 0, 0.7F, 0, 1, 0.7F, 0, 0, 0}};
  Mood r;
  if (kind < 1 || kind > 3) return r;
  const float *s = seen[kind - 1], *to = moved[kind == 3];
  for (int y = 0; y < 3; y++)
    for (int x = 0; x < 3; x++)
      for (int k = 0; k < 3; k++) r.m[y * 4 + x] += to[y * 3 + k] * ((k == x ? 1.0F : 0.0F) - s[k * 3 + x]);
  return r.part(strong);
}

float textWidth(const std::string& text, float px, bool bold) {
  const FontPage& p = fontPages[static_cast<size_t>(fontPage(static_cast<int>(std::lround(px)), bold))];
  float most = 0, x = 0;
  for (size_t k = 0; k < text.size();) {
    const int c = nextLetter(text, k);
    if (c == '\n') x = 0;
    else if (const auto l = p.letters.find(c); l != p.letters.end()) x += l->second.xadvance;
    most = std::max(most, x);
  }
  return most * fontGrows(px);
}

void text(const std::string& words, float x, float y, float px, const float rgba[4], bool bold) {
  const int page = fontPage(static_cast<int>(std::lround(px)), bold);
  const FontPage& p = fontPages[static_cast<size_t>(page)];
  const float grows = fontGrows(px), left = std::round(x);
  float ax = 0, ay = std::round(y + p.rise * grows);  // ax: along the line, in the page's size
  for (size_t k = 0; k < words.size();) {
    const int c = nextLetter(words, k);
    if (c == '\n') {
      ax = 0, ay += std::round(px * 1.25F);
      continue;
    }
    auto l = p.letters.find(c);
    if (l == p.letters.end()) l = p.letters.find('?');
    stbtt_aligned_quad q;
    float down = 0;
    stbtt_GetPackedQuad(&l->second, p.side, p.side, 0, &ax, &down, &q, kWholeDots && px < 28);
    for (float* e : {&q.x0, &q.x1}) *e = left + *e * grows;
    for (float* e : {&q.y0, &q.y1}) *e = ay + *e * grows;
    const ScreenVertex a = inked(q.x0, q.y0, q.s0, q.t0, rgba), b = inked(q.x1, q.y0, q.s1, q.t0, rgba),
                       d = inked(q.x0, q.y1, q.s0, q.t1, rgba), e = inked(q.x1, q.y1, q.s1, q.t1, rgba);
    const ScreenVertex six[6] = {a, b, e, a, e, d};
    screenPut(page, six, 6);
  }
}

void blob(const std::vector<float>& rim, float cx, float cy, const float rgba[4]) {
  // The colour runs out over the last pixel, so edges come out smooth.
  const size_t n = rim.size() / 2;
  if (n < 3) return;
  std::vector<float> out(n * 2);
  float area = 0;
  for (size_t k = 0; k < n; k++) {
    const size_t j = (k + 1) % n;
    area += rim[k * 2] * rim[j * 2 + 1] - rim[j * 2] * rim[k * 2 + 1];
  }
  const float way = area > 0 ? 1.0F : -1.0F;
  for (size_t k = 0; k < n; k++) {
    const size_t a = (k + n - 1) % n, b = (k + 1) % n;
    float nx = 0, ny = 0;
    for (const auto& [f, t] : {std::pair{a, k}, std::pair{k, b}}) {
      const float dx = rim[t * 2] - rim[f * 2], dy = rim[t * 2 + 1] - rim[f * 2 + 1], l = std::max(std::hypot(dx, dy), 1e-4F);
      nx += dy / l * way, ny -= dx / l * way;
    }
    const float l = std::max(std::hypot(nx, ny), 0.5F);
    out[k * 2] = nx / l * 0.5F, out[k * 2 + 1] = ny / l * 0.5F;
  }
  std::vector<ScreenVertex> v;
  for (size_t k = 0; k < n; k++) {
    const size_t j = (k + 1) % n;
    const auto at = [&](size_t i, float s, float part) { return inked(rim[i * 2] + out[i * 2] * s, rim[i * 2 + 1] + out[i * 2 + 1] * s, -1, 0, rgba, part); };
    const ScreenVertex a = at(k, -1, 1), b = at(j, -1, 1), c = at(k, 1, 0), d = at(j, 1, 0);
    for (const ScreenVertex& q : {inked(cx, cy, -1, 0, rgba), a, b, a, c, d, a, d, b}) v.push_back(q);
  }
  screenPut(-1, v.data(), static_cast<uint32_t>(v.size()));
}

void panel(float x, float y, float w, float h, float round, const float rgba[4]) {
  round = std::min({round, w / 2, h / 2});
  std::vector<float> rim;
  const int steps = round < 1 ? 0 : 6;
  for (int corner = 0; corner < 4; corner++)
    for (int k = 0; k <= steps; k++) {
      const float a = (static_cast<float>(corner) + (steps ? static_cast<float>(k) / static_cast<float>(steps) : 0)) * 1.5707963F;
      const float cx = corner == 0 || corner == 3 ? x + w - round : x + round, cy = corner < 2 ? y + h - round : y + round;
      rim.push_back(cx + round * std::cos(a)), rim.push_back(cy + round * std::sin(a));
    }
  blob(rim, x + w / 2, y + h / 2, rgba);
}

void picture(int texture, float x, float y, float w, float h, const float rgba[4], bool sharp) {
  if (texture < 0) return;
  ScreenVertex c[4];
  for (int k = 0; k < 4; k++) {
    const float u = k == 1 || k == 2 ? 1.0F : 0.0F, v = k > 1 ? 1.0F : 0.0F;
    c[k] = {x + w * u, y + h * v, u + (sharp ? 4.0F : 2.0F), v, {}};
    for (int q = 0; q < 4; q++) c[k].color[q] = static_cast<uint8_t>(std::clamp(rgba[q], 0.0F, 1.0F) * 255 + 0.5F);
  }
  const ScreenVertex all[6] = {c[0], c[1], c[2], c[0], c[2], c[3]};
  screenPut(-2 - texture, all, 6);
}

void ring(float cx, float cy, float inner, float outer, float from, float to, const float rgba[4]) {
  // 0 is straight up, 1 once round, clockwise.
  if (to <= from) return;
  const int steps = std::max(2, static_cast<int>(std::ceil((to - from) * 48)));
  const float r[4] = {inner - 0.5F, inner + 0.5F, outer - 0.5F, outer + 0.5F}, part[4] = {0, 1, 1, 0};
  std::vector<ScreenVertex> v;
  for (int k = 0; k < steps; k++) {
    float s[2], c[2];
    for (int e = 0; e < 2; e++) {
      const float a = (from + (to - from) * static_cast<float>(k + e) / static_cast<float>(steps)) * 6.2831853F;
      s[e] = std::sin(a), c[e] = -std::cos(a);
    }
    for (int b = 0; b < 3; b++) {
      const auto at = [&](int e, int q) { return inked(cx + s[e] * r[q], cy + c[e] * r[q], -1, 0, rgba, part[q]); };
      for (const ScreenVertex& q : {at(0, b), at(0, b + 1), at(1, b + 1), at(0, b), at(1, b + 1), at(1, b)}) v.push_back(q);
    }
  }
  screenPut(-1, v.data(), static_cast<uint32_t>(v.size()));
}

void label(const std::string& words, float x, float y, float size) {
  const float px = size * 10.5F, pad = size * 6, plate[4] = {0.05F, 0.06F, 0.08F, 0.62F}, ink[4] = {0.96F, 0.96F, 0.90F, 1};
  const auto lines = static_cast<float>(1 + std::count(words.begin(), words.end(), '\n'));
  panel(x - pad, y - pad, textWidth(words, px, false) + pad * 2, lines * std::round(std::round(px) * 1.25F) + pad * 2, size * 4, plate);
  text(words, x, y, std::round(px), ink, false);
}

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
