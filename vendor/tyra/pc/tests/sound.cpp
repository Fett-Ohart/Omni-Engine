/*
 * Tests of pc_modern_sound.cpp: what a Modern game would hear, in numbers.
 * Prints what fails and returns how many.
 *
 *   g++ -std=c++20 -O2 -Ivendor/tyra/pc/src vendor/tyra/pc/tests/sound.cpp \
 *       vendor/tyra/pc/src/pc_modern_sound.cpp -o sound && ./sound
 */
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "pc_modern_sound.hpp"

using namespace Tyra::Platform::Modern::Sound;

static int checks = 0, failed = 0;
#define CHECK(x) (checks++, (x) || (failed++, std::printf("line %d: %s\n", __LINE__, #x)))

struct Heard {
  double left = 0, right = 0, most = 0;
};
static Heard hear(Mixer& m, double seconds) {
  Heard h;
  std::vector<float> out(1024);
  const int blocks = static_cast<int>(seconds * kRate / 512);
  for (int k = 0; k < blocks; k++) {
    m.render(out.data(), 512);
    for (size_t e = 0; e < out.size(); e += 2)
      h.left += out[e] * out[e], h.right += out[e + 1] * out[e + 1], h.most = std::max({h.most, std::fabs(static_cast<double>(out[e])), std::fabs(static_cast<double>(out[e + 1]))});
  }
  h.left = std::sqrt(h.left / (blocks * 512)), h.right = std::sqrt(h.right / (blocks * 512));
  return h;
}

