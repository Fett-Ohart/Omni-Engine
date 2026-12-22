/*
# TyraX PC target - Sharp Enough in the engine: how large the 3D is drawn.
# Licensed under Apache License 2.0
#
# A port of the governor of the Godot plugin "Sharp Enough"
# (github.com/Fett-Ohart/Sharp-Enough), Copyright (c) 2026 Joshua C.,
# MIT license.
#
# It knows nothing of graphics: it is told how long pictures took (sample) and
# says how large the next one should be drawn (evaluate). Tested by itself in
# pc/tests/pace.cpp, with the plugin's own tests.
*/

#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace Tyra {
namespace Platform {
namespace Modern {

class Pace {
 public:
  /** The sizes it may choose, as a part of the window per side: every day, and
   * while the game has given a heads-up, which may go a little lower. */
  float least = 0.75F, leastBraced = 0.65F, most = 1.0F;
  float step = 0.05F;         // sizes to settle on are multiples of this
  float mostDown = 0.15F;     // the largest single way down
  float budget = 1000.0F / 60.0F;  // milliseconds a picture may take
  float dropAt = 0.95F;       // smaller when the slow ones pass this much of it
  float raiseAt = 0.80F;      // larger only if that would stay under this much
  size_t window = 30;         // pictures looked at
  float slowEnd = 0.9F;       // judge by the slowest tenth, not by the average
  float settle = 0.35F;       // seconds before new times count after a change
  float raiseWait = 2.0F;     // seconds of ease before going up
  float hitch = 4.0F;         // this many budgets is a hiccup, and ignored...
  int hitchRun = 3;           // ...unless so many come in a row
  bool onlyIfCard = true;     // smaller doesn't help a slow processor
  /** Changes glide in small steps, so that nobody sees one. */
  float glide = 0.02F, glideDown = 0.06F, glideUp = 0.2F, glideBraced = 0.02F;
  float urgentAt = 1.3F;      // so far over budget it glides twice as fast
  float quickBack = 4.0F;     // the way back after a heads-up is this much faster
  bool learnFixed = true;     // learn the part of the time that size can't change

  enum class Limit { Unknown, None, Card, Processor };
  float scale = 1.0F, target = 1.0F, fixedMs = 0.0F;
  Limit limit = Limit::Unknown;
  std::string why;  // of the last change: "load", "headroom" or "brace"

  /** One picture's times in milliseconds; 0 = not known. `now` in seconds. */
  void sample(float frameMs, float cardMs, float processorMs, double now) {
    if (now < settleUntil || gliding()) return;
    if (frameMs > budget * hitch) {
      if (++hitches < hitchRun) return;
    } else {
      hitches = 0;
    }
    push(frame, frameMs), push(card, cardMs), push(processor, processorMs);
    if (probeScale > 0 && card.size() >= std::min<size_t>(window, 20)) {
      learnFixedPart(probeScale, probeLoad, scale, at(card, 0.5F, true));
      probeScale = -1;
    }
  }

  /** The size to draw at now. Once a picture. */
  float evaluate(double now) {
    std::vector<int> over;
    for (const auto& [token, b] : braces)
      if (now >= b.until) over.push_back(token);
    for (int token : over) release(token);
    const float top = ceiling();
    if (target > top + 0.001F)
      change(top, now, "brace");
    else if (!gliding())
      decide(now, top);
    move(now);
    return scale;
  }
  bool gliding() const { return std::fabs(scale - target) > 0.0005F; }

