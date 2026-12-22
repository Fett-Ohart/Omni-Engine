// Checks vendor/tyra/pc/src/pc_modern_lamp_shade.hpp without a window:
//   g++ -std=c++20 -Wall -Wextra -O2 -o /tmp/shade tools/verify-lamp-shade.cpp && /tmp/shade
// Which lamps get shadows while the eye walks about, and which sides are drawn.
#include "../vendor/tyra/pc/src/pc_modern_lamp_shade.hpp"

#include <cstdio>
#include <random>

int wrong = 0;
void check(bool ok, const char* what) {
  if (!ok) wrong++, std::printf("WRONG: %s\n", what);
}

int main() {
  using Tyra::Platform::Modern::LampShades;
  std::mt19937 roll(5);
  std::uniform_real_distribution<float> off(-40, 40), part(-1, 1), size(0.05F, 3);
  const auto lampsAt = [](std::vector<float>& all, float x, float y, float z, float reach) {
    all.insert(all.end(), {x, y, z, reach, 2.6F, 1.45F, 0.6F, 0});
  };
  const auto fully = [](int) { return 1.0F; };
  const auto everywhere = [](const float*, float) { return true; };
  static uint64_t now[LampShades::kMost][LampShades::kSides];
  const auto same = [&](uint64_t v) {
    for (auto& s : now)
      for (uint64_t& q : s) q = v;
  };
  std::vector<float> all;
  for (int k = 0; k < 60; k++) lampsAt(all, off(roll), 2, off(roll), 9);
  const float eye[3] = {0, 2, 0};

  // None wanted: none, and nothing to draw.
  LampShades s;
  s.choose(all, eye, 0, 0.02F, fully, everywhere);
  same(1);
  check(s.inUse() == 0 && s.todo(now, 8).empty(), "off is off");

  // Still: each side once, never more than asked for, then none.
  int drawn = 0;
  for (int p = 0; p < 40; p++) {
    s.choose(all, eye, 4, 0.02F, fully, everywhere);
    const size_t n = s.todo(now, 8).size();
    check(n <= 8, "no more sides than asked for"), drawn += static_cast<int>(n);
  }
  check(drawn == 24 && s.inUse() == 4, "four still lamps are drawn once");
  auto marked = all;
  s.mark(marked);
  int with = 0;
  for (size_t k = 7; k < marked.size(); k += 8) with += marked[k] >= 1;
  check(with == 4, "the shader is told of four");

  // One side changes: that one only.
  now[2][3] = 99;
  s.choose(all, eye, 4, 0.02F, fully, everywhere);
  auto jobs = s.todo(now, 8);
  check(jobs.size() == 1 && jobs[0].slot == 2 && jobs[0].side == 3, "only the side that changed");

  // Everything changes always: all get their turn.
  int turns[LampShades::kMost][LampShades::kSides] = {};
  for (int p = 0; p < 60; p++) {
    same(1000 + static_cast<uint64_t>(p));
    s.choose(all, eye, 4, 0.02F, fully, everywhere);
    for (const auto& j : s.todo(now, 5)) turns[j.slot][j.side]++;
  }
  for (int k = 0; k < 4; k++)
    for (int q = 0; q < 6; q++) check(turns[k][q] >= 11 && turns[k][q] <= 14, "each side gets its turn");

  // A lamp that is carried is drawn with every picture, however few are allowed.
  LampShades c;
  std::vector<float> torch;
  lampsAt(torch, 0, 1, 0, 7);
  same(1);
  for (int p = 0; p < 30; p++) {
    torch[0] += 0.1F;
    c.choose(torch, eye, 4, 0.02F, fully, everywhere);
    const size_t n = c.todo(now, 6).size();
    check(n == 6, "a carried lamp keeps up");
  }
  check(c.inUse() == 1 && c.slots[0].strong >= 1, "and stays the same lamp");
  torch.clear();
  c.choose(torch, eye, 4, 0.02F, fully, everywhere);
  check(c.inUse() == 0, "gone with its lamp");

  // Walking past many: never two places for one lamp, never a jump in strength.
  LampShades w;
  float old[LampShades::kMost] = {};
  int was[LampShades::kMost];
  std::fill(was, was + LampShades::kMost, -1);
  for (int p = 0; p < 4000; p++) {
    const float at[3] = {30 * std::sin(p * 0.004F), 2, 30 * std::cos(p * 0.0057F)};
    w.choose(all, at, 6, 0.02F, fully, everywhere);
    w.todo(now, 8);
    for (int a = 0; a < LampShades::kMost; a++) {
      const auto& q = w.slots[a];
      for (int b = 0; b < a; b++) check(q.lamp < 0 || q.lamp != w.slots[b].lamp, "one place a lamp");
      check((a < 6 || q.lamp < 0), "within the number asked for");
      check(std::fabs((q.lamp == was[a] || q.lamp < 0 ? q.strong : 0) - (q.lamp == was[a] || q.lamp < 0 ? old[a] : 0)) < 0.09F, "comes and goes softly");
      old[a] = q.strong, was[a] = q.lamp;
    }
  }

  // Whatever a ball covers, seen from the lamp, lies in a side it counts for.
  for (int t = 0; t < 200000; t++) {
    const float lamp[3] = {off(roll), off(roll), off(roll)}, ball[3] = {lamp[0] + part(roll) * 6, lamp[1] + part(roll) * 6, lamp[2] + part(roll) * 6}, r = size(roll);
    float d[3] = {part(roll), part(roll), part(roll)};
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (len > 1) continue;
    for (int k = 0; k < 3; k++) d[k] = ball[k] + d[k] * r - lamp[k];
    int a = 0;
    for (int k = 1; k < 3; k++)
      if (std::fabs(d[k]) > std::fabs(d[a])) a = k;
    check(LampShades::inSide(a * 2 + (d[a] < 0), lamp, ball, r), "a ball is counted in every side it shows in");
  }
  std::printf("%d wrong\n", wrong);
  return wrong != 0;
}