int main() {
  const auto tone = [](const std::string& name) {
    std::vector<float> s(name[0] == 'l' ? 9600 : 24000);
    const double f = name[0] == 'h' ? 6000 : 400;
    for (size_t k = 0; k < s.size(); k++) s[k] = 0.1F * static_cast<float>(std::sin(2 * 3.14159265 * f * static_cast<double>(k) / kRate));
    return s;
  };
  const auto kind = [&](const char* name, Group group = Group::Effects, int takes = 1) {
    Kind k;
    k.group = group, k.vary = 0, k.takes.assign(static_cast<size_t>(takes), tone(name));
    return k;
  };
  Mixer m;
  CHECK(hear(m, 0.1).most == 0 && !m.play("a"));  // nothing yet, and no harm done
  Kind loop_ = kind("loop", Group::Nature), two = kind("two", Group::Effects, 2);
  loop_.goesOn = true, two.vary = 0.06F, two.rest = 0;
  m.set({{"a", kind("a")}, {"high", kind("high")}, {"loop", loop_}, {"click", kind("click", Group::Menu)}, {"two", two}});
  CHECK(!m.play("nothing"));
  const double here[3] = {0, 0, 0}, right[3] = {5, 0, 0}, left[3] = {-5, 0, 0}, ahead[3] = {0, 0, 5}, far[3] = {0, 0, 30}, gone[3] = {0, 0, 50};
  m.ear(here, 1, 0);
  const auto one = [&](const char* name, const double* at) {
    m.play(name, at);
    const Heard h = hear(m, 0.6);
    CHECK(m.playing() == 0);
    return h;
  };
  const Heard r = one("a", right), l = one("a", left), a = one("a", ahead), f = one("a", far);
  CHECK(r.right > r.left * 2 && l.left > l.right * 2 && std::fabs(a.left - a.right) < 0.03 * a.left);
  CHECK(r.left > 0.05 * r.right);  // never in one ear alone
  CHECK(f.left < a.left * 0.3 && f.left > 0 && !m.play("a", gone));
  // Turned round, right is left.
  m.ear(here, -1, 0);
  const Heard t = one("a", right);
  CHECK(t.left > t.right * 2);
  m.ear(here, 1, 0);
  // Far off the high part goes first.
  const Heard ha = one("high", ahead), hf = one("high", far);
  CHECK(hf.left / ha.left < 0.7 * f.left / a.left);
  // A loop fades in, goes on over its end, and goes when nobody asks.
  for (int k = 0; k < 20; k++) m.keep("x", "loop", 1), hear(m, 0.1);
  CHECK(m.playing() == 1 && hear(m, 0.05).left > 0.05);
  hear(m, 3);
  CHECK(m.playing() == 0);
  // Volumes.
  m.volume(Group::Menu, 0);
  CHECK(!m.play("click") && m.play("a"));
  hear(m, 1);
  m.volume(Group::Menu, 1), m.volume(Group::kCount, 0);
  CHECK(!m.play("click"));
  m.volume(Group::kCount, 1);
  // Somebody speaks: from where they stand, for as long as the words last.
  const auto words = std::make_shared<std::vector<float>>(tone("a"));
  m.speak("bram", words, right);
  CHECK(std::fabs(m.speaking("bram") - 0.5) < 0.01 && m.speaking("mira") == 0);
  const Heard w1 = hear(m, 0.1);
  CHECK(w1.right > w1.left * 2 && m.mouth("bram") > 0.1 && m.mouth("mira") == 0);
  m.speaker("bram", left), hear(m, 0.15);
  const Heard w2 = hear(m, 0.05);
  CHECK(w2.left > w2.right * 2);
  // They hold their breath, and go on where they were.
  const double left_ = m.speaking("bram");
  m.hold(true);
  CHECK(hear(m, 0.3).most == 0 && m.speaking("bram") == left_ && m.mouth("bram") == 0);
  m.hold(false), hear(m, 0.4);
  CHECK(m.speaking("bram") == 0 && m.playing() == 0);
  // The next words end the last ones, and quiet() ends any.
  m.speak("bram", words, ahead), hear(m, 0.05), m.speak("bram", words, ahead), hear(m, 0.3);
  CHECK(m.playing() == 1 && m.speaking("bram") > 0.1);
  m.quiet("bram"), hear(m, 0.3);
  CHECK(m.playing() == 0);
  // Two at once, and a hundred noises don't shout anybody down.
  m.speak("bram", words, ahead), m.speak("mira", words, left);
  for (int k = 0; k < 100; k++) m.play("two", ahead, 3);
  hear(m, 0.02);
  CHECK(m.speaking("bram") > 0.3 && m.speaking("mira") > 0.3);
  hear(m, 0.7);
  // The music steps back for words, and comes again.
  const auto loop = [&](double seconds) { double sum = 0; for (double t = 0; t < seconds; t += 0.1) m.keep("tune", "tune", 1), sum = hear(m, 0.1).left; return sum; };
  Kind tune;
  tune.group = Group::Music, tune.goesOn = true, tune.vary = 0, tune.takes.push_back(tone("l"));
  m.add("tune", tune);
  const double alone = loop(2);
  m.volume(Group::Voices, 0.05F), m.speak("bram", std::make_shared<std::vector<float>>(kRate * 2, 0.0F), here);
  CHECK(loop(1.2) < 0.65 * alone && loop(4) > 0.9 * alone);
  m.volume(Group::Voices, 1), hear(m, 3);
  // It rings in a cave: something is left after the sound itself.
  m.ring(1), hear(m, 1), m.play("a"), hear(m, 0.55);
  const double tail = hear(m, 0.3).left;
  m.ring(0), hear(m, 3), m.play("a"), hear(m, 0.55);
  CHECK(tail > 1e-4 && tail > 5 * hear(m, 0.3).left);
  // A small room is done ringing before a big cave; the old size goes first.
  const auto rings = [&](float across) {
    m.ring(1, across), hear(m, 3), m.play("a"), hear(m, 0.55), hear(m, 0.4);
    return hear(m, 0.3).left;
  };
  const double big = rings(40), small = rings(5);
  CHECK(big > small * 4);
  m.ring(0), hear(m, 3);
  // Behind a wall it is quieter, and the high part most of all.
  const Heard open_ = one("a", ahead), highOpen = one("high", ahead);
  m.between = [](const double*) { return 1.0F; };
  const Heard shut = one("a", ahead), highShut = one("high", ahead);
  CHECK(shut.left < open_.left * 0.6 && shut.left > open_.left * 0.1 && highShut.left / highOpen.left < 0.3 * shut.left / open_.left);
  // A loop is asked about the wall again as one walks round the corner.
  for (int k = 0; k < 20; k++) m.keep("y", "loop", 1, ahead), hear(m, 0.1);
  const double before = hear(m, 0.05).left;
  m.between = [](const double*) { return 0.0F; };
  for (int k = 0; k < 20; k++) m.keep("y", "loop", 1, ahead), hear(m, 0.1);
  CHECK(before > 0 && before < 0.75 * hear(m, 0.05).left);
  m.between = nullptr, hear(m, 3);
  // Under water the world is dull, a menu isn't.
  const Heard clickDry = one("click", nullptr);
  m.under(1), hear(m, 1);
  const Heard wet = one("high", ahead), clickWet = one("click", nullptr);
  CHECK(wet.left < 0.2 * highOpen.left && std::fabs(clickWet.left - clickDry.left) < 0.02 * clickDry.left);
  m.under(0), hear(m, 1);
  // One that waits is silent until then; a side is a side.
  m.play("a", nullptr, Way{1, 1, 0.5F, 0.9F});
  const Heard early = hear(m, 0.45), late = hear(m, 0.5);
  CHECK(early.most == 0 && late.right > 3 * late.left && late.left > 0);
  hear(m, 1);
  // Far too much at once stays in bounds, and is thinned out.
  for (int k = 0; k < 300; k++) m.play("two", nullptr, 3), hear(m, 0.011);
  const Heard much = hear(m, 0.3);
  CHECK(much.most <= 1 && m.playing() <= 64);

  std::printf("sound: %d checks, %d failed\n", checks, failed);
  return failed;
}
