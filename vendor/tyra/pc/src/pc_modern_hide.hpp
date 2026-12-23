/*
# TyraX PC target - what hides behind hills and walls, for the modern draw path.
# Licensed under Apache License 2.0
#
# A small depth picture drawn by the processor from simple stand-ins (a hill as
# a few large triangles, a house as a box), before anything goes to the
# graphics card. What is wholly behind it is left out of the main view. It is
# this very frame's picture, so nothing shows up a frame late, and it can only
# err towards drawing too much as long as a stand-in stays inside the thing it
# stands for. No graphics calls: tools/verify-hide-picture.cpp
# tests it without a window. A gap between two stand-ins thinner than one dot of
# it (five or so on the screen) may be missed.
*/
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Tyra {
namespace Platform {
namespace Modern {

class HidePicture {
 public:
#if defined(TYRA_PS3) || defined(TYRA_XBOX360)
  // Smaller there, and asked from the next level on: an SPU has room for that.
  static constexpr int kW = 160, kH = 90;
  static constexpr size_t kFirst = 1;
#else
  static constexpr int kW = 256, kH = 144;
  static constexpr size_t kFirst = 0;
#endif

  // viewProj is column-major; w of a point is how far in front it lies.
  void begin(const float viewProj[16]) {
    for (int k = 0; k < 16; k++) m[k] = viewProj[k];
    if (levels.empty())
      for (int w = kW, h = kH;; w = (w + 1) / 2, h = (h + 1) / 2) {
        levels.push_back({w, h, std::vector<float>(static_cast<size_t>(w) * h)});
        if (w == 1 && h == 1) break;
      }
    std::fill(levels[0].near.begin(), levels[0].near.end(), 0.0F);
    triangles = 0;
  }

  // rows: the top three rows of the model matrix, as in Instance.
  template <class Points, class Corners>
  void add(const Points& points, const Corners& corners, const float rows[12]) {
    moved.resize(points.size() / 3);
    for (size_t k = 0; k < moved.size(); k++) moved[k] = project(rows, &points[k * 3]);
    for (size_t k = 0; k + 2 < corners.size(); k += 3) triangle(moved[corners[k]], moved[corners[k + 1]], moved[corners[k + 2]]);
  }

  // What another one drew of the same view.
  void join(const HidePicture& o) {
    std::vector<float>& mine = levels[0].near;
    const std::vector<float>& its = o.levels[0].near;
    for (size_t k = 0; k < mine.size(); k++) mine[k] = std::max(mine[k], its[k]);
    triangles += o.triangles;
  }

  // After the last add(): each level keeps the furthest of the four below it.
  void finish() {
    for (size_t l = 1; l < levels.size(); l++) {
      const Level& a = levels[l - 1];
      Level& b = levels[l];
      for (int y = 0; y < b.h; y++) {
        const float* r0 = &a.near[static_cast<size_t>(y * 2) * a.w];
        const float* r1 = &a.near[static_cast<size_t>(std::min(y * 2 + 1, a.h - 1)) * a.w];
        for (int x = 0; x < b.w; x++) {
          const int p = x * 2, q = std::min(p + 1, a.w - 1);
          b.near[static_cast<size_t>(y) * b.w + x] = std::min(std::min(r0[p], r0[q]), std::min(r1[p], r1[q]));
        }
      }
    }
  }

  // Whether a box (its middle, half its size) is wholly behind the picture.
  bool hides(const float centre[3], const float half[3], const float rows[12]) const {
    float x0 = 1e30F, x1 = -1e30F, y0 = 1e30F, y1 = -1e30F, close = 1e30F;
#ifdef __ALTIVEC__  // the consoles' processors: all eight corners at once
    if (!corners(centre, half, rows, x0, x1, y0, y1, close)) return false;
#else
    for (int k = 0; k < 8; k++) {
      const float at[3] = {centre[0] + (k & 1 ? half[0] : -half[0]), centre[1] + (k & 2 ? half[1] : -half[1]), centre[2] + (k & 4 ? half[2] : -half[2])};
      const Point p = project(rows, at);
      if (p.w < kNear) return false;
      const float x = p.x / p.w, y = p.y / p.w;
      x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y), close = std::min(close, p.w);
    }
#endif
    if (x1 <= 0 || y1 <= 0 || x0 >= kW || y0 >= kH) return false;  // beside the view: not ours to say
    // One dot more on every side: the picture only knows the middle of a dot.
    int l = std::max(static_cast<int>(std::floor(x0 - 1)), 0), r = std::min(static_cast<int>(std::floor(std::min(x1, 1e6F) + 1)), kW - 1);
    int t = std::max(static_cast<int>(std::floor(y0 - 1)), 0), b = std::min(static_cast<int>(std::floor(std::min(y1, 1e6F) + 1)), kH - 1);
    size_t level = 0;
    while (level + 1 < levels.size() && (level < kFirst || r - l > 3 || b - t > 3)) l >>= 1, r >>= 1, t >>= 1, b >>= 1, level++;
    const float mine = 1.002F / close;
    const Level& a = levels[level];
    for (int y = t; y <= b; y++)
      for (int x = l; x <= r; x++)
        if (a.near[static_cast<size_t>(y) * a.w + x] <= mine) return false;
    return true;
  }

  float at(int x, int y) const { return levels[0].near[static_cast<size_t>(y) * kW + x]; }  // 1 / distance, 0 = open
  float* level(size_t l) { return levels[l].near.data(); }  // for whoever has drawn it elsewhere
  size_t triangles = 0;  // drawn into this picture

 private:
  static constexpr float kNear = 0.1F;
  struct Point {
    float x, y, w;  // x and y still to be divided by w, then in dots
  };
  struct Level {
    int w, h;
    std::vector<float> near;
  };

  Point project(const float r[12], const float p[3]) const {
    const float x = r[0] * p[0] + r[1] * p[1] + r[2] * p[2] + r[3], y = r[4] * p[0] + r[5] * p[1] + r[6] * p[2] + r[7],
                z = r[8] * p[0] + r[9] * p[1] + r[10] * p[2] + r[11];
    const float cx = m[0] * x + m[4] * y + m[8] * z + m[12], cy = m[1] * x + m[5] * y + m[9] * z + m[13], cw = m[3] * x + m[7] * y + m[11] * z + m[15];
    return {(cx + cw) * 0.5F * kW, (cw - cy) * 0.5F * kH, cw};
  }

#ifdef __ALTIVEC__
  typedef float Four __attribute__((vector_size(16)));
  static Four all(float v) { return Four{v, v, v, v}; }
  // False: not all of it is in front.
  bool corners(const float centre[3], const float half[3], const float r[12], float& x0, float& x1, float& y0, float& y1, float& close) const {
    // The thing's own matrix and the view's in one, column by column: x, y, -, w.
    const auto column = [this](int k) { return Four{m[k * 4], m[k * 4 + 1], 0, m[k * 4 + 3]}; };
    const Four mx = column(0), my = column(1), mz = column(2);
    const auto way = [&](int k) { return mx * all(r[k]) + my * all(r[4 + k]) + mz * all(r[8 + k]); };
    const Four wx = way(0), wy = way(1), wz = way(2);
    const Four c = wx * all(centre[0]) + wy * all(centre[1]) + wz * all(centre[2]) + way(3) + column(3);
    const Four a = wx * all(half[0]), b = wy * all(half[1]), d = wz * all(half[2]);
    const Four lo = c - a, hi = c + a, bd = b + d, be = b - d;
    const Four p[8] = {lo - bd, hi - bd, lo - be, hi - be, lo + be, hi + be, lo + bd, hi + bd};
    Four least = all(1e30F), most = all(-1e30F), front = all(1e30F);
    typedef int Picks __attribute__((vector_size(16)));
    for (int k = 0; k < 8; k++) {
      const Four w = __builtin_shuffle(p[k], Picks{3, 3, 3, 3}), first = __builtin_altivec_vrefp(w);
      const Four at = p[k] * (first * (all(2) - w * first));
      least = __builtin_altivec_vminfp(least, at), most = __builtin_altivec_vmaxfp(most, at), front = __builtin_altivec_vminfp(front, w);
    }
    alignas(16) float l[4], h[4], f[4];
    *reinterpret_cast<Four*>(l) = least, *reinterpret_cast<Four*>(h) = most, *reinterpret_cast<Four*>(f) = front;
    if (!(f[0] >= kNear)) return false;
    x0 = (l[0] + 1) * 0.5F * kW, x1 = (h[0] + 1) * 0.5F * kW, y0 = (1 - h[1]) * 0.5F * kH, y1 = (1 - l[1]) * 0.5F * kH, close = f[0];
    return true;
  }
#endif

  void triangle(const Point& a, const Point& b, const Point& c) {
    if (a.w < kNear && b.w < kNear && c.w < kNear) return;
    if (a.w >= kNear && b.w >= kNear && c.w >= kNear) return flat(a, b, c);
    // Partly behind the eye: cut off there.
    const Point in[3] = {a, b, c};
    Point out[4];
    int n = 0;
    for (int k = 0; k < 3; k++) {
      const Point &p = in[k], &q = in[(k + 1) % 3];
      if (p.w >= kNear) out[n++] = p;
      if ((p.w >= kNear) != (q.w >= kNear)) {
        const float t = (kNear - p.w) / (q.w - p.w);
        out[n++] = {p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, kNear};
      }
    }
    for (int k = 2; k < n; k++) flat(out[0], out[k - 1], out[k]);
  }

  void flat(const Point& a, const Point& b, const Point& c) {
    const double x[3] = {double(a.x) / a.w, double(b.x) / b.w, double(c.x) / c.w}, y[3] = {double(a.y) / a.w, double(b.y) / b.w, double(c.y) / c.w};
    const double z[3] = {1.0 / a.w, 1.0 / b.w, 1.0 / c.w};
    const double top = std::min({y[0], y[1], y[2]}), low = std::max({y[0], y[1], y[2]});
    if (low <= 0 || top >= kH || std::max({x[0], x[1], x[2]}) <= 0 || std::min({x[0], x[1], x[2]}) >= kW) return;
    const double area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
    if (std::fabs(area) < 1e-9) return;
    triangles++;
    // 1 / distance runs evenly over the picture.
    const double gx = ((z[1] - z[0]) * (y[2] - y[0]) - (z[2] - z[0]) * (y[1] - y[0])) / area;
    const double gy = ((x[1] - x[0]) * (z[2] - z[0]) - (x[2] - x[0]) * (z[1] - z[0])) / area;
    const int from = static_cast<int>(std::ceil(std::max(top, 0.0) - 0.5)), to = static_cast<int>(std::floor(std::min(low, double(kH)) - 0.5));
    for (int row = std::max(from, 0); row <= std::min(to, kH - 1); row++) {
      const double at = row + 0.5;
      double l = 1e30, r = -1e30;
      for (int k = 0; k < 3; k++) {
        // Both triangles at an edge walk it the same way round: no seam.
        int p = k, q = (k + 1) % 3;
        if (y[p] > y[q] || (y[p] == y[q] && x[p] > x[q])) std::swap(p, q);
        if (at < y[p] || at > y[q] || y[p] == y[q]) continue;
        const double cut = x[p] + (x[q] - x[p]) * ((at - y[p]) / (y[q] - y[p]));
        l = std::min(l, cut), r = std::max(r, cut);
      }
      if (l > r || r < 0.5 || l > kW - 0.5) continue;
      const int first = std::max(static_cast<int>(std::ceil(l - 0.5 - 1e-6)), 0), last = std::min(static_cast<int>(std::floor(r - 0.5 + 1e-6)), kW - 1);
      float* line = &levels[0].near[static_cast<size_t>(row) * kW];
      const auto z0 = static_cast<float>(z[0] + gx * (0.5 - x[0]) + gy * (at - y[0])), dz = static_cast<float>(gx);
      for (int i = first; i <= last; i++) line[i] = std::max(line[i], z0 + dz * static_cast<float>(i));
    }
  }

  float m[16] = {};
  std::vector<Level> levels;
  std::vector<Point> moved;
};

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
