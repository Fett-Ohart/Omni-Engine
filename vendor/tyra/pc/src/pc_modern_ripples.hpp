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
#include <utility>
#include <vector>

namespace Tyra {
namespace Platform {
namespace Modern {
namespace {

class Ripples {
 public:
  static constexpr int kSide = 256;
  static constexpr float kCell = 0.14F;  // metres
  // x and z of its first corner, a cell's size, 1 while anything moves; then
  // the heights in metres, row by row.
  std::vector<float> out = {0, 0, kCell, 0};

  void pass(float time, const float* player, const std::vector<Scene::Stir>& stirs) {
    const float dt = std::clamp(time - then, 0.0F, 0.1F);
    then = time;
    if (stirs.empty() && !moving) return;
    // What drops in leaves the water bobbing there: that makes ring after ring.
    for (const Scene::Stir& s : stirs)
      if (s.falls && bobs.size() < 200) bobs.push_back({s, 0});
    if (now.empty()) now.assign(kSide * kSide, 0), was = now;
    follow(player);
    // The push is spread over the steps of this picture.
    left += dt;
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

  void follow(const float* player) {
    const int x = static_cast<int>(std::floor(player[0] / kCell)) - kSide / 2, z = static_cast<int>(std::floor(player[2] / kCell)) - kSide / 2;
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
  }
};

}  // namespace
}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
