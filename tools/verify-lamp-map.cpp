// Checks vendor/tyra/pc/src/pc_modern_lamps.hpp without a window:
//   g++ -std=c++20 -Wall -Wextra -O2 -o /tmp/lamps tools/verify-lamp-map.cpp && /tmp/lamps
// For thousands of spots: the square's list must hold every lamp that reaches it.
#include "../vendor/tyra/pc/src/pc_modern_lamps.hpp"

#include <cstdio>
#include <random>

int main() {
  using Tyra::Platform::Modern::LampMap;
  std::mt19937 roll(7);
  int wrong = 0;
  long asked = 0, listed = 0;
  for (int count : {0, 1, 8, 300, 5000}) {
    const float eye[3] = {roll() % 4000 - 2000.0F, 3, roll() % 4000 - 2000.0F};
    std::uniform_real_distribution<float> off(-300, 300), reach(-1, 30), in(-247, 247);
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
      const uint32_t from = m.map[(b * LampMap::kSide + a) * 2], many = m.map[(b * LampMap::kSide + a) * 2 + 1];
      int found = 0, real = 0;
      for (uint32_t k = 0; k < many; k++) {
        const float* l = &m.all[m.map[from + k] * 8];
        found += std::hypot(l[0] - x, l[2] - z) < l[3];
      }
      for (size_t k = 0; k < lamps.size(); k += 4) real += std::hypot(lamps[k] - x, lamps[k + 2] - z) < lamps[k + 3];
      if (found != real) wrong++, std::printf("count %d: %d of %d at %.1f %.1f, many %u\n", count, found, real, x - m.x, z - m.z, many);
      asked += real, listed += many;
    }
    LampMap off_;
    off_.make(lamps, {}, eye, false);
    if (!off_.all.empty()) wrong++;
  }
  std::printf("%ld lamps found, %ld asked, wrong %d\n", asked, listed, wrong);
  return wrong ? 1 : 0;
}
