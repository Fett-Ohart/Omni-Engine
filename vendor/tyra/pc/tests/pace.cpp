/*
 * Tests of pc_modern_pace.hpp: those of the Godot plugin Sharp Enough
 * (Copyright (c) 2026 Joshua C., MIT license), on the same pretend game, whose
 * card needs time by the number of pixels.
 *
 *   g++ -std=c++20 -O2 -Ivendor/tyra/pc/src vendor/tyra/pc/tests/pace.cpp -o pace && ./pace
 */
#include "pc_modern_pace.hpp"

#include <cstdio>
#include <random>

using Tyra::Platform::Modern::Pace;

static int checks = 0, failed = 0;
static std::mt19937 dice{1234};
static void check(bool ok, const char* what, double seen = 0) {
  checks++, failed += !ok;
  std::printf("  %s %s (%.2f)\n", ok ? "ok  " : "FAIL", what, seen);
}
static bool same(float a, float b) { return std::fabs(a - b) < 1e-4F; }

struct Game {
  Pace g;
  double t = 0;
  float card = 10, fixed = 0, processor = 4, jump = 0;
  bool screen = true, clock = true;
  int changes = 0, targets = 0, slow = 0;

  explicit Game(float cardMs) : card(cardMs) {}
  void run(double seconds) {
    std::uniform_real_distribution<float> noise(0.93F, 1.07F);
    for (int i = 0; i < static_cast<int>(seconds * 60); i++) {
      const float ms = (fixed + (card - fixed) * g.scale * g.scale) * noise(dice);
      float frame = std::max(ms, processor);
      slow += frame > g.budget;
      if (screen) frame = std::ceil(frame / g.budget) * g.budget;
      t += frame / 1000;
      g.sample(frame, clock ? ms : 0, processor, t);
      const float before = g.scale, aim = g.target;
      g.evaluate(t);
      changes += std::fabs(g.scale - before) > 1e-4F, targets += std::fabs(g.target - aim) > 1e-4F;
      jump = std::max(jump, std::fabs(g.scale - before));
    }
  }
};

