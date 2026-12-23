/*
 * Rings on the water: a square of water round the player that really moves.
 * Whatever touches the water pushes it down for a moment (Scene::stirs), and
 * from there rings run outward, cross each other and die away; something that
 * swims leaves a wake by itself, because it pushes again with every picture.
 * pc_modern_vk.cpp gives the heights to the water's shader.
 */
#pragma once

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>
#include <vector>

namespace Tyra {
namespace Platform {
namespace Modern {
namespace {

class Ripples {
 public:
#if defined(TYRA_PS3) || defined(TYRA_XBOX360)
  static constexpr int kSide = 128;  // their processors have less time
#else
  static constexpr int kSide = 256;
#endif
  static constexpr float kCell = 0.14F;  // metres
  // x and z of its first corner, a cell's size, 1 while anything moves; then
  // the heights in metres, row by row.
  std::vector<float> out = {0, 0, kCell, 0};

  void pass(float time, const float* player, const std::vector<Scene::Stir>& stirs, const std::function<bool(float, float)>& shore = {}) {
    if (ready(time, player, stirs, shore)) move(stirs);
  }
  // Both halves of it: the first asks the game, the second is the long work and
  // may be done on another processor. False: nothing to do.
  bool ready(float time, const float* player, const std::vector<Scene::Stir>& stirs, const std::function<bool(float, float)>& shore) {
    const float dt = std::clamp(time - then, 0.0F, 0.1F);
    then = time;
    if (stirs.empty() && !moving) return false;
    // What drops in leaves the water bobbing there: that makes ring after ring.
    for (const Scene::Stir& s : stirs)
      if (s.falls && bobs.size() < 200) bobs.push_back({s, 0});
    if (now.empty()) now.assign(kSide * kSide, 0), was = now;
    follow(player);
    ashore(shore);
    left += dt;
    return true;
  }
  void move(const std::vector<Scene::Stir>& stirs) {
    // The push is spread over the steps of this picture.
    int steps = static_cast<int>(left / kStep);
    left -= static_cast<float>(steps) * kStep;
    if (!steps && !stirs.empty()) steps = 1;
    for (int k = 0; k < steps; k++) {
      for (const Scene::Stir& s : stirs)
        if (!s.falls) push(s, 1.0F / static_cast<float>(steps));
      for (Bob& b : bobs) push(b.s, std::cos(b.age * 17) * std::exp(-2.6F * b.age) * 0.30F), b.age += kStep;
      std::erase_if(bobs, [](const Bob& b) { return b.age > 1.6F; });
      step();
    }
    if (steps) {
      float most = 0;
      for (float h : now) most = std::max(most, std::fabs(h));
      moving = most > 0.0004F || !stirs.empty() || !bobs.empty();
      if (!moving) wet.clear();  // the land may change until it is needed again
      if (!moving) std::fill(now.begin(), now.end(), 0.0F), was = now;
    }
    out.resize(moving ? 4 + now.size() : 4);
    out[0] = static_cast<float>(atX) * kCell, out[1] = static_cast<float>(atZ) * kCell, out[3] = moving ? 1.0F : 0.0F;
    if (moving) std::copy(now.begin(), now.end(), out.begin() + 4);
  }

 private:
  static constexpr float kStep = 1.0F / 60, kSpeed = 1.7F;  // seconds; metres a second
  struct Bob {
    Scene::Stir s;
    float age;
  };
  std::vector<Bob> bobs;
  std::vector<float> now, was;
  int atX = 0, atZ = 0;  // its first corner, in cells
  float then = 0, left = 0;
  bool moving = false;
  // Where land is, two cells at a time, finer than any bank is drawn.
  static constexpr int kSpots = kSide / 2, kAsk = 400;  // asked in one picture, at most
  std::vector<float> wet;  // 1 = water, or not asked yet; empty where nobody says
  std::vector<char> asked;
  std::vector<int> nearest;  // all spots, from the player outward
  size_t next = 0;
  int wetX = 0, wetZ = 0;  // the first corner `wet` is for

