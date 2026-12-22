/*
# TyraX PC target - which lamps throw shadows, for the modern draw path.
# Licensed under Apache License 2.0
#
# A lamp shines all round, so its shadows take six small pictures: one for each
# side of a box. Only the few lamps that matter most get them, and a side is
# drawn anew only when something in it has changed. No graphics calls:
# tools/verify-lamp-shade.cpp tests it without a window.
*/
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace Tyra {
namespace Platform {
namespace Modern {

struct LampShades {
  static constexpr int kMost = 8, kSides = 6;
  static constexpr float kNear = 0.08F;    // the same in shaders/modern_common.glsl
  static constexpr float kEdge = 1.03F;    // a side sees a little past its corner

  struct Slot {
    int lamp = -1;  // which one in LampMap::all, or -1: free
    float at[3] = {}, reach = 0;
    float strong = 0;  // it comes and goes softly, 0..1
    bool wanted = false, moved = false;
    bool drawn[kSides] = {};
    uint64_t holds[kSides] = {};  // what stood in each side when it was drawn
  };
  Slot slots[kMost];

  /** all: eight numbers a lamp, see LampMap. `shines(lamp)`: the part of its
   * reach in use, 0..1; `seen(at, reach)`: can its light be in the picture? */
  template <class Shines, class Seen>
  void choose(const std::vector<float>& all, const float eye[3], int most, float dt, Shines shines, Seen seen) {
    most = std::clamp(most, 0, kMost);
    const int lamps = static_cast<int>(all.size() / 8);
    owner.assign(static_cast<size_t>(lamps), -1);
    // Lamps have no names: the one standing where it stood is the same one,
    // and one that has gone a little way was carried there.
    for (int k = 0; k < kMost; k++) {
      Slot& s = slots[k];
      s.wanted = s.moved = false;
      if (s.lamp < 0) continue;
      int same = -1;
      float best = 0.5F * 0.5F;
      for (int l = 0; l < lamps; l++) {
        const float d = apart(&all[static_cast<size_t>(l) * 8], s.at);
        if (d < best && owner[static_cast<size_t>(l)] < 0) best = d, same = l;
      }
      if (same < 0) {
        s = Slot{};
        continue;
      }
      owner[static_cast<size_t>(same)] = k, s.lamp = same;
      const float* l = &all[static_cast<size_t>(same) * 8];
      if (best > 1e-6F) s.moved = true, std::copy(l, l + 3, s.at);
      if (l[3] > s.reach) std::fill(s.holds, s.holds + kSides, 0);
      s.reach = std::max(s.reach, l[3]);
    }
    rank.clear();
    for (int l = 0; l < lamps && most > 0; l++) {
      const float* a = &all[static_cast<size_t>(l) * 8];
      const float reach = a[3] * shines(l), away = std::sqrt(apart(a, eye));
      const float bright = std::max({a[4], a[5], a[6]});
      if (reach < 0.5F || bright <= 0 || away > 60 || !seen(a, reach)) continue;
      // One that has its pictures keeps them until another is clearly better.
      rank.push_back({bright * reach / (2 + std::max(away - reach * 0.5F, 0.0F)) * (owner[static_cast<size_t>(l)] >= 0 ? 1.4F : 1.0F), l});
    }
    std::sort(rank.begin(), rank.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    if (static_cast<int>(rank.size()) > most) rank.resize(static_cast<size_t>(most));
    for (const auto& [score, l] : rank)
      if (owner[static_cast<size_t>(l)] >= 0) slots[owner[static_cast<size_t>(l)]].wanted = true;
    for (Slot& s : slots) {
      if (s.lamp < 0) continue;
      const bool ready = std::all_of(s.drawn, s.drawn + kSides, [](bool d) { return d; });
      if (s.wanted && ready) s.strong = std::min(s.strong + dt * 4, 1.0F);
      if (!s.wanted) s.strong -= dt * 4;
      if (!s.wanted && (s.strong <= 0 || most == 0)) owner[static_cast<size_t>(s.lamp)] = -1, s = Slot{};
    }
    for (const auto& [score, l] : rank) {
      if (owner[static_cast<size_t>(l)] >= 0) continue;
      for (int k = 0; k < most; k++) {
        if (slots[k].lamp >= 0) continue;
        const float* a = &all[static_cast<size_t>(l) * 8];
        slots[k] = Slot{}, slots[k].lamp = l, slots[k].wanted = true, slots[k].reach = a[3];
        std::copy(a, a + 3, slots[k].at), owner[static_cast<size_t>(l)] = k;
        break;
      }
    }
  }

  int inUse() const {
    return static_cast<int>(std::count_if(slots, slots + kMost, [](const Slot& s) { return s.lamp >= 0 && s.strong > 0; }));
  }

  /** For the shader: the lamp's last number. Under 1 = no shadows, else its
   * place + 1, and after the point how strong they are. */
  void mark(std::vector<float>& all) const {
    for (int k = 0; k < kMost; k++)
      if (slots[k].lamp >= 0 && slots[k].strong > 0)
        all[static_cast<size_t>(slots[k].lamp) * 8 + 7] = static_cast<float>(k + 1) + std::min(slots[k].strong, 1.0F) * 0.99F;
  }

  /** Does a ball show in this side of a lamp's box? Side: x, y, z, each first
   * towards more, then towards less. */
  static bool inSide(int side, const float lamp[3], const float at[3], float radius) {
    const int a = side / 2, b = (a + 1) % 3, c = (a + 2) % 3;
    const float z = (side % 2 ? -1.0F : 1.0F) * (at[a] - lamp[a]);
    const float off = std::max(std::fabs(at[b] - lamp[b]), std::fabs(at[c] - lamp[c]));
    return off - z * kEdge < radius * std::sqrt(1 + kEdge * kEdge);
  }

  /** Which sides to draw now: `now[slot][side]` says what stands in each. What
   * is new or carried comes first and always; of the rest `most` a picture,
   * the longest waiting first. */
  struct Job {
    int slot, side;
  };
  const std::vector<Job>& todo(const uint64_t now[kMost][kSides], int most) {
    jobs.clear();
    const auto take = [&](int k, int q) {
      slots[k].drawn[q] = true, slots[k].holds[q] = now[k][q], jobs.push_back({k, q});
    };
    for (int k = 0; k < kMost; k++)
      if (slots[k].lamp >= 0 && slots[k].moved)
        for (int q = 0; q < kSides; q++) take(k, q);
    for (int n = 0; n < kMost * kSides && static_cast<int>(jobs.size()) < most; n++) {
      const int at = (next + n) % (kMost * kSides), k = at / kSides, q = at % kSides;
      const Slot& s = slots[k];
      if (s.lamp < 0 || s.moved || (s.drawn[q] && s.holds[q] == now[k][q])) continue;
      take(k, q);
      if (static_cast<int>(jobs.size()) >= most) {
        next = (at + 1) % (kMost * kSides);
        break;
      }
    }
    return jobs;
  }

 private:
  static float apart(const float* a, const float* b) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return x * x + y * y + z * z;
  }
  std::vector<int> owner;
  std::vector<std::pair<float, int>> rank;
  std::vector<Job> jobs;
  int next = 0;
};

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