int main() {
  {
    Game s(8);
    s.run(10);
    check(same(s.g.scale, 1), "light load stays at full size", s.g.scale);
    check(s.changes == 0, "and changes nothing", s.changes);
  }
  {
    Game s(19);
    s.run(6);
    const float settled = s.g.scale;
    check(settled < 1 && settled >= 0.75F, "heavy load draws smaller", settled);
    s.targets = 0, s.run(20);
    check(s.targets <= 1, "no see-saw once settled", s.targets);
    check(19 * s.g.scale * s.g.scale < s.g.budget, "the size it settles on fits", 19 * s.g.scale * s.g.scale);
    check(s.g.scale >= settled - 0.051F, "and doesn't keep sinking", s.g.scale);
  }
  {
    Game s(60);
    s.run(10);
    check(same(s.g.scale, 0.75F), "never under the floor", s.g.scale);
  }
  {
    Game s(22);
    s.run(6);
    const float low = s.g.scale;
    s.card = 7, s.run(30);
    check(low < 1 && same(s.g.scale, 1), "back to full size when the load eases", low);
  }
  {
    Game s(9);
    s.processor = 24, s.run(8);
    check(same(s.g.scale, 1), "a slow processor costs no sharpness", s.g.scale);
    check(s.g.limit == Pace::Limit::Processor, "and is named as the limit");
  }
  {
    Game s(9);
    s.run(2), s.g.sample(250, 240, 5, s.t), s.g.evaluate(s.t), s.run(2);
    check(same(s.g.scale, 1), "one hiccup changes nothing", s.g.scale);
  }
  {
    Game s(9);
    s.run(2);
    const int token = s.g.brace("ai_dm", 0.85F, -1, s.t);
    s.run(0.5);
    check(same(s.g.scale, 0.85F), "a heads-up brings it down within half a second", s.g.scale);
    s.run(5);
    check(s.g.scale <= 0.851F, "and holds it there", s.g.scale);
    s.g.release(token);
  }
  {
    Game s(9);
    const int token = s.g.brace("voice", 0.8F, -1, s.t);
    s.run(1), s.g.release(token), s.run(0.3);
    check(s.g.scale < 1, "no snap back afterwards", s.g.scale);
    s.run(5);
    check(same(s.g.scale, 1), "but full size within five seconds", s.g.scale);
  }
  {
    Game s(9);
    s.g.brace("boom", 0.8F, 1, s.t), s.run(0.5);
    check(s.g.braced(), "a timed heads-up is on");
    s.run(1);
    check(!s.g.braced(), "and ends by itself");
  }
  {
    Game s(9);
    int token = s.g.brace("ai_dm", -1, -1, s.t);
    s.card = 30, s.run(4);
    const float reached = s.g.scale;
    s.g.release(token), s.card = 9, s.run(20);
    const float learned = s.g.learnedFor("ai_dm");
    check(learned < 0.85F && learned >= reached - 0.001F, "learns to go lower next time", learned);
    Pace later;
    later.remember(s.g.remembered());
    check(same(later.learnedFor("ai_dm"), learned), "and remembers it in another session", later.learnedFor("ai_dm"));
    later.remember("nonsense\nnan x\n0.7\n9 much\n\n-5 less");
    check(later.learnedFor("much") <= 1 && later.learnedFor("less") >= 0.649F && later.learnedFor("x") < 0, "a broken file does no harm");
    token = s.g.brace("ai_dm", -1, -1, s.t), s.run(2), s.g.release(token);
    check(s.g.learnedFor("ai_dm") > learned, "and less low when it wasn't needed", s.g.learnedFor("ai_dm"));
  }
  {
    Game s(15);
    s.run(8);
    check(s.g.scale <= 1 && s.g.scale >= 0.9F, "just fitting: only a nudge", s.g.scale);
  }
  {
    Game s(200);
    s.run(20);
    check(s.g.scale < 1, "a very slow computer still gets help", s.g.scale);
  }
  {
    Game s(9);
    s.run(2), s.card = 40, s.run(6), s.card = 9;
    const int token = s.g.brace("x", 0.75F, -1, s.t);
    s.run(2), s.g.release(token), s.run(10);
    check(s.jump <= 0.0201F, "never more than 2% at once", s.jump);
  }
  {
    Game s(9);
    const int token = s.g.brace("ai_dm", 0.85F, -1, s.t);
    for (int k = 0; k < 4; k++) s.card = 22, s.run(3), s.card = 9, s.run(4);
    const float held = s.g.scale;
    s.g.release(token);
    check(held <= 0.8F, "stays down between bursts", held);
    s.run(6);
    check(s.g.scale > held, "and goes up once they are over", s.g.scale);
  }
  {
    Game s(22);
    s.screen = false, s.clock = false, s.run(8);
    check(s.g.scale < 1, "works without the card's clock", s.g.scale);
    check(s.g.limit == Pace::Limit::Unknown, "and doesn't claim to know the limit then");
  }
  {
    Game s(9);
    s.run(2);
    const int token = s.g.brace("ai", 0.75F, -1, s.t);
    s.card = 30, s.run(8);
    check(s.g.scale < 0.75F && s.g.scale >= 0.649F, "a heads-up may go under the floor", s.g.scale);
    s.g.release(token), s.run(3);
    check(s.g.scale >= 0.749F, "and is back on it afterwards", s.g.scale);
    Game plain(30);
    plain.run(8);
    check(same(plain.g.scale, 0.75F), "without one the floor holds", plain.g.scale);
  }
  {
    float mean = 0, least = 1;  // one run may be out by half; many are not
    for (int k = 0; k < 40; k++) {
      Game s(24);
      s.fixed = 3, s.run(6), s.card = 10, s.run(40);
      mean += s.g.fixedMs / 40, least = std::min(least, s.g.scale);
    }
    check(std::fabs(mean - 3) < 0.6F, "learns the part that size can't change, really 3 ms", mean);
    check(same(least, 1), "and still gets back to full size", least);
  }
  {
    Game s(19);
    s.fixed = 4, s.run(10), s.targets = 0, s.run(20);
    check(s.targets <= 1, "no see-saw with such a part", s.targets);
    check(4 + 15 * s.g.scale * s.g.scale < s.g.budget, "and what it settles on fits", 4 + 15 * s.g.scale * s.g.scale);
  }
  {  // What the heads-up is for: the same heavy moments, with and without it.
    int slow[2];
    for (int told = 0; told < 2; told++) {
      Game s(11);
      s.run(5), s.slow = 0;
      for (int k = 0; k < 6; k++) {
        const int token = told ? s.g.brace("magic", -1, -1, s.t) : 0;
        s.run(0.35), s.card = 21, s.run(3), s.card = 11;
        if (told) s.g.release(token);
        s.run(12);
      }
      slow[told] = s.slow;
    }
    std::printf("  six heavy moments: %d slow pictures without a heads-up, %d with\n", slow[0], slow[1]);
    check(slow[1] * 2 < slow[0], "a heads-up at least halves the slow pictures", slow[1]);
  }
  std::printf("pace: %d checks, %d failed\n", checks, failed);
  return failed != 0;
}
