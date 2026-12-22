/*
# TyraX PC target - which lamp shines where, for the modern draw path.
# Licensed under Apache License 2.0
#
# The world round the eye is cut into squares, and each square has a list of the
# lamps that reach it. A dot in the picture asks its own square only, so a town
# may have as many lamps as it likes: what costs is how many overlap in one
# spot. No graphics calls: tools/verify-lamp-map.cpp tests it without a window.
*/
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Tyra {
namespace Platform {
namespace Modern {

struct LampMap {
  // The same numbers stand in shaders/modern_common.glsl.
  static constexpr int kSide = 64;
  static constexpr float kSquare = 8.0F;

  std::vector<float> all;     // x, y, z, reach, red, green, blue, 0
  std::vector<uint32_t> map;  // for each square where its list starts and how long it is; the lists
  float x = 0, z = 0;         // the corner of the first square

  // lamps: x, y, z, reach each; colours: three each, or none for candlelight.
  void make(const std::vector<float>& lamps, const std::vector<float>& colours, const float eye[3], bool on) {
    all.clear(), spans.clear();
    map.assign(kSide * kSide * 2, 0);
    x = (std::floor(eye[0] / kSquare) - kSide / 2) * kSquare, z = (std::floor(eye[2] / kSquare) - kSide / 2) * kSquare;
    if (!on) return;
    for (size_t k = 0; (k + 1) * 4 <= lamps.size(); k++) {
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
    // Count first, then deal them out.
    each([&](int square, uint32_t) { map[square * 2 + 1]++; });
    uint32_t at = kSide * kSide * 2;
    for (int q = 0; q < kSide * kSide; q++) map[q * 2] = at, at += map[q * 2 + 1], map[q * 2 + 1] = 0;
    map.resize(at);
    each([&](int square, uint32_t lamp) { map[map[square * 2] + map[square * 2 + 1]++] = lamp; });
  }

 private:
  struct Span {
    int x0, x1, z0, z1;
  };
  std::vector<Span> spans;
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
