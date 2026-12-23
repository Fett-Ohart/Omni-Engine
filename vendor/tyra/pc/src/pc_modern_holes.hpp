/*
# TyraX PC target - whether a picture has see-through dots.
# Licensed under Apache License 2.0
#
# What has none can be drawn into the depth alone, without looking at a picture
# at all, before anything is coloured (Scene::depthFirst). Being wrong is only
# allowed one way: "may have some" for a picture that has none costs a little
# time. No graphics calls: tools/verify-holes.cpp tests it without a window.
*/
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace Tyra {
namespace Platform {
namespace Modern {

// The mesh shader leaves out a dot under 0.4; this is a little above.
constexpr int kHoleUnder = 110;

inline bool holesIn(const unsigned char* rgba, size_t dots) {
  // A stretch at a time without asking in between: many times as fast.
  for (size_t from = 0; from < dots; from += 1024) {
    unsigned holes = 0;
    for (size_t k = from; k < std::min(from + 1024, dots); k++) holes += rgba[k * 4 + 3] < kHoleUnder;
    if (holes) return true;
  }
  return false;
}

// Bits of a 16-byte block, the lowest first.
inline int blockBits(const unsigned char* b, int from, int many) {
  int v = 0;
  for (int k = 0; k < many; k++) v |= ((b[(from + k) >> 3] >> ((from + k) & 7)) & 1) << k;
  return v;
}
// The lowest alpha a block's end colours allow, 0..255.
inline int lowestBC7(const unsigned char* b) {
  int mode = 0;
  while (mode < 8 && !((b[0] >> mode) & 1)) mode++;
  if (mode < 4) return 255;  // these have no alpha
  const auto low = [&](int from, int step, int count, int bits) {
    int v = 1 << 30;
    for (int k = 0; k < count; k++) v = std::min(v, blockBits(b, from + k * step, bits));
    return v * 255 / ((1 << bits) - 1);
  };
  if (mode == 4 || mode == 5) {
    // Alpha may have changed places with a colour.
    const int turned = blockBits(b, mode + 1, 2), color = mode == 4 ? 5 : 7;
    return turned ? low(8 + (turned - 1) * 2 * color, color, 2, color) : mode == 4 ? low(38, 6, 2, 6) : low(50, 8, 2, 8);
  }
  if (mode == 6) return low(49, 7, 2, 7);
  if (mode == 7) return low(74, 5, 4, 5);
  return 0;
}
// how: 1, 3 or 7. Asks the full size only: the smaller ones are made from it.
inline bool holesInPacked(const unsigned char* blocks, size_t many, int how) {
  for (size_t k = 0; k < many; k++) {
    const unsigned char* b = blocks + k * (how == 1 ? 8 : 16);
    if (how == 7) {
      if (lowestBC7(b) < kHoleUnder) return true;
    } else if (how == 3) {
      // With the first not above the second, a dot may be plain 0.
      if (std::min(b[0], b[1]) < kHoleUnder) return true;
      if (b[0] <= b[1])
        for (int d = 0; d < 16; d++)
          if (blockBits(b, 16 + d * 3, 3) == 6) return true;
    } else if ((b[0] | b[1] << 8) <= (b[2] | b[3] << 8)) {
      for (int d = 0; d < 16; d++)
        if (((b[4 + d / 4] >> (d % 4 * 2)) & 3) == 3) return true;
    }
  }
  return false;
}

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
