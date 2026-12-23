/*
# TyraX PC target - flat stand-ins for far trees, for the modern draw path.
# Licensed under Apache License 2.0
#
# Draws a tree from eight sides into one picture while loading, on the
# processor, and gives a card of two triangles that turns to whoever looks and
# shows the nearest two of those sides. Unlike an ordinary painted card it
# keeps what the light needs: which way each spot faces, and what is leaf and
# what is wood, so sun, shade, autumn, bare winter and snow stay as they are on
# the real tree. No graphics calls in standInPicture.
*/
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "pc_modern.hpp"

namespace Tyra {
namespace Platform {
namespace Modern {

struct StandInPicture {
  static constexpr int kSides = 8, kSize = 128;  // as in modern_leaf.glsl
  static constexpr int kW = kSides * kSize, kH = 2 * kSize;
  // Above: with leaves. Below: the bare wood. `color` = colour and how solid,
  // `facing` = which way it faces (0..255 = -1..1) and 255 where it is leaf.
  std::vector<unsigned char> color, facing;
  float wide = 0, low = 0, high = 0;  // metres: half the width, foot, top
};

/** `leaves` as Material::Leaves draws them: cards whose uv runs over one whole
 * step each, or, with `photo`, as Surface::leaf shows them. The trunk stands
 * at x = z = 0. */
struct LeafPhoto {
  const unsigned char* rgba = nullptr;
  int w = 0, h = 0;
  const unsigned char* at(float u, float v) const {
    const int x = std::min(static_cast<int>((u - std::floor(u)) * static_cast<float>(w)), w - 1), y = std::min(static_cast<int>((v - std::floor(v)) * static_cast<float>(h)), h - 1);
    return rgba + (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4;
  }
};
inline StandInPicture standInPicture(const std::vector<Vertex>& leaves, const std::vector<uint32_t>& leavesI, const std::vector<Vertex>& wood, const std::vector<uint32_t>& woodI, const LeafPhoto& photo = {}) {
  constexpr int kSides = StandInPicture::kSides, kSize = StandInPicture::kSize, kFine = 4, kBig = kSize * kFine;
  StandInPicture out;
  out.low = 1e9F, out.high = -1e9F;
  for (const auto* list : {&leaves, &wood})
    for (const Vertex& v : *list) {
      out.wide = std::max(out.wide, std::hypot(v.pos[0], v.pos[2]));
      out.low = std::min(out.low, v.pos[1]), out.high = std::max(out.high, v.pos[1]);
    }
  if (out.high <= out.low || out.wide <= 0) return out;
  // A rim that stays empty, or a side shows a sliver of the one beside it.
  const float rim = 1.0F + 2.0F * 6.0F / static_cast<float>(kSize), tall = (out.high - out.low) * (rim - 1) / 2;
  out.wide *= rim, out.low -= tall, out.high += tall;
  out.color.assign(static_cast<size_t>(StandInPicture::kW * StandInPicture::kH * 4), 0), out.facing = out.color;
  // Its own dice for the leaves' shape: from this far only their look counts.
  const auto dice = [](float x, float y) {
    const float s = std::sin(x * 127.1F + y * 311.7F) * 43758.547F;
    return s - std::floor(s);
  };
  const auto hole = [&](float u, float v) {
    const float cx = std::floor(u), cy = std::floor(v), x = (u - cx) * 2 - 1, y = (v - cy) * 2 - 1;
    const float a = std::atan2(y, x) + dice(cx, cy) * 6.28F;
    return std::hypot(x, y) > 0.52F + 0.40F * std::fabs(std::cos(a * 3.5F)) * (0.7F + 0.3F * dice(cx + 7, cy + 7));
  };
  struct Spot {
    float near = -1e9F, color[3] = {}, face[3] = {};
    int leaf = -1;  // -1 = nothing here
  };
  std::vector<Spot> spots(static_cast<size_t>(kBig * kBig));
  for (int bare = 0; bare < 2; bare++)
    for (int side = 0; side < kSides; side++) {
      std::fill(spots.begin(), spots.end(), Spot{});
      const float turn = static_cast<float>(side) * 6.2831853F / static_cast<float>(kSides), c = std::cos(turn), s = std::sin(turn);
      const auto lay = [&](const std::vector<Vertex>& v, const std::vector<uint32_t>& idx, int leaf) {
        for (size_t t = 0; t + 2 < idx.size(); t += 3) {
          const Vertex* p[3] = {&v[idx[t]], &v[idx[t + 1]], &v[idx[t + 2]]};
          float x[3], y[3], z[3];
          for (int k = 0; k < 3; k++) {
            x[k] = ((p[k]->pos[0] * c - p[k]->pos[2] * s) / out.wide * 0.5F + 0.5F) * kBig;
            y[k] = (out.high - p[k]->pos[1]) / (out.high - out.low) * kBig;
            z[k] = p[k]->pos[0] * s + p[k]->pos[2] * c;
          }
          const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
          if (std::fabs(area) < 1e-6F) continue;
          const auto span = [&](const float* q, int& lo, int& hi) {
            lo = std::max(static_cast<int>(std::floor(std::min({q[0], q[1], q[2]}))), 0);
            hi = std::min(static_cast<int>(std::ceil(std::max({q[0], q[1], q[2]}))), kBig - 1);
          };
          int x0, x1, y0, y1;
          span(x, x0, x1), span(y, y0, y1);
          for (int j = y0; j <= y1; j++)
            for (int i = x0; i <= x1; i++) {
              const float px = static_cast<float>(i) + 0.5F, py = static_cast<float>(j) + 0.5F;
              const float b1 = ((px - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (py - y[0])) / area;
              const float b2 = ((x[1] - x[0]) * (py - y[0]) - (px - x[0]) * (y[1] - y[0])) / area;
              const float w[3] = {1 - b1 - b2, b1, b2};
              if (w[0] < 0 || w[1] < 0 || w[2] < 0) continue;
              const float near = w[0] * z[0] + w[1] * z[1] + w[2] * z[2];
              Spot& at = spots[static_cast<size_t>(j * kBig + i)];
              if (near <= at.near) continue;
              const float u = w[0] * p[0]->uv[0] + w[1] * p[1]->uv[0] + w[2] * p[2]->uv[0], v_ = w[0] * p[0]->uv[1] + w[1] * p[1]->uv[1] + w[2] * p[2]->uv[1];
              const unsigned char* seen = leaf && photo.rgba ? photo.at(u, v_) : nullptr;
              if (seen ? seen[3] < 107 : leaf && hole(u, v_)) continue;
              at.near = near, at.leaf = leaf;
              for (int a = 0; a < 3; a++) {
                at.color[a] = at.face[a] = 0;
                for (int k = 0; k < 3; k++) at.color[a] += w[k] * p[k]->color[a], at.face[a] += w[k] * p[k]->normal[a];
                if (seen) at.color[a] *= static_cast<float>(seen[a]) / 255.0F;
              }
              // Wood shows the side it is seen from, whichever way it was wound.
              if (!leaf && at.face[0] * s + at.face[2] * c < 0)
                for (float& f : at.face) f = -f;
            }
        }
      };
      lay(wood, woodI, 0);
      if (!bare) lay(leaves, leavesI, 1);
      // What empty dots take, so that no dark rim creeps in from them.
      float mean[3] = {}, count = 0;
      for (const Spot& q : spots)
        if (q.leaf >= 0) {
          for (int a = 0; a < 3; a++) mean[a] += q.color[a];
          count++;
        }
      for (float& m : mean) m /= std::max(count, 1.0F);
      for (int j = 0; j < kSize; j++)
        for (int i = 0; i < kSize; i++) {
          float color[3] = {}, face[3] = {}, leaf = 0, n = 0;
          for (int f = 0; f < kFine * kFine; f++) {
            const Spot& q = spots[static_cast<size_t>((j * kFine + f / kFine) * kBig + i * kFine + f % kFine)];
            if (q.leaf < 0) continue;
            for (int a = 0; a < 3; a++) color[a] += q.color[a], face[a] += q.face[a];
            leaf += static_cast<float>(q.leaf), n++;
          }
          const size_t to = static_cast<size_t>(((j + bare * kSize) * StandInPicture::kW + side * kSize + i) * 4);
          const float len = std::sqrt(face[0] * face[0] + face[1] * face[1] + face[2] * face[2]);
          for (size_t a = 0; a < 3; a++) {
            out.color[to + a] = static_cast<unsigned char>(n > 0 ? color[a] / n : mean[a]);
            out.facing[to + a] = static_cast<unsigned char>(len > 1e-4F ? 127.5F + 127.5F * face[a] / len : a == 1 ? 255 : 128);
          }
          out.color[to + 3] = static_cast<unsigned char>(255.0F * n / (kFine * kFine));
          out.facing[to + 3] = static_cast<unsigned char>(n > 0 ? 255.0F * leaf / n : bare ? 0 : 255);
        }
    }
  return out;
}

/** The card and what is painted on it. Use the card as the last Draw::lod of
 * the leaves (Material::Leaves), with `surface` on that same Draw: the leaves
 * near by don't look at it. The wood is in the picture too, so let the trunk's
 * own Draw end (`gone`) where the card begins. -1 for an empty tree. */
struct StandIn {
  int mesh = -1, surface = -1;
};
/** From a picture painted before, which standInPicture() may do on any thread.
 * `leaf`: the photograph the leaves near by show, see Surface::leaf. */
inline StandIn makeStandIn(const StandInPicture& p, int leaf = -1) {
  if (p.color.empty()) return {};
  Surface s;
  s.leaf = leaf;
  s.color = makeTexture(StandInPicture::kW, StandInPicture::kH, p.color.data());
  s.normal = makeTexture(StandInPicture::kW, StandInPicture::kH, p.facing.data());
  std::vector<Vertex> v(4);
  for (size_t k = 0; k < 4; k++) {
    const bool right = k == 1 || k == 2, up = k > 1;
    v[k] = {};
    v[k].pos[0] = right ? p.wide : -p.wide, v[k].pos[1] = up ? p.high : p.low;
    v[k].normal[1] = 1;
    // Below 0: that is how the shaders know it from a leaf.
    v[k].uv[0] = right ? -2.0F : -1.0F, v[k].uv[1] = up ? 0.0F : 1.0F;
    for (uint8_t& c : v[k].color) c = 255;
  }
  return {makeMesh(v, {0, 1, 2, 0, 2, 3}), makeSurface(s)};
}
inline StandIn makeStandIn(const std::vector<Vertex>& leaves, const std::vector<uint32_t>& leavesI, const std::vector<Vertex>& wood, const std::vector<uint32_t>& woodI) {
  return makeStandIn(standInPicture(leaves, leavesI, wood, woodI));
}

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
