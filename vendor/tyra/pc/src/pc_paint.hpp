#pragma once

// Pictures painted at the start, stroke by stroke: turf, rock and earth for
// the land (docs/pc-style.md). Each repeats without a seam and is grey on
// average, so that the land's own colour, which changes from place to place,
// goes over it: colour * picture * 2.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Tyra::Platform::Modern::Painted {

constexpr int kSide = 512;

struct Sheet {
  std::vector<float> c = std::vector<float>(static_cast<size_t>(kSide) * kSide * 3, 0.5F);
  float* at(int x, int y) {
    const auto wrap = [](int v) { return static_cast<size_t>((v % kSide + kSide) % kSide); };
    return &c[(wrap(y) * kSide + wrap(x)) * 3];
  }
  std::vector<unsigned char> finish() {
    double mean[3] = {0, 0, 0};
    for (size_t k = 0; k < c.size(); k++) mean[k % 3] += c[k];
    std::vector<unsigned char> out;
    out.reserve(static_cast<size_t>(kSide) * kSide * 4);
    for (size_t k = 0; k < c.size(); k++) {
      const double even = c[k] * 0.5 * static_cast<double>(kSide) * kSide / std::max(mean[k % 3], 1e-3);
      out.push_back(static_cast<unsigned char>(std::clamp(even * 255, 0.0, 255.0)));
      if (k % 3 == 2) out.push_back(255);
    }
    return out;
  }
};

struct Dice {
  uint32_t s;
  float operator()(float lo = 0, float hi = 1) {
    s = s * 1664525U + 1013904223U;
    uint32_t v = s ^ (s >> 15);
    v *= 0x2c1b3c6dU, v ^= v >> 12;
    return lo + (hi - lo) * static_cast<float>(v & 0xFFFFFF) / 16777216.0F;
  }
};

// Smooth noise with `n` lumps a side, repeating with the picture.
inline float lumps(float u, float v, int n, uint32_t seed) {
  const auto at = [&](int x, int y) {
    x = (x % n + n) % n, y = (y % n + n) % n;
    Dice d{static_cast<uint32_t>(x) * 73856093U ^ static_cast<uint32_t>(y) * 19349663U ^ seed * 83492791U};
    d();
    return d();
  };
  const float x = u * static_cast<float>(n), y = v * static_cast<float>(n);
  const int i = static_cast<int>(std::floor(x)), j = static_cast<int>(std::floor(y));
  float a = x - static_cast<float>(i), b = y - static_cast<float>(j);
  a = a * a * (3 - 2 * a), b = b * b * (3 - 2 * b);
  return (at(i, j) * (1 - a) + at(i + 1, j) * a) * (1 - b) + (at(i, j + 1) * (1 - a) + at(i + 1, j + 1) * a) * b;
}
inline float cloudy(float u, float v, int n, uint32_t seed) {
  return 0.5F * lumps(u, v, n, seed) + 0.27F * lumps(u, v, n * 2, seed + 1) + 0.15F * lumps(u, v, n * 4, seed + 2) + 0.08F * lumps(u, v, n * 8, seed + 3);
}

// Two metres of short grass, seen from above.
inline std::vector<unsigned char> turf() {
  Sheet s;
  for (float& f : s.c) f = 0.30F;
  Dice d{77};
  constexpr int kStrokes = 9000;
  for (int k = 0; k < kStrokes; k++) {
    float x = d(0, kSide), y = d(0, kSide);
    const float patch = lumps(x / kSide, y / kSide, 5, 3);
    float way = patch * 9 + d(-1.1F, 1.1F);
    const float bend = d(-0.045F, 0.045F), late = static_cast<float>(k) / kStrokes;
    const float light = (0.62F + 0.38F * late) * d(0.82F, 1.12F) * (0.86F + 0.28F * patch), warm = d(-0.07F, 0.09F);
    const int len = static_cast<int>(d(16, 44));
    for (int t = 0; t < len; t++) {
      const float p = static_cast<float>(t) / static_cast<float>(len), wide = 2.3F * (1 - p * p) + 0.4F;
      const float v = light * (0.42F + 0.62F * p);
      for (int q = -2; q <= 2; q++) {
        const auto off = static_cast<float>(q);
        const float cover = std::clamp(wide - std::fabs(off), 0.0F, 1.0F);
        if (cover <= 0) continue;
        float* c = s.at(static_cast<int>(x - std::sin(way) * off), static_cast<int>(y + std::cos(way) * off));
        // One side of a blade catches more light than the other.
        const float side = v * (1 + 0.07F * off), to[3] = {side * (1 + warm), side, side * (1 - warm * 1.5F)};
        for (int e = 0; e < 3; e++) c[e] += (to[e] - c[e]) * cover;
      }
      x += std::cos(way), y += std::sin(way), way += bend;
    }
  }
  return s.finish();
}

