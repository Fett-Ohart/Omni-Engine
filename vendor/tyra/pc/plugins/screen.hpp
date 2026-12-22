/*
# TyraX Omni PC target - the boxes, lines and words plugins put on the screen,
# drawn into a picture (docs/plugins-for-games.md).
# Licensed under Apache License 2.0
*/

#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "model.hpp"

namespace omni::plugins {

/** In a screen that is always kTall high, whatever the window's size. */
struct Mark {
  enum class Kind { Box, Line, Text, Picture } kind = Kind::Box;
  float x = 0, y = 0, w = 0, h = 0;  // a line's other end; a text's w = where it wraps, 0 = nowhere
  float size = 22;                   // of letters; thickness of a line or an outline (0 = filled)
  float round = 0;
  float alpha = 1;
  uint32_t color = 0xffffff;
  bool bold = false;
  int align = 0;  // 0 left, 1 middle, 2 right of x (or of the width it wraps in)
  std::string text{};
  std::shared_ptr<const Picture> picture{};
  bool operator==(const Mark&) const = default;
};

constexpr float kTall = 720;

class Screen {
 public:
  Screen();
  ~Screen();
  /** Width and height of a text; `w` is where it wraps. */
  void measure(const Mark& text, float& w, float& h) const;
  /** Draws them all anew into a picture this large. */
  void draw(const std::vector<Mark>& marks, int width, int height);

  static constexpr int kTile = 256;
  struct Tile {
    std::vector<uint8_t> rgba;  // kTile x kTile, plain alpha 0..255
    bool used = false;          // has anything in it
    bool fresh = false;         // was drawn or emptied by the last draw()
  };
  int across() const { return across_; }
  int down() const { return down_; }
  std::vector<Tile>& tiles() { return tiles_; }

 private:
  struct Font;
  struct Glyph;
  std::vector<std::string> lines(const Mark& m, const Font& f, float size, float wrap, std::vector<float>* widths) const;
  void dot(int x, int y, uint32_t color, float alpha);
  void box(const Mark& m, float scale);
  void line(const Mark& m, float scale);
  void words(const Mark& m, float scale);
  void picture(const Mark& m, float scale);
  const Glyph& glyph(const Font& f, int code, float size);

  std::unique_ptr<Font> plain_, bold_;
  std::map<uint64_t, Glyph> glyphs_;
  std::vector<Tile> tiles_;
  int width_ = 0, height_ = 0, across_ = 0, down_ = 0;
};

}  // namespace omni::plugins