  /** A heads-up: something heavy is about to start. The size goes down now, not
   * after the first slow pictures. `cap` is the largest size meanwhile, less
   * than 0 = what was learned from this reason before. `seconds` less than 0 =
   * until released. */
  int brace(const std::string& reason, float cap, double seconds, double now) {
    if (cap < 0) {
      const auto known = learned.find(reason);
      cap = known == learned.end() ? 0.85F : known->second;
    }
    Brace b;
    b.reason = reason, b.cap = std::clamp(cap, floorBraced(), most);
    b.until = seconds >= 0 ? now + seconds : std::numeric_limits<double>::infinity();
    b.lowest = b.before = target;
    braces[++lastToken] = b;
    return lastToken;
  }
  void release(int token) {
    const auto b = braces.find(token);
    if (b == braces.end()) return;
    learn(b->second);
    recoverTo = std::max(recoverTo, b->second.before);
    braces.erase(b);
  }
  void releaseAll() {
    while (!braces.empty()) release(braces.begin()->first);
  }
  bool braced() const { return !braces.empty(); }
  std::vector<std::string> reasons() const {
    std::vector<std::string> r;
    for (const auto& [token, b] : braces) r.push_back(b.reason);
    return r;
  }

  /** What it learned for each reason, a line each, to keep between sessions. */
  std::string remembered() const {
    std::ostringstream s;
    s.imbue(std::locale::classic());
    for (const auto& [reason, cap] : learned) s << std::round(cap * 100) / 100 << ' ' << reason << '\n';
    return s.str();
  }
  void remember(const std::string& lines) {
    learned.clear();
    std::istringstream all(lines);
    for (std::string line; std::getline(all, line);) {
      std::istringstream s(line);
      s.imbue(std::locale::classic());
      float cap = 0;
      std::string reason;
      if (s >> cap && s.get() == ' ' && std::getline(s, reason) && !reason.empty() && std::isfinite(cap)) learned[reason] = std::clamp(cap, floorBraced(), most);
    }
  }
  float learnedFor(const std::string& reason) const {
    const auto k = learned.find(reason);
    return k == learned.end() ? -1.0F : k->second;
  }

  /** Straight to a size, without gliding. */
  void snap(float to, double now) {
    scale = target = std::clamp(to, least, most);
    forget(now);
  }
  /** Forgets the last pictures' times: after a pause, or in a new place. */
  void forget(double now) {
    frame.clear(), card.clear(), processor.clear();
    calmSince = -1, settleUntil = now + settle;
  }

  float frameMs() const { return at(frame, slowEnd); }
  float cardMs() const { return at(card, slowEnd); }
  float processorMs() const { return at(processor, slowEnd); }

  /** The card's time at another size, from its time at this one. */
  float predict(float load, float from, float to) const {
    const float fixed = std::min(fixedMs, load * 0.6F);
    return fixed + (load - fixed) * (to * to) / (from * from);
  }

 private:
  struct Brace {
    std::string reason;
    float cap = 1, lowest = 1, before = 1;
    double until = 0;
    bool dropped = false;
  };
  std::vector<float> frame, card, processor;
  std::map<int, Brace> braces;
  std::map<std::string, float> learned;
  double settleUntil = 0, calmSince = -1, nextGlide = 0;
  int lastToken = 0, hitches = 0, fixedSamples = 0;
  float recoverTo = 0, probeScale = -1, probeLoad = 0;
  bool urgent = false;

  void push(std::vector<float>& to, float v) {
    to.push_back(v);
    if (to.size() > window) to.erase(to.begin(), to.end() - static_cast<std::ptrdiff_t>(window));
  }
  static float at(std::vector<float> v, float part, bool middle = false) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[middle ? v.size() / 2 : static_cast<size_t>(std::lround(static_cast<float>(v.size() - 1) * part))];
  }
  float down(float v) const { return std::floor(v / step + 0.0001F) * step; }
  float floorBraced() const { return std::min(leastBraced, least); }
  float floorNow() const { return braced() ? floorBraced() : least; }
  float ceiling() const {
    float c = most;
    for (const auto& [token, b] : braces) c = std::min(c, b.cap);
    return std::max(c, floorNow());
  }

  void move(double now) {
    if (!gliding() || now < nextGlide) return;
    const bool less = target < scale;
    float wait = less ? glideDown : glideUp;
    if (less && why == "brace") wait = glideBraced;
    else if (less && urgent) wait *= 0.5F;
    if (scale < recoverTo - 0.001F && !less) wait /= quickBack;
    scale = less ? std::max(scale - glide, target) : std::min(scale + glide, target);
    if (gliding())
      nextGlide = now + wait;
    else
      scale = target, forget(now);
  }

