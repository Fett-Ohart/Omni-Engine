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
    s.run(2);
    int token = s.g.brace("ai_dm", -1, -1, s.t);
    s.card = 20, s.run(4);
    s.g.release(token), s.card = 9, s.run(20);
    const float learned = s.g.learnedFor("ai_dm");
    check(learned > 1.8F && learned < 2.7F, "learns how much more work it brings, really 2.2 times", learned);
    Pace later;
    later.remember(s.g.remembered());
    check(std::fabs(later.learnedFor("ai_dm") - learned) < 0.006F, "and remembers it in another session", later.learnedFor("ai_dm"));
    later.remember("nonsense\nnan x\n0.7 old\n900 much\n\n-5 less");
    check(later.learnedFor("much") <= 6 && later.learnedFor("less") < 0 && later.learnedFor("x") < 0 && later.learnedFor("old") < 0, "a broken or an older file does no harm");
    token = s.g.brace("ai_dm", -1, -1, s.t), s.run(2), s.g.release(token);
    check(s.g.learnedFor("ai_dm") < learned && s.g.learnedFor("ai_dm") > 1.5F, "and slowly forgets when it wasn't needed", s.g.learnedFor("ai_dm"));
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
  {  // As measured on a Radeon RX 6800 at 4K, 120 a second: part of the work
     // doesn't care about the size, and after a light spell the card's own speed
     // needs a tenth of a second to come up.
    int slow[2], first[2] = {0, 0};
    float calm = 1, late = 0;
    for (int told = 0; told < 2; told++) {
      Game s(8.8F);
      s.g.budget = 1000.0F / 120, s.g.least = 0.5F, s.g.leastBraced = 0.45F, s.screen = false;
      const auto part = [&](double sec, float card, float fixed, bool rise) {
        for (double end = s.t + sec, from = s.t; s.t < end;) {
          const float up = rise ? 1 + 0.4F * std::max(0.0F, 1 - static_cast<float>(s.t - from) / 0.1F) : 1;
          s.card = card * up, s.fixed = fixed * up, s.run(1.01 / 60);
        }
      };
      part(6, 8.8F, 1.2F, false), s.slow = 0;
      for (int k = 0; k < 8; k++) {
        const int token = told ? s.g.brace("heavy", -1, -1, s.t) : 0;
        part(0.25, 8.8F, 1.2F, false);
        const int was = s.slow;
        part(2, 14, 2.4F, true), first[told] += s.slow - was, late = s.g.scale;
        if (told) s.g.release(token);
        part(4, 8.8F, 1.2F, false);
      }
      slow[told] = s.slow;
      if (told) calm = s.g.scale;
    }
    std::printf("  the measured card: %d slow pictures without a heads-up, %d with (%d and %d in the heavy moments)\n", slow[0], slow[1], first[0], first[1]);
    check(first[1] * 4 < first[0], "a heads-up comes before the slow pictures, not after", first[1]);
    check(late >= 0.6F, "a guess too low is corrected while the heavy moment lasts", late);
    check(calm >= 0.85F, "and the size comes back in the calm four seconds between", calm);
  }
  {  // A size the game itself asked for is kept, and nothing rises in a pause.
    Game s(10);
    s.run(4), s.g.brace("mine", 0.6F, -1, s.t), s.card = 14, s.run(6);
    check(s.g.scale <= 0.6501F, "a size asked for by name is never raised", s.g.scale);
    Game q(10);
    q.run(4), q.g.brace("waves", -1, -1, q.t), q.run(1);
    const float before = q.g.scale;
    q.run(6);
    check(same(q.g.scale, before), "and nothing rises before the work has begun", q.g.scale);
  }
  {  // A calm scene that fits at a larger size must not stay small.
    Game s(20);
    s.g.budget = 1000.0F / 120, s.g.least = 0.5F, s.fixed = 1.5F, s.screen = false;
    s.run(5), s.card = 8.0F;
    for (const double end = s.t + 8; s.t < end;) s.run(0.1);
    check(s.g.scale >= 0.9F, "a calm scene gets its size back within eight seconds", s.g.scale);
  }
  {
    Game s(30);
    s.fixed = 22, s.run(5);
    check(s.g.strained, "says so when smaller doesn't help");
    s.card = 8, s.fixed = 2, s.run(8);
    check(!s.g.strained, "and when it is over");
  }
  {  // Coming back to a heavy place, nobody having told it anything.
    int slow[2], first[2], back = 0;
    float started = 1, light = 0;
    for (int keeps = 0; keeps < 2; keeps++) {
      Game s(9);
      s.g.places = static_cast<float>(keeps), s.screen = false;
      const auto go = [&](float x, float card, double sec) {
        s.g.lookFrom(x, 0, 0, "", s.t), s.card = card;
        if (x > 0) started = s.g.scale;
        s.run(sec);
      };
      go(0, 9, 4), s.slow = 0;
      go(500, 24, 6), first[keeps] = s.slow, s.slow = 0;
      for (int k = 0; k < 5; k++) {
        go(0, 9, 12), light = s.g.scale;
        const int was = s.slow;
        go(503, 24, 6), back += keeps ? s.slow - was : 0;
      }
      slow[keeps] = s.slow;
    }
    std::printf("  five times back to a heavy place: %d slow pictures without, %d with\n", slow[0], slow[1]);
    check(slow[1] * 4 < slow[0], "it is ready on coming back", slow[1]);
    check(back <= slow[1], "and counted right", back);
    check(started <= 0.8F, "from the first picture on", started);
    check(std::abs(first[0] - first[1]) <= 3, "the first visit is as before", first[1]);
    check(same(light, 1), "and the light place is sharp", light);
  }
  {
    Game s(9);
    s.g.lookFrom(0, 0, 0, "", s.t), s.run(4), s.g.lookFrom(100, 0, 0, "", s.t), s.run(4), s.g.lookFrom(0, 0, 0, "", s.t);
    check(same(s.g.scale, 1), "back in a light place nothing changes", s.g.scale);
    for (int k = 0; k < 200; k++) s.g.lookFrom(static_cast<float>(k) * 5, 0, 0, "", s.t);
    s.run(1);
    check(same(s.g.scale, 1) && s.g.why.empty(), "walking is no arrival", s.g.scale);
    Game q(14.5F);  // fits at full size, just
    q.g.lookFrom(0, 0, 0, "", q.t), q.run(4), q.g.snap(1, q.t), q.g.lookFrom(100, 0, 0, "", q.t), q.g.lookFrom(0, 0, 0, "", q.t);
    check(q.g.placeMs() > 0 && same(q.g.scale, 1), "nor where it just fits", q.g.placeMs());
  }
  {  // Rooms that all lie round 0, 0, 0.
    Game s(9);
    s.g.lookFrom(0, 0, 0, "hall", s.t), s.run(3), s.g.lookFrom(0, 0, 0, "forge", s.t), s.card = 24, s.run(5);
    s.g.lookFrom(0, 0, 0, "hall", s.t), s.card = 9, s.run(8);
    check(same(s.g.scale, 1), "a room by name: the light one", s.g.scale);
    s.g.lookFrom(2, 0, 0, "forge", s.t);
    check(s.g.scale <= 0.8F && s.g.why == "place", "and the heavy one", s.g.scale);
    s.card = 9, s.run(8);
    check(same(s.g.scale, 1), "which goes up again when it has become light", s.g.scale);
    s.g.lookFrom(0, 0, 0, "hall", s.t), s.run(1), s.g.lookFrom(2, 0, 0, "forge", s.t);
    check(same(s.g.scale, 1) && s.g.placeMs() < 12, "the last visit counts", s.g.placeMs());
  }
  {  // A place that fits, much of whose work doesn't shrink, met at a small size.
    Game s(9);
    s.g.least = 0.5F, s.screen = false;
    s.g.lookFrom(0, 0, 0, "", s.t), s.run(2);
    for (int k = 0; k < 3; k++) {
      s.g.lookFrom(500, 0, 0, "", s.t), s.card = 40, s.fixed = 0, s.run(4);
      s.g.lookFrom(0, 0, 0, "", s.t), s.card = 13, s.fixed = 9, s.run(12);
    }
    check(s.g.placeMs() < 14.5F, "isn't taken for a heavy one", s.g.placeMs());
    s.g.lookFrom(500, 0, 0, "", s.t), s.g.snap(1, s.t), s.g.lookFrom(0, 0, 0, "", s.t);
    check(same(s.g.scale, 1), "and starts at full size", s.g.scale);
  }
  {  // A heads-up held on arriving, its guess too low: it still goes up again.
    float ends[2];
    for (int keeps = 0; keeps < 2; keeps++) {
      Game s(9);
      s.g.places = static_cast<float>(keeps), s.g.remember("4 door");
      s.g.lookFrom(0, 0, 0, "", s.t), s.run(4), s.g.lookFrom(500, 0, 0, "", s.t), s.card = 20, s.run(6);
      s.g.lookFrom(0, 0, 0, "", s.t), s.card = 9, s.run(8);
      s.g.brace("door", -1, -1, s.t), s.run(0.3);
      s.g.lookFrom(500, 0, 0, "", s.t), s.card = 20, s.run(40), ends[keeps] = s.g.scale;
    }
    check(ends[1] >= ends[0] - 0.051F, "a heads-up into a known place still finds its size", ends[1]);
  }
  {  // Quick cuts, and a flight of 30 m a picture, between light places.
    Game s(24);
    s.run(6), s.card = 9;
    for (int k = 0; k < 16; k++) s.g.lookFrom(k % 2 ? 500 : 0, 0, 0, "", s.t), s.run(0.5);
    check(same(s.g.scale, 1), "quick cuts don't keep it small", s.g.scale);
    s.card = 24, s.run(6), s.card = 9;
    for (int k = 0; k < 480; k++) s.g.lookFrom(static_cast<float>(k) * 30, 0, 0, "", s.t), s.run(1.01 / 60);
    check(same(s.g.scale, 1), "nor does a fast flight", s.g.scale);
  }
  {  // The place visited longest ago is the one forgotten; a broken eye does nothing.
    Game s(24);
    s.g.lookFrom(0, 0, 0, "hub", s.t), s.run(4);
    for (int k = 0; k < 300; k++) s.g.lookFrom(0, 0, 0, std::to_string(k), s.t), s.g.lookFrom(0, 0, 0, "hub", s.t);
    check(s.g.placeMs() > 20, "a place visited again and again is kept", s.g.placeMs());
    for (int k = 0; k < 300; k++) s.g.lookFrom(NAN, 0, 0, "hub", s.t);
    check(s.g.placeMs() > 20, "through a broken eye too", s.g.placeMs());
  }
  {  // What a storm costs isn't the place's.
    Game s(9);
    s.g.lookFrom(0, 0, 0, "", s.t);
    const int token = s.g.brace("storm", -1, -1, s.t);
    s.card = 24, s.run(4), s.g.release(token), s.card = 9;
    check(s.g.placeMs() <= 0, "a heads-up's work isn't kept as the place's", s.g.placeMs());
    Game q(24);
    q.clock = false, q.g.lookFrom(0, 0, 0, "", q.t), q.run(5);
    check(q.g.placeMs() <= 0, "nor is anything without the card's clock", q.g.placeMs());
    for (int k = 0; k < 1000; k++) q.g.lookFrom(static_cast<float>(k) * 100, 0, 0, "", q.t);
    q.g.forgetPlaces(), q.g.lookFrom(0, 0, 0, "", q.t), q.run(1);
    check(q.g.placeMs() <= 0, "and many places do no harm");
  }
  {
    Pace p;
    p.set("raiseAt=0.9 window=2 nonsense glideUp=0.1 x=");
    check(same(p.raiseAt, 0.9F) && p.window == 4 && same(p.glideUp, 0.1F), "takes settings by name");
  }
  std::printf("pace: %d checks, %d failed\n", checks, failed);
  return failed != 0;
}
