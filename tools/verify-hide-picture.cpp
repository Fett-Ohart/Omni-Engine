// The modern path's hide picture (vendor/tyra/pc/src/pc_modern_hide.hpp):
// nothing that can be seen may be called hidden, and most of what can't be
// seen should be. Checked against rays through a random world of boxes.
//   g++ -std=c++20 -O2 -Ivendor/tyra/pc/src tools/verify-hide-picture.cpp -o /tmp/verify-hide && /tmp/verify-hide
#include <chrono>
#include <cstdio>
#include <random>

#include "pc_modern_hide.hpp"

using Tyra::Platform::Modern::HidePicture;

namespace {
struct Box {
  float c[3], h[3];
};
constexpr float kStill[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
// Whether the way from the eye (the origin) to p meets the box before p.
bool meets(const Box& b, const float p[3]) {
  float t0 = 0, t1 = 0.9999F;
  for (int k = 0; k < 3; k++) {
    if (std::fabs(p[k]) < 1e-9F) {
      if (std::fabs(b.c[k]) > b.h[k]) return false;
      continue;
    }
    float a = (b.c[k] - b.h[k]) / p[k], z = (b.c[k] + b.h[k]) / p[k];
    if (a > z) std::swap(a, z);
    t0 = std::max(t0, a), t1 = std::min(t1, z);
  }
  return t0 <= t1;
}
}  // namespace

int main() {
  std::mt19937 dice(7);
  const auto roll = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(dice); };
  // The eye at the origin looking along -z, 0.9 high, 16 to 9.
  const float y = 1 / std::tan(0.45F), x = y * 9 / 16;
  const float vp[16] = {x, 0, 0, 0, 0, y, 0, 0, 0, 0, 0, -1, 0, 0, 0.1F, 0};
  const std::vector<uint32_t> corners = {0, 1, 3, 0, 3, 2, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 3, 7, 1, 7, 5};
  HidePicture picture;
  int wrong = 0, slits = 0, said = 0, unseen = 0;
  for (int world = 0; world < 300; world++) {
    std::vector<Box> walls;
    for (int k = 0; k < 12; k++) {
      const float d = roll(4, 60);
      walls.push_back({{roll(-0.8F, 0.8F) * d, roll(-0.4F, 0.4F) * d, -d}, {roll(0.5F, 9), roll(0.5F, 9), roll(0.1F, 2)}});
      if (std::fabs(walls.back().c[0]) < walls.back().h[0] + 0.2F && std::fabs(walls.back().c[1]) < walls.back().h[1] + 0.2F && d < 3) walls.pop_back();
    }
    picture.begin(vp);
    for (const Box& b : walls) {
      std::vector<float> p;
      for (int k = 0; k < 8; k++)
        for (int e = 0; e < 3; e++) p.push_back(b.c[e] + (k >> e & 1 ? b.h[e] : -b.h[e]));
      picture.add(p, corners, kStill);
    }
    picture.finish();
    for (int k = 0; k < 200; k++) {
      const float d = roll(3, 120);
      const Box o{{roll(-0.75F, 0.75F) * d, roll(-0.42F, 0.42F) * d, -d}, {roll(0.1F, 2), roll(0.1F, 2), roll(0.1F, 2)}};
      const bool hidden = picture.hides(o.c, o.h, kStill);
      int seen = 0, asked = 0;
      float lo[2] = {1e9F, 1e9F}, hi[2] = {-1e9F, -1e9F};  // where on the picture, in its dots
      for (int e = 0; e < 6; e++)
        for (int i = 0; i <= 12; i++)
          for (int j = 0; j <= 12; j++) {
            const float side[2] = {static_cast<float>(i) / 6 - 1, static_cast<float>(j) / 6 - 1};
            float p[3];
            p[e / 2] = o.c[e / 2] + (e % 2 ? o.h[e / 2] : -o.h[e / 2]);
            p[(e / 2 + 1) % 3] = o.c[(e / 2 + 1) % 3] + side[0] * o.h[(e / 2 + 1) % 3];
            p[(e / 2 + 2) % 3] = o.c[(e / 2 + 2) % 3] + side[1] * o.h[(e / 2 + 2) % 3];
            if (p[2] > -0.1F || std::fabs(p[0] * x) > -p[2] || std::fabs(p[1] * y) > -p[2]) continue;
            asked++;
            if (std::any_of(walls.begin(), walls.end(), [&](const Box& b) { return meets(b, p); })) continue;
            seen++;
            const float at[2] = {p[0] * x / -p[2] * HidePicture::kW / 2, p[1] * y / -p[2] * HidePicture::kH / 2};
            for (int q = 0; q < 2; q++) lo[q] = std::min(lo[q], at[q]), hi[q] = std::max(hi[q], at[q]);
          }
      if (!asked) continue;
      said += hidden, unseen += !seen;
      // A gap between two walls thinner than one dot of the picture may be
      // missed: then only a sliver of the thing was in sight.
      if (hidden && seen) (std::min(hi[0] - lo[0], hi[1] - lo[1]) >= 1 ? wrong : slits)++;
    }
  }
  std::printf("called hidden %d of %d that can't be seen, through a hair-thin gap %d, wrong %d\n", said, unseen, slits, wrong);

  // The time for a landscape of 32 thousand triangles and ten thousand things.
  std::vector<float> land;
  std::vector<uint32_t> tri;
  const int n = 128;
  for (int j = 0; j <= n; j++)
    for (int i = 0; i <= n; i++) land.insert(land.end(), {(static_cast<float>(i) - 64) * 32, -12 + 9 * std::sin(static_cast<float>(i) * 0.7F) * std::cos(static_cast<float>(j) * 0.5F), (static_cast<float>(j) - 64) * 32});
  for (uint32_t j = 0; j < static_cast<uint32_t>(n); j++)
    for (uint32_t i = 0; i < static_cast<uint32_t>(n); i++) {
      const uint32_t a = j * (n + 1) + i, c = a + n + 1;
      tri.insert(tri.end(), {a, c, a + 1, a + 1, c, c + 1});
    }
  double best[2] = {1e9, 1e9};
  int behind = 0;
  for (int k = 0; k < 40; k++) {
    const auto t0 = std::chrono::steady_clock::now();
    picture.begin(vp), picture.add(land, tri, kStill), picture.finish();
    const auto t1 = std::chrono::steady_clock::now();
    behind = 0;
    for (int q = 0; q < 10000; q++) {
      const float c[3] = {static_cast<float>(q % 100) * 20 - 1000, -8, -static_cast<float>(q / 100) * 20 - 20}, h[3] = {2, 4, 2};
      behind += picture.hides(c, h, kStill);
    }
    const auto t2 = std::chrono::steady_clock::now();
    best[0] = std::min(best[0], std::chrono::duration<double, std::milli>(t1 - t0).count());
    best[1] = std::min(best[1], std::chrono::duration<double, std::milli>(t2 - t1).count());
  }
  std::printf("a landscape of %zu triangles: %.2f ms, asking for 10000 things: %.2f ms (%d hidden)\n", tri.size() / 3, best[0], best[1], behind);
  return wrong ? 1 : 0;
}