// Four metres of broken rock: plates in rough layers, dark between them and
// light along their upper edges. The picture's down is down on a cliff.
inline std::vector<unsigned char> rock() {
  Sheet s;
  constexpr int kAcross = 7, kDown = 13;
  std::vector<float> h(static_cast<size_t>(kSide) * kSide), tone(h.size());
  for (int y = 0; y < kSide; y++)
    for (int x = 0; x < kSide; x++) {
      const float u = static_cast<float>(x) / kSide, v = static_cast<float>(y) / kSide;
      const float px = (u + 0.05F * (cloudy(u, v, 4, 21) - 0.5F)) * kAcross, py = (v + 0.07F * (cloudy(u, v, 4, 31) - 0.5F)) * kDown;
      float one = 9, two = 9, mine = 0;
      for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) {
          const int cx = static_cast<int>(std::floor(px)) + i, cy = static_cast<int>(std::floor(py)) + j;
          const int wx = (cx % kAcross + kAcross) % kAcross, wy = (cy % kDown + kDown) % kDown;
          Dice d{static_cast<uint32_t>(wx * 7919 + wy * 104729 + 5)};
          d();
          const float dx = px - static_cast<float>(cx) - d(0.1F, 0.9F), dy = py - static_cast<float>(cy) - d(0.1F, 0.9F), far = std::sqrt(dx * dx + dy * dy);
          if (far < one) two = one, one = far, mine = d();
          else two = std::min(two, far);
        }
      const auto k = static_cast<size_t>(y * kSide + x);
      const float gap = std::clamp((two - one) * 4.5F, 0.0F, 1.0F);
      h[k] = gap * (0.7F + 0.6F * mine) + 0.55F * cloudy(u, v, 9, 41);
      tone[k] = 0.80F + 0.40F * mine + 0.22F * (cloudy(u, v, 3, 51) - 0.5F);
    }
  const auto high = [&](int x, int y) { return h[static_cast<size_t>(((y + kSide) % kSide) * kSide + (x + kSide) % kSide)]; };
  for (int y = 0; y < kSide; y++)
    for (int x = 0; x < kSide; x++) {
      const float up = high(x, y + 2) - high(x, y - 2), side = high(x + 2, y) - high(x - 2, y);
      const float lit = std::clamp(up * 0.9F + side * 0.35F, -0.45F, 0.45F), deep = std::clamp(high(x, y) * 1.3F, 0.0F, 1.0F);
      const float v = tone[static_cast<size_t>(y * kSide + x)] * (0.50F + 0.28F * deep + lit * 0.55F);
      float* c = s.at(x, y);
      c[0] = v * 1.02F, c[1] = v, c[2] = v * (1.0F + 0.10F * (0.5F - deep));  // cool in the cracks
    }
  return s.finish();
}

// Two metres of trodden earth with pebbles.
inline std::vector<unsigned char> earth() {
  Sheet s;
  for (int y = 0; y < kSide; y++)
    for (int x = 0; x < kSide; x++) {
      const float u = static_cast<float>(x) / kSide, v = static_cast<float>(y) / kSide;
      const float n = 0.62F + 0.40F * (cloudy(u, v, 4, 61) - 0.5F) + 0.26F * (cloudy(u, v, 24, 71) - 0.5F);
      float* c = s.at(x, y);
      c[0] = n * 1.03F, c[1] = n, c[2] = n * 0.96F;
    }
  Dice d{91};
  for (int k = 0; k < 420; k++) {
    const float x = d(0, kSide), y = d(0, kSide), r = k < 40 ? d(9, 17) : d(2, 7), flat = d(0.55F, 0.95F), turn = d(0, 3.1F), tone = d(0.62F, 0.95F);
    const float cs = std::cos(turn), sn = std::sin(turn);
    const int reach = static_cast<int>(r) + 3;
    for (int j = -reach; j <= reach; j++)
      for (int i = -reach; i <= reach; i++) {
        const float a = (static_cast<float>(i) * cs + static_cast<float>(j) * sn) / r, b = (-static_cast<float>(i) * sn + static_cast<float>(j) * cs) / (r * flat);
        const float far = std::sqrt(a * a + b * b);
        float* c = s.at(static_cast<int>(x) + i, static_cast<int>(y) + j);
        if (far < 1) {
          const float v = tone * (0.86F - 0.24F * (static_cast<float>(i) + static_cast<float>(j)) / r * 0.7F);
          const float cover = std::clamp((1 - far) * r * 0.6F, 0.0F, 1.0F);
          for (int e = 0; e < 3; e++) c[e] += (v - c[e]) * cover;
        } else if (far < 1.25F && i + j > 0) {  // its shade
          for (int e = 0; e < 3; e++) c[e] *= 0.94F;
        }
      }
  }
  return s.finish();
}

}  // namespace Tyra::Platform::Modern::Painted