  // The game may need a while for each spot, so a few are asked at a time. The
  // nearest come first: that is faster than any ring.
  void ashore(const std::function<bool(float, float)>& shore) {
    if (!shore) return wet.clear();
    if (nearest.empty()) {
      for (int k = 0; k < kSpots * kSpots; k++) nearest.push_back(k);
      const auto far = [](int k) { const int x = 2 * (k % kSpots) + 1 - kSpots, z = 2 * (k / kSpots) + 1 - kSpots; return x * x + z * z; };
      std::stable_sort(nearest.begin(), nearest.end(), [&](int a, int b) { return far(a) < far(b); });
    }
    if (wet.empty() || wetX != atX || wetZ != atZ) {
      std::vector<float> to(kSide * kSide, 1.0F);
      std::vector<char> had(kSpots * kSpots, 0);
      const int dx = (atX - wetX) / 2, dz = (atZ - wetZ) / 2;
      for (int j = std::max(0, -dz); !wet.empty() && j < std::min(kSpots, kSpots - dz); j++)
        for (int i = std::max(0, -dx); i < std::min(kSpots, kSpots - dx); i++)
          if (asked[static_cast<size_t>((j + dz) * kSpots + i + dx)]) had[static_cast<size_t>(j * kSpots + i)] = 1, mark(to, i, j, wet[static_cast<size_t>(2 * (j + dz) * kSide + 2 * (i + dx))]);
      wet.swap(to), asked.swap(had), wetX = atX, wetZ = atZ, next = 0;
    }
    for (int n = 0; n < kAsk && next < nearest.size(); next++) {
      const int k = nearest[next], i = k % kSpots, j = k / kSpots;
      if (asked[static_cast<size_t>(k)]) continue;
      const bool land = shore((static_cast<float>(atX + 2 * i) + 0.5F) * kCell, (static_cast<float>(atZ + 2 * j) + 0.5F) * kCell);
      asked[static_cast<size_t>(k)] = 1, n++, mark(wet, i, j, land ? 0.0F : 1.0F);
    }
  }
  static void mark(std::vector<float>& on, int i, int j, float is) {
    for (int k : {0, 1, kSide, kSide + 1}) on[static_cast<size_t>(2 * j * kSide + 2 * i + k)] = is;
  }

  void follow(const float* player) {
    // Even, so that the spots of ashore() stay the same ones.
    const int x = 2 * static_cast<int>(std::floor(player[0] / kCell / 2)) - kSide / 2, z = 2 * static_cast<int>(std::floor(player[2] / kCell / 2)) - kSide / 2;
    // In leaps of some cells, so that it isn't copied with every picture.
    if (std::abs(x - atX) < 16 && std::abs(z - atZ) < 16) return;
    const int dx = x - atX, dz = z - atZ;
    for (std::vector<float>* h : {&now, &was}) {
      std::vector<float> moved(kSide * kSide, 0.0F);
      for (int j = std::max(0, -dz); j < std::min(kSide, kSide - dz); j++)
        for (int i = std::max(0, -dx); i < std::min(kSide, kSide - dx); i++) moved[static_cast<size_t>(j * kSide + i)] = (*h)[static_cast<size_t>((j + dz) * kSide + i + dx)];
      h->swap(moved);
    }
    atX = x, atZ = z;
  }
  void push(const Scene::Stir& s, float part) {
    const float r = std::max(s.size, kCell * 1.5F), mx = s.x / kCell - static_cast<float>(atX), mz = s.z / kCell - static_cast<float>(atZ), n = r / kCell;
    for (int j = std::max(1, static_cast<int>(mz - n)); j <= std::min(kSide - 2, static_cast<int>(mz + n) + 1); j++)
      for (int i = std::max(1, static_cast<int>(mx - n)); i <= std::min(kSide - 2, static_cast<int>(mx + n) + 1); i++) {
        const float d = std::hypot(static_cast<float>(i) - mx, static_cast<float>(j) - mz) / n;
        if (d >= 1) continue;
        // Down in the middle, up round it: no water comes or goes.
        const float q = d * d;
        now[static_cast<size_t>(j * kSide + i)] -= s.push * part * (1 - 3 * q) * (1 - q) * (1 - q);
      }
  }
  void step() {
    constexpr float c = (kSpeed * kStep / kCell) * (kSpeed * kStep / kCell);
    const float keeps = 1 - 0.55F * kStep;
    for (int j = 1; j < kSide - 1; j++) {
      float* w = &was[static_cast<size_t>(j * kSide)];
      const float *h = &now[static_cast<size_t>(j * kSide)], *up = h - kSide, *down = h + kSide;
      // Towards the rim it calms down, or rings would come back from there.
      const int row = std::min(j, kSide - 1 - j);
      for (int i = 1; i < kSide - 1; i++) {
        const int rim = std::min(row, std::min(i, kSide - 1 - i));
        const float calm = rim < 20 ? 0.90F + 0.005F * static_cast<float>(rim) : 1.0F;
        // The small shapes go first: they pull towards their neighbours.
        const float bend = up[i] + down[i] + h[i - 1] + h[i + 1] - 4 * h[i];
        w[i] = (h[i] + (h[i] - w[i]) * keeps + c * bend + 0.004F * bend) * calm;
      }
    }
    now.swap(was);
    if (wet.empty()) return;
    // A bank throws a ring back, though weaker: what stands on land follows
    // the water beside it, and so nothing pulls the water at its rim.
    for (int j = 1; j < kSide - 1; j++)
      for (int i = 1; i < kSide - 1; i++) {
        const size_t k = static_cast<size_t>(j * kSide + i);
        if (wet[k] > 0) continue;
        const float beside = wet[k - 1] + wet[k + 1] + wet[k - kSide] + wet[k + kSide];
        now[k] = beside > 0 ? 0.85F * (wet[k - 1] * now[k - 1] + wet[k + 1] * now[k + 1] + wet[k - kSide] * now[k - kSide] + wet[k + kSide] * now[k + kSide]) / beside : 0.0F;
        was[k] = now[k];
      }
  }
};

}  // namespace
}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
