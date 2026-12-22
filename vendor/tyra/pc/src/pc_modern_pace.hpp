/*
# TyraX PC target - Sharp Enough in the engine: how large the 3D is drawn.
# Licensed under Apache License 2.0
#
# Grown out of the governor of the Godot plugin "Sharp Enough"
# (github.com/Fett-Ohart/Sharp-Enough), Copyright (c) 2026 Joshua C.,
# MIT license. What differs here: a new size costs the engine nothing, so it
# acts within a few pictures; it dares a step up to see whether that fits; and a
# heads-up learns how much more work it brings, not how small it once got, so
# that it holds on any card, at any size.
#
# It knows nothing of graphics: it is told how long pictures took (sample) and
# says how large the next one should be drawn (evaluate). Tested by itself in
# pc/tests/pace.cpp, with the plugin's own tests.
*/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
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
  float dropAt = 0.96F;       // smaller when the slow ones pass this much of it
  float raiseAt = 0.87F;      // larger only if that would stay under this much
  float dareAt = 0.82F;       // under this much it dares a step up all the same
  int window = 12;            // pictures looked at
  float slowEnd = 0.85F;      // judge by the slow ones, not by the average
  int settle = 4;             // pictures after a change that don't count yet
  float raiseWait = 0.8F;     // seconds of ease before going up
  float dareWait = 20.0F;     // at most this long before it dares again
  float hitch = 4.0F;         // this many budgets is a hiccup, and ignored...
  int hitchRun = 3;           // ...unless so many come in a row
  bool onlyIfCard = true;     // smaller doesn't help a slow processor
  /** Changes glide in small steps, so that nobody sees one. */
  float glide = 0.02F, glideDown = 0.03F, glideUp = 0.05F, glideBraced = 0.0F;
  float urgentAt = 1.2F;      // so far over budget it goes all the way at once
  float quickBack = 4.0F;     // the way back after a heads-up is this much faster
  float expects = 1.6F;       // a heads-up nobody knows yet: this much more work
  float braceMore = 1.1F;     // and a little to spare on what is known
  bool learnFixed = true;     // learn the part of the time that size can't change

  enum class Limit { Unknown, None, Card, Processor };
  float scale = 1.0F, target = 1.0F, fixedMs = 0.0F;
  Limit limit = Limit::Unknown;
  bool strained = false;  // smaller won't do: the engine should save elsewhere
  std::string why;  // of the last change: "load", "headroom" or "brace"

  /** Settings by name, "raiseAt=0.9 window=8", to try them without building. */
  void set(const std::string& words) {
    std::istringstream all(words);
    for (std::string w; all >> w;) {
      const size_t cut = w.find('=');
      if (cut == std::string::npos) continue;
      const float v = std::strtof(w.c_str() + cut + 1, nullptr);
      const std::map<std::string, float*> parts = {{"dropAt", &dropAt}, {"raiseAt", &raiseAt}, {"dareAt", &dareAt}, {"slowEnd", &slowEnd}, {"raiseWait", &raiseWait}, {"dareWait", &dareWait},
                                                   {"glide", &glide}, {"glideDown", &glideDown}, {"glideUp", &glideUp}, {"glideBraced", &glideBraced}, {"urgentAt", &urgentAt},
                                                   {"quickBack", &quickBack}, {"expects", &expects}, {"braceMore", &braceMore}, {"mostDown", &mostDown}};
      const std::string name = w.substr(0, cut);
      if (const auto p = parts.find(name); p != parts.end()) *p->second = v;
      if (name == "window") window = std::max(4, static_cast<int>(v));
      if (name == "settle") settle = std::max(0, static_cast<int>(v));
    }
  }

  /** One picture's times in milliseconds; 0 = not known. `now` in seconds.
   * `sureMs`: the part of the card's time that size surely can't change. */
  void sample(float frameMs, float cardMs, float processorMs, double now, float sureMs = 0) {
    if (gliding()) return;
    if (unsettled > 0) return void(unsettled--);
    (void)now;
    if (frameMs > budget * hitch) {
      if (++hitches < hitchRun) return;
    } else {
      hitches = 0;
    }
    push(frame, frameMs), push(card, cardMs), push(processor, processorMs);
    sure = sure <= 0 ? sureMs : sure + (sureMs - sure) * 0.2F;
    if (frame.size() >= 3) {
      const float full = predict(cardMs > 0 ? at(card, slowEnd) : at(frame, slowEnd), scale, 1);
      if (braces.empty()) usual = usual <= 0 ? full : usual + (full - usual) * 0.2F;
      for (auto& [token, b] : braces) b.peak = std::max(b.peak, full);
    }
    if (probeScale > 0 && card.size() >= static_cast<size_t>(window)) {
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
   * after the first slow pictures: call it a fifth of a second before. `cap` is
   * the largest size meanwhile; less than 0 = by how much more work this reason
   * brought before. `seconds` less than 0 = until released. */
  int brace(const std::string& reason, float cap, double seconds, double now) {
    Brace b;
    const bool guessed = cap < 0;
    if (guessed) {
      const auto known = learned.find(reason);
      const float more = known == learned.end() ? expects : known->second * braceMore;
      const float still = fixed(usual) * more, room = budget * raiseAt - still;
      cap = usual <= 0 ? 0.85F : room <= 0 ? 0 : down(std::sqrt(room / std::max(usual * more - still, 0.001F)));
      // Smaller alone won't do, and one knows it already.
      if (usual > 0 && known != learned.end() && cap < floorBraced()) strained = true, strainedAt = now;
    }
    b.guessed = guessed, b.reason = reason, b.cap = std::clamp(cap, floorBraced(), most);
    b.until = seconds >= 0 ? now + seconds : std::numeric_limits<double>::infinity();
    b.before = target, b.usual = usual;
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

  /** What it learned for each reason, a line each, to keep between sessions:
   * how many times the usual work it brought. */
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
      if (s >> cap && s.get() == ' ' && std::getline(s, reason) && !reason.empty() && std::isfinite(cap) && cap >= 1) learned[reason] = std::clamp(cap, 1.0F, 6.0F);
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
    (void)now;
    calmSince = -1, unsettled = settle;
  }

  float frameMs() const { return at(frame, slowEnd); }
  float cardMs() const { return at(card, slowEnd); }
  float processorMs() const { return at(processor, slowEnd); }

  /** The card's time at another size, from its time at this one. */
  float predict(float load, float from, float to) const {
    const float still = fixed(load);
    return still + (load - still) * (to * to) / (from * from);
  }

 private:
  struct Brace {
    std::string reason;
    float cap = 1, before = 1, usual = 0, peak = 0;
    double until = 0;
    bool guessed = false;  // the cap is this class's own idea, so it may correct it
  };
  std::vector<float> frame, card, processor;
  std::map<int, Brace> braces;
  std::map<std::string, float> learned;
  double calmSince = -1, nextGlide = 0, raisedAt = -1e9, nextRaise = 0, strainedAt = 0;
  int unsettled = 0, lastToken = 0, hitches = 0, fixedSamples = 0, regrets = 0;
  float recoverTo = 0, probeScale = -1, probeLoad = 0;
  float usual = 0;  // the slow pictures' time at full size, without a heads-up
  float sure = 0;
  bool urgent = false;

  void push(std::vector<float>& to, float v) {
    to.push_back(v);
    if (to.size() > static_cast<size_t>(window)) to.erase(to.begin(), to.end() - window);
  }
  static float at(std::vector<float> v, float part, bool middle = false) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[middle ? v.size() / 2 : static_cast<size_t>(std::lround(static_cast<float>(v.size() - 1) * part))];
  }
  float fixed(float load) const { return std::min(std::max(fixedMs, sure), load * 0.75F); }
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
    else if (less && urgent) wait = 0;
    if (scale < recoverTo - 0.001F && !less) wait /= quickBack;
    scale = less ? std::max(scale - glide, target) : std::min(scale + glide, target);
    if (gliding())
      nextGlide = now + wait;
    else
      scale = target, forget(now);
  }

  void decide(double now, float top) {
    if (frame.size() < 5) return;
    const float f = frameMs(), c = cardMs(), p = processorMs();
    // Waiting for the screen, a picture takes as long as the screen says however
    // busy the card is, so the card's own time is the honest one.
    const bool known = c > 0;
    const float load = known ? c : f;
    limit = !known ? Limit::Unknown
            : c < budget * 0.7F && f < budget * 1.1F ? Limit::None
            : p > c * 1.15F && c < budget * dropAt ? Limit::Processor : Limit::Card;
    if (strained && load < budget * 0.75F && !braced() && now - strainedAt > 1) strained = false;
    if (load > budget * dropAt || f > budget * 1.25F) {
      calmSince = -1;
      if (onlyIfCard && known && limit == Limit::Processor) return;
      // Up was a mistake: it takes longer until the next try.
      if (now - raisedAt < 4) regrets = std::min(regrets + 1, 6), raisedAt = -1e9;
      nextRaise = now + std::min(raiseWait * static_cast<float>(1 << regrets), dareWait);
      if (target <= floorNow() + 0.001F) {
        if (known) strained = true, strainedAt = now;
        return;
      }
      const float still = fixed(load), room = budget * raiseAt - still;
      const float want = room <= 0 ? 0 : target * std::sqrt(room / std::max(load - still, 0.001F));
      urgent = load > budget * urgentAt;
      change(std::max(std::clamp(down(want), target - (urgent ? 1 : mostDown), target - step), floorNow()), now, "load");
      return;
    }
    if (now - raisedAt > 4 && raisedAt > 0) regrets = 0;
    // A heads-up that went under the everyday floor is over: up to it at once.
    if (target < least - 0.001F && !braced()) return change(std::min(least, top), now, "headroom");
    // Heavy work comes in bursts. Going up in the pauses would only make the
    // next one stutter, so the size stays until the heads-up is over. But while
    // the work is there and leaves room, the guess was too low (the card also
    // starts slower than it goes on), so it goes up step by step.
    const bool held = braced(), there = held && heavyNow(load);
    if (there) top = std::min(most, recoverable());
    if (target >= top - 0.001F || (held && !there)) {
      calmSince = -1;
      return;
    }
    // As far as surely fits; one step to see, if only the guess says no.
    const float up = std::min(down(target + step + 0.0001F), top);
    float to = up;
    while (to + step <= std::min(top, target + 0.151F) + 0.0001F && predict(load, target, to + step) < budget * raiseAt) to += step;
    if (predict(load, target, up) >= budget * raiseAt && load >= budget * dareAt) {
      calmSince = -1;
      return;
    }
    if (calmSince < 0)
      calmSince = now;
    else if (now - calmSince >= waitToRaise() * (held ? 0.5F : 1.0F) && now >= nextRaise)
      raisedAt = now, lift(std::min(to, top)), change(std::min(to, top), now, "headroom");
  }

  // The announced work has begun, and every size held is a guess of our own.
  bool heavyNow(float load) const {
    if (usual <= 0 || predict(load, target, 1) < usual * 1.2F) return false;
    return std::all_of(braces.begin(), braces.end(), [](const auto& b) { return b.second.guessed; });
  }
  float recoverable() const {
    float to = 0;
    for (const auto& [token, b] : braces) to = std::max(to, b.before);
    return to;
  }
  void lift(float to) {
    for (auto& [token, b] : braces) b.cap = std::max(b.cap, to);
  }

  float waitToRaise() {
    if (target < recoverTo - 0.001F && !braced()) return raiseWait / quickBack;
    recoverTo = 0;
    return raiseWait;
  }

  void change(float to, double now, const char* reason) {
    to = std::clamp(to, floorNow(), most);
    if (std::fabs(to - target) < 0.001F) return;
    // The time before a calm step up, to learn the fixed part afterwards. A way
    // down mostly comes from the load itself changing, which would mislead.
    if (learnFixed && std::string(reason) == "headroom" && !braced() && card.size() >= 10 && !gliding()) probeScale = scale, probeLoad = at(card, 0.5F, true);
    if (std::string(reason) != "load") urgent = false;
    target = to, why = reason, calmSince = -1;
    nextGlide = std::min(nextGlide, now);
  }

  void learn(const Brace& b) {
    if (b.reason.empty() || b.usual <= 0 || b.peak <= 0) return;
    const float seen = std::clamp(b.peak / b.usual, 1.0F, 6.0F);
    const auto old = learned.find(b.reason);
    // Quick to believe in more, slow to forget.
    learned[b.reason] = old == learned.end() ? seen : old->second + (seen - old->second) * (seen > old->second ? 0.7F : 0.2F);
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
