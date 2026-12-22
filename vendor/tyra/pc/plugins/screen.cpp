// Licensed under Apache License 2.0
#include "screen.hpp"

#include <algorithm>
#include <cmath>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include "plugin_fonts.h"  // made by CMake from resources/fonts

namespace omni::plugins {

struct Screen::Font {
  stbtt_fontinfo info{};
  int up = 0, down = 0, gap = 0;
  int which = 0;
  Font(const unsigned char* bytes, int n) : which(n) {
    stbtt_InitFont(&info, bytes, 0);
    stbtt_GetFontVMetrics(&info, &up, &down, &gap);
  }
  float tall() const { return static_cast<float>(up - down + gap); }
  float scale(float size) const { return stbtt_ScaleForPixelHeight(&info, size); }
};

struct Screen::Glyph {
  int w = 0, h = 0, x = 0, y = 0;
  std::vector<unsigned char> dots;
};

namespace {

// The next letter of a UTF-8 text; a broken one is a question mark.
int letter(const std::string& s, size_t& at) {
  const auto b = [&](size_t i) { return i < s.size() ? static_cast<unsigned char>(s[i]) : 0; };
  const int c = b(at++);
  if (c < 0x80) return c;
  const int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
  if (!more) return '?';
  int out = c & (0x3f >> more);
  for (int i = 0; i < more; i++) {
    if ((b(at) & 0xc0) != 0x80) return '?';
    out = out << 6 | (b(at++) & 0x3f);
  }
  return out;
}

float wide(const stbtt_fontinfo& f, const std::string& s, float scale) {
  float w = 0;
  int before = 0;
  for (size_t i = 0; i < s.size();) {
    const int c = letter(s, i);
    int advance = 0;
    stbtt_GetCodepointHMetrics(&f, c, &advance, nullptr);
    if (before) advance += stbtt_GetCodepointKernAdvance(&f, before, c);
    w += static_cast<float>(advance) * scale;
    before = c;
  }
  return w;
}

}  // namespace

Screen::Screen() : plain_(new Font(plugin_font_plain, 0)), bold_(new Font(plugin_font_bold, 1)) {}
Screen::~Screen() = default;

std::vector<std::string> Screen::lines(const Mark& m, const Font& f, float size, float wrap, std::vector<float>* widths) const {
  std::vector<std::string> out;
  const float scale = f.scale(size);
  size_t from = 0;
  while (from <= m.text.size()) {
    size_t to = m.text.find('\n', from);
    if (to == std::string::npos) to = m.text.size();
    std::string rest = m.text.substr(from, to - from), now;
    from = to + 1;
    if (wrap > 0) {
      size_t at = 0;
      while (at < rest.size()) {
        size_t end = rest.find(' ', at + 1);
        if (end == std::string::npos) end = rest.size();
        const std::string word = rest.substr(at, end - at);
        if (!now.empty() && wide(f.info, now + word, scale) > wrap) {
          out.push_back(std::move(now));
          now = word.substr(word[0] == ' ' ? 1 : 0);
        } else {
          now += word;
        }
        at = end;
      }
      out.push_back(std::move(now));
    } else {
      out.push_back(std::move(rest));
    }
  }
  if (widths)
    for (const auto& l : out) widths->push_back(wide(f.info, l, scale));
  return out;
}

void Screen::measure(const Mark& m, float& w, float& h) const {
  const Font& f = m.bold ? *bold_ : *plain_;
  std::vector<float> widths;
  const auto all = lines(m, f, m.size, m.w, &widths);
  w = *std::max_element(widths.begin(), widths.end());
  h = static_cast<float>(all.size()) * f.tall() * f.scale(m.size);
}

void Screen::dot(int x, int y, uint32_t color, float alpha) {
  if (x < 0 || y < 0 || x >= width_ || y >= height_ || alpha <= 0) return;
  Tile& t = tiles_[static_cast<size_t>(y / kTile * across_ + x / kTile)];
  if (t.rgba.empty()) t.rgba.assign(kTile * kTile * 4, 0);
  t.used = t.fresh = true;
  uint8_t* p = &t.rgba[static_cast<size_t>((y % kTile * kTile + x % kTile) * 4)];
  const float a = std::min(alpha, 1.0F), under = static_cast<float>(p[3]) / 255.0F * (1 - a), sum = a + under;
  for (int c = 0; c < 3; c++) {
    const float over = static_cast<float>(color >> (16 - 8 * c) & 255);
    p[c] = static_cast<uint8_t>((over * a + static_cast<float>(p[c]) * under) / sum + 0.5F);
  }
  p[3] = static_cast<uint8_t>(sum * 255.0F + 0.5F);
}

void Screen::box(const Mark& m, float s) {
  const float x0 = m.x * s, y0 = m.y * s, x1 = (m.x + m.w) * s, y1 = (m.y + m.h) * s;
  if (!(x1 > x0 && y1 > y0)) return;
  const float r = std::min({m.round * s, (x1 - x0) / 2, (y1 - y0) / 2});
  const float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, hx = (x1 - x0) / 2 - r, hy = (y1 - y0) / 2 - r;
  const float thick = m.size * s;
  const int left = std::max(0, static_cast<int>(x0) - 1), right = std::min(width_, static_cast<int>(x1) + 2);
  for (int y = std::max(0, static_cast<int>(y0) - 1); y < std::min(height_, static_cast<int>(y1) + 2); y++)
    for (int x = left; x < right; x++) {
      const float dx = std::fabs(static_cast<float>(x) + 0.5F - cx) - hx, dy = std::fabs(static_cast<float>(y) + 0.5F - cy) - hy;
      const float d = std::hypot(std::max(dx, 0.0F), std::max(dy, 0.0F)) + std::min(std::max(dx, dy), 0.0F) - r;
      float in = std::clamp(0.5F - d, 0.0F, 1.0F);
      if (m.size > 0) in = std::min(in, std::clamp(d + thick + 0.5F, 0.0F, 1.0F));
      if (in > 0) dot(x, y, m.color, in * m.alpha);
    }
}

void Screen::line(const Mark& m, float s) {
  const float ax = m.x * s, ay = m.y * s, bx = m.w * s, by = m.h * s, half = std::max(m.size * s, 1.0F) / 2;
  const float dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
  const auto low = [](float v) { return static_cast<int>(std::clamp(v, -1e6F, 1e6F)); };
  for (int y = std::max(0, low(std::min(ay, by) - half) - 1); y < std::min(height_, low(std::max(ay, by) + half) + 2); y++) {
    // Only the stretch of this row the line is near: a long slanted one's
    // bounding box is mostly empty.
    float from = std::min(ax, bx), to = std::max(ax, bx);
    if (std::fabs(dy) > 1e-3F) {
      float t0 = (static_cast<float>(y) - half - 1 - ay) / dy, t1 = (static_cast<float>(y) + half + 2 - ay) / dy;
      if (t0 > t1) std::swap(t0, t1);
      t0 = std::clamp(t0, 0.0F, 1.0F), t1 = std::clamp(t1, 0.0F, 1.0F);
      from = std::min(ax + dx * t0, ax + dx * t1), to = std::max(ax + dx * t0, ax + dx * t1);
    }
    for (int x = std::max(0, low(from - half) - 1); x < std::min(width_, low(to + half) + 2); x++) {
      const float px = static_cast<float>(x) + 0.5F - ax, py = static_cast<float>(y) + 0.5F - ay;
      const float t = len2 > 0 ? std::clamp((px * dx + py * dy) / len2, 0.0F, 1.0F) : 0.0F;
      const float in = std::clamp(half + 0.5F - std::hypot(px - dx * t, py - dy * t), 0.0F, 1.0F);
      if (in > 0) dot(x, y, m.color, in * m.alpha);
    }
  }
}

const Screen::Glyph& Screen::glyph(const Font& f, int code, float size) {
  const uint64_t id = static_cast<uint64_t>(std::lround(size * 4)) << 32 | static_cast<uint64_t>(f.which) << 31 | static_cast<uint32_t>(code);
  auto it = glyphs_.find(id);
  if (it != glyphs_.end()) return it->second;
  Glyph g;
  const float scale = f.scale(size);
  if (unsigned char* bits = stbtt_GetCodepointBitmap(&f.info, scale, scale, code, &g.w, &g.h, &g.x, &g.y)) {
    g.dots.assign(bits, bits + g.w * g.h);
    stbtt_FreeBitmap(bits, nullptr);
  }
  return glyphs_.emplace(id, std::move(g)).first->second;
}

void Screen::words(const Mark& m, float s) {
  const Font& f = m.bold ? *bold_ : *plain_;
  const float size = std::clamp(m.size, 4.0F, 200.0F) * s, scale = f.scale(size);
  std::vector<float> widths;
  // Wrapped at the design's size, so a text breaks the same in every window.
  const auto all = lines(m, f, m.size, m.w, &widths);
  float y = m.y * s + static_cast<float>(f.up) * scale;
  for (size_t k = 0; k < all.size(); k++, y += f.tall() * scale) {
    float x = m.x * s;
    if (m.align) x += (m.w - widths[k]) * s * (m.align == 1 ? 0.5F : 1.0F);
    int before = 0;
    for (size_t i = 0; i < all[k].size();) {
      const int c = letter(all[k], i);
      if (before) x += static_cast<float>(stbtt_GetCodepointKernAdvance(&f.info, before, c)) * scale;
      const Glyph& g = glyph(f, c, size);
      const int gx = static_cast<int>(std::lround(x)) + g.x, gy = static_cast<int>(std::lround(y)) + g.y;
      for (int v = 0; v < g.h; v++)
        for (int u = 0; u < g.w; u++)
          if (const unsigned char d = g.dots[static_cast<size_t>(v * g.w + u)]) dot(gx + u, gy + v, m.color, static_cast<float>(d) / 255.0F * m.alpha);
      int advance = 0;
      stbtt_GetCodepointHMetrics(&f.info, c, &advance, nullptr);
      x += static_cast<float>(advance) * scale;
      before = c;
    }
  }
}

// Each dot is the average of what lies under it, so a large picture made small
// stays clean; the color tints it.
void Screen::picture(const Mark& m, float s) {
  const float x0 = m.x * s, y0 = m.y * s, w = m.w * s, h = m.h * s;
  if (!m.picture || w < 0.5F || h < 0.5F) return;
  const Picture& p = *m.picture;
  const float su = static_cast<float>(p.w) / w, sv = static_cast<float>(p.h) / h;
  const int nu = std::clamp(static_cast<int>(std::ceil(su)), 1, 8), nv = std::clamp(static_cast<int>(std::ceil(sv)), 1, 8);
  for (int y = std::max(0, static_cast<int>(y0)); y < std::min(static_cast<float>(height_), std::ceil(y0 + h)); y++)
    for (int x = std::max(0, static_cast<int>(x0)); x < std::min(static_cast<float>(width_), std::ceil(x0 + w)); x++) {
      float sum[4] = {};
      for (int j = 0; j < nv; j++)
        for (int i = 0; i < nu; i++) {
          const float u = (static_cast<float>(x) - x0 + (static_cast<float>(i) + 0.5F) / static_cast<float>(nu)) * su;
          const float v = (static_cast<float>(y) - y0 + (static_cast<float>(j) + 0.5F) / static_cast<float>(nv)) * sv;
          if (u < 0 || v < 0 || u >= static_cast<float>(p.w) || v >= static_cast<float>(p.h)) continue;
          const uint8_t* d = &p.rgba[(static_cast<size_t>(v) * static_cast<size_t>(p.w) + static_cast<size_t>(u)) * 4];
          for (int c = 0; c < 3; c++) sum[c] += static_cast<float>(d[c]) * static_cast<float>(d[3]);
          sum[3] += d[3];
        }
      if (sum[3] <= 0) continue;
      uint32_t color = 0;
      for (int c = 0; c < 3; c++) color = color << 8 | static_cast<uint32_t>(sum[c] / sum[3] * static_cast<float>(m.color >> (16 - 8 * c) & 255) / 255.0F + 0.5F);
      dot(x, y, color, sum[3] / 255.0F / static_cast<float>(nu * nv) * m.alpha);
    }
}

void Screen::draw(const std::vector<Mark>& marks, int width, int height) {
  if (width != width_ || height != height_) {
    width_ = width, height_ = height;
    across_ = (width + kTile - 1) / kTile, down_ = (height + kTile - 1) / kTile;
    tiles_.assign(static_cast<size_t>(across_ * down_), {});
    glyphs_.clear();
  }
  if (glyphs_.size() > 4000) glyphs_.clear();
  for (Tile& t : tiles_) {
    t.fresh = t.used;
    if (t.used) std::fill(t.rgba.begin(), t.rgba.end(), 0);
    t.used = false;
  }
  const float s = static_cast<float>(height) / kTall;
  for (const Mark& m : marks) {
    if (m.kind == Mark::Kind::Box) box(m, s);
    else if (m.kind == Mark::Kind::Line) line(m, s);
    else if (m.kind == Mark::Kind::Picture) picture(m, s);
    else words(m, s);
  }
}

}  // namespace omni::plugins
