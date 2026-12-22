/*
# TyraX PC target - which lamp shines where, for the modern draw path.
# Licensed under Apache License 2.0
#
# The world round the eye is cut into squares, and each square has a list of the
# lamps that reach it. A dot in the picture asks its own square only, so a town
# may have as many lamps as it likes: what costs is how many overlap in one
# spot. Where a square's list is long (a lit street, a tavern), the square is cut
again, into blocks of 2 m with a list each. No graphics calls:
tools/verify-lamp-map.cpp tests it without a window.
*/
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace Tyra {
namespace Platform {
namespace Modern {

struct LampMap {
  // The same numbers stand in shaders/modern_common.glsl.
  static constexpr int kSide = 64;
  static constexpr float kSquare = 8.0F;
  static constexpr int kParts = 4;             // a crowded square: 4 x 4 x 4 blocks
  static constexpr float kPart = kSquare / kParts;
  static constexpr uint32_t kCrowded = 1U << 31;  // in a square's length: where it starts there is
                                                  // the lowest block's bottom, then the blocks
  static constexpr uint32_t kFew = 6;             // lists up to this long stay whole

  std::vector<float> all;     // x, y, z, reach, red, green, blue, 0
  std::vector<uint32_t> map;  // for each square where its list starts and how long it is; the lists
  float x = 0, z = 0;         // the corner of the first square

  // lamps: x, y, z, reach each; colours: three each, or none for candlelight.
  void make(const std::vector<float>& lamps, const std::vector<float>& colours, const float eye[3], bool on) {
    all.clear(), spans.clear();
    const float ox = x, oz = z;
    x = (std::floor(eye[0] / kSquare) - kSide / 2) * kSquare, z = (std::floor(eye[2] / kSquare) - kSide / 2) * kSquare;
    for (size_t k = 0; on && (k + 1) * 4 <= lamps.size(); k++) {
      const float* l = &lamps[k * 4];
      if (!(l[3] > 0)) continue;
      const auto square = [](float at) { return static_cast<int>(std::floor(std::clamp(at / kSquare, -1.0F, kSide + 1.0F))); };
      const Span s{std::max(square(l[0] - l[3] - x), 0), std::min(square(l[0] + l[3] - x), kSide - 1),
                   std::max(square(l[2] - l[3] - z), 0), std::min(square(l[2] + l[3] - z), kSide - 1)};
      if (s.x0 > s.x1 || s.z0 > s.z1) continue;
      spans.push_back(s);
      all.insert(all.end(), l, l + 4);
      if ((k + 1) * 3 <= colours.size()) all.insert(all.end(), &colours[k * 3], &colours[k * 3] + 3);
      else all.insert(all.end(), {2.6F, 1.45F, 0.60F});
      all.push_back(0);
    }
    // Lamps that stand still keep their lists; only colours change then.
    where.clear();
    for (size_t k = 0; k < all.size(); k += 8) where.insert(where.end(), &all[k], &all[k] + 4);
    if (!map.empty() && ox == x && oz == z && where == before) return;
    before = where;
    map.assign(kSide * kSide * 2, 0);
    // Count first, then deal them out.
    each([&](int square, uint32_t) { map[square * 2 + 1]++; });
    uint32_t at = kSide * kSide * 2;
    for (int q = 0; q < kSide * kSide; q++) map[q * 2] = at, at += map[q * 2 + 1], map[q * 2 + 1] = 0;
    map.resize(at);
    each([&](int square, uint32_t lamp) { map[map[square * 2] + map[square * 2 + 1]++] = lamp; });
    for (int q = 0; q < kSide * kSide; q++)
      if (map[q * 2 + 1] > kFew) cut(q);
  }

 private:
  struct Span {
    int x0, x1, z0, z1;
  };
  std::vector<Span> spans;
  std::vector<float> where, before;

  // One crowded square into blocks. The lowest and highest go on for ever, so
  // the blocks lie where the lamps hang.
  void cut(int q) {
    const uint32_t from = map[q * 2], many = map[q * 2 + 1], at = static_cast<uint32_t>(map.size());
    float low = all[map[from] * 8 + 1];
    for (uint32_t k = 1; k < many; k++) low = std::min(low, all[map[from + k] * 8 + 1]);
    low -= 1.5F * kPart;
    map.resize(at + 1 + kParts * kParts * kParts * 2);
    std::memcpy(&map[at], &low, 4);
    const float sx = x + static_cast<float>(q % kSide) * kSquare, sz = z + static_cast<float>(q / kSide) * kSquare;
    for (int p = 0; p < kParts * kParts * kParts; p++) {
      const int h = p / (kParts * kParts);
      // A hair wider than it is: a dot on the edge may be counted to either side.
      constexpr float kHair = 0.02F;
      const float x0 = sx + static_cast<float>(p % kParts) * kPart - kHair, z0 = sz + static_cast<float>(p / kParts % kParts) * kPart - kHair;
      const float y0 = h == 0 ? -1e9F : low + static_cast<float>(h) * kPart - kHair, y1 = h == kParts - 1 ? 1e9F : low + static_cast<float>(h + 1) * kPart + kHair;
      const uint32_t start = static_cast<uint32_t>(map.size());
      for (uint32_t k = 0; k < many; k++) {
        const uint32_t lamp = map[from + k];
        const float* l = &all[lamp * 8];
        const float dx = l[0] - std::clamp(l[0], x0, x0 + kPart + 2 * kHair), dy = l[1] - std::clamp(l[1], y0, y1), dz = l[2] - std::clamp(l[2], z0, z0 + kPart + 2 * kHair);
        if (dx * dx + dy * dy + dz * dz < l[3] * l[3]) map.push_back(lamp);
      }
      map[at + 1 + p * 2] = start, map[at + 2 + p * 2] = static_cast<uint32_t>(map.size()) - start;
    }
    map[q * 2] = at, map[q * 2 + 1] = many | kCrowded;
  }
  template <class F>
  void each(F f) const {
    for (size_t k = 0; k < spans.size(); k++) {
      const float lx = all[k * 8] - x, lz = all[k * 8 + 2] - z, reach = all[k * 8 + 3];
      for (int b = spans[k].z0; b <= spans[k].z1; b++)
        for (int a = spans[k].x0; a <= spans[k].x1; a++) {
          // The square's nearest point: corners the light doesn't touch are left out.
          const float dx = lx - std::clamp(lx, a * kSquare, (a + 1) * kSquare), dz = lz - std::clamp(lz, b * kSquare, (b + 1) * kSquare);
          if (dx * dx + dz * dz < reach * reach) f(b * kSide + a, static_cast<uint32_t>(k));
        }
    }
  }
};

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
