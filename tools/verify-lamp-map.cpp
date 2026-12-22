// Checks vendor/tyra/pc/src/pc_modern_lamps.hpp without a window:
//   g++ -std=c++20 -Wall -Wextra -O2 -o /tmp/lamps tools/verify-lamp-map.cpp && /tmp/lamps
// For thousands of spots: the square's list must hold every lamp that reaches it,
// and in a crowded square the block of 2 m must.
#include "../vendor/tyra/pc/src/pc_modern_lamps.hpp"

#include <cstdio>
#include <random>

int main() {
  using Tyra::Platform::Modern::LampMap;
  std::mt19937 roll(7);
  int wrong = 0;
  long asked = 0, listed = 0, cut = 0;
  for (int count : {0, 1, 8, 300, 5000}) {
    const float eye[3] = {roll() % 4000 - 2000.0F, 3, roll() % 4000 - 2000.0F};
    std::uniform_real_distribution<float> off(-300, 300), reach(-1, 30), in(-247, 247), high(-40, 40);
    std::vector<float> lamps;
    for (int k = 0; k < count; k++) lamps.insert(lamps.end(), {eye[0] + off(roll), off(roll) * 0.1F, eye[2] + off(roll), k % 50 ? reach(roll) : 700.0F});
    LampMap m;
    m.make(lamps, {}, eye, true);
    for (int t = 0; t < 3000; t++) {
      const float x = eye[0] + in(roll), z = eye[2] + in(roll);
      const int a = static_cast<int>(std::floor((x - m.x) / LampMap::kSquare)), b = static_cast<int>(std::floor((z - m.z) / LampMap::kSquare));
      if (a < 0 || b < 0 || a >= LampMap::kSide || b >= LampMap::kSide) {
        wrong++;
        continue;
      }
      uint32_t from = m.map[(b * LampMap::kSide + a) * 2], many = m.map[(b * LampMap::kSide + a) * 2 + 1];
      int found = 0, real = 0;
      const float y = high(roll);
      const bool crowded = many & LampMap::kCrowded;
      if (crowded) {  // as shaders/modern_common.glsl does it
        float low;
        std::memcpy(&low, &m.map[from], 4);
        const auto part = [](float in) { return std::clamp(static_cast<int>(in * 0.5F), 0, 3); };
        const uint32_t here = from + 1 + static_cast<uint32_t>(part(y - low) * 16 + part(z - m.z - static_cast<float>(b) * 8) * 4 + part(x - m.x - static_cast<float>(a) * 8)) * 2;
        from = m.map[here], many = m.map[here + 1], cut++;
      }
      for (uint32_t k = 0; k < many; k++) {
        const float* l = &m.all[m.map[from + k] * 8];
        found += std::hypot(l[0] - x, crowded ? l[1] - y : 0.0F, l[2] - z) < l[3];
      }
      for (size_t k = 0; k < lamps.size(); k += 4) real += std::hypot(lamps[k] - x, crowded ? lamps[k + 1] - y : 0.0F, lamps[k + 2] - z) < lamps[k + 3];
      if (found != real) wrong++, std::printf("count %d: %d of %d at %.1f %.1f, many %u\n", count, found, real, x - m.x, z - m.z, many);
      asked += real, listed += many;
    }
    // Again in the same place: the same lists. Switched off: none, and back again.
    const std::vector<uint32_t> first = m.map;
    m.make(lamps, {}, eye, true);
    if (m.map != first) wrong++;
    m.make(lamps, {}, eye, false);
    for (int q = 0; q < LampMap::kSide * LampMap::kSide; q++) wrong += m.map[q * 2 + 1] != 0;
    if (!m.all.empty()) wrong++;
    m.make(lamps, {}, eye, true);
    if (m.map != first) wrong++;
  }
  std::printf("%ld lamps found, %ld asked, %ld times in a crowded square, wrong %d\n", asked, listed, cut, wrong);
  return wrong ? 1 : 0;
}