  void decide(double now, float top) {
    if (frame.size() < std::min<size_t>(window, 10)) return;
    const float f = frameMs(), c = cardMs(), p = processorMs();
    // Waiting for the screen, a picture takes as long as the screen says however
    // busy the card is, so the card's own time is the honest one.
    const bool known = c > 0;
    const float load = known ? c : f;
    limit = !known ? Limit::Unknown
            : c < budget * 0.7F && f < budget * 1.1F ? Limit::None
            : p > c * 1.15F && c < budget * dropAt ? Limit::Processor : Limit::Card;
    if (load > budget * dropAt || f > budget * 1.25F) {
      calmSince = -1;
      if ((onlyIfCard && known && limit == Limit::Processor) || target <= floorNow() + 0.001F) return;
      const float fixed = std::min(fixedMs, load * 0.6F), room = budget * raiseAt - fixed;
      const float want = room <= 0 ? 0 : target * std::sqrt(room / std::max(load - fixed, 0.001F));
      urgent = load > budget * urgentAt;
      change(std::max(std::clamp(down(want), target - mostDown, target - step), floorNow()), now, "load");
      return;
    }
    // A heads-up that went under the everyday floor is over: up to it at once.
    if (target < least - 0.001F && !braced()) return change(std::min(least, top), now, "headroom");
    // Heavy work comes in bursts. Going up in the pauses would only make the
    // next one stutter, so the size stays until the heads-up is over.
    if (target >= top - 0.001F || braced()) {
      calmSince = -1;
      return;
    }
    const float up = std::min(down(target + step + 0.0001F), top);
    if (predict(load, target, up) >= budget * raiseAt) {
      calmSince = -1;
      return;
    }
    if (calmSince < 0)
      calmSince = now;
    else if (now - calmSince >= waitToRaise())
      change(up, now, "headroom");
  }

  float waitToRaise() {
    if (target < recoverTo - 0.001F && !braced()) return raiseWait / quickBack;
    recoverTo = 0;
    return raiseWait;
  }

  void change(float to, double now, const char* reason) {
    to = std::clamp(to, floorNow(), most);
    if (std::fabs(to - target) < 0.001F) return;
    const bool load = std::string(reason) == "load";
    // The time before a calm step up, to learn the fixed part afterwards. A way
    // down mostly comes from the load itself changing, which would mislead.
    if (learnFixed && std::string(reason) == "headroom" && !braced() && card.size() >= 10 && !gliding()) probeScale = scale, probeLoad = at(card, 0.5F, true);
    if (!load) urgent = false;
    target = to, why = reason, calmSince = -1;
    for (auto& [token, b] : braces) b.lowest = std::min(b.lowest, target), b.dropped |= load;
    nextGlide = std::min(nextGlide, now);
  }

  void learn(const Brace& b) {
    if (b.reason.empty()) return;
    // Pushed down all the same: remember how low. Never needed: a step less.
    const float seen = b.dropped ? b.lowest : b.cap + step;
    const auto old = learned.find(b.reason);
    const float mean = ((old == learned.end() ? seen : old->second) + seen) / 2;
    learned[b.reason] = std::clamp(std::round(mean / step) * step, floorBraced(), most);
  }

  // Two times at two sizes tell what did not shrink: time = fixed + k * size^2.
  void learnFixedPart(float a, float loadA, float b, float loadB) {
    if (loadA <= 0 || loadB <= 0 || std::fabs(a * a - b * b) < 0.04F) return;
    const float found = std::clamp((loadB * a * a - loadA * b * b) / (a * a - b * b), 0.0F, std::min(loadA, loadB) * 0.5F);
    fixedMs += (found - fixedMs) * std::max(1.0F / static_cast<float>(++fixedSamples), 0.25F);
  }
};

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
