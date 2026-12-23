/*
# TyraX PS3 target - Sharp Enough (pc_modern_pace.hpp) in the modern look on PS3:
# the size of the 3D follows the time that pictures take. Only ps3_modern.cpp
# includes this.
# Licensed under Apache License 2.0
*/
#pragma once

Pace pace;
double secondsNow() { return static_cast<double>(sysGetSystemTime()) / 1e6; }

#ifdef TYRA_PS3_ADDON
#include "addon_pace.hpp"
#else
void headsUp(const std::vector<std::string>&) {}  // the reasons there are right now, for an add-on
#endif

int braceAll(const std::string& reason, float most, float forSeconds) {
  const int token = pace.brace(reason, most, forSeconds, secondsNow());
  headsUp(pace.reasons());
  return token;
}

// What to aim at. A picture of 720 lines has none to spare, so it isn't made
// much smaller for the sake of 60 a second: when 85% of its size won't do, 60 is
// given up and the size comes back, to go down again only for the sake of 30,
// and then no further than 75%, or 60% where smaller really helps. How fast it
// runs in between is left to the pictures themselves.
struct Aim {
  static constexpr float kSixty = 0.85F, kLeast = 0.75F, kLast = 0.60F;
  bool sixty = true;
  float small = 0, helps = 0.8F;  // the time at kSixty, and what part of the full size's that is
  double since = -1;
  void choose(const Scene& sc, float wanted, double now) {
    const float load = pace.cardMs() > 0 ? pace.cardMs() : pace.frameMs();
    const float own = std::clamp(sc.leastScale, 0.25F, 1.0F);
    const bool still = !pace.gliding() && load > 0;
    if (wanted > 20) sixty = false;
    pace.budget = sixty ? wanted : std::max(wanted, 1000.0F / 30);
    pace.least = std::max(own, sixty ? kSixty : helps < 0.9F ? kLast : kLeast);
    if (sixty) {
      if (!still || pace.braced() || pace.scale > pace.least + 0.001F || load < wanted * pace.dropAt) since = -1;
      else if (since < 0) since = now;
      else if (now - since > 1) sixty = false, since = -1, small = load;
      return;
    }
    if (small > 0 && still && pace.scale > 0.99F) helps = std::clamp(small / load, 0.7F, 1.0F), small = 0;
    if (wanted > 20 || !still || pace.braced() || load * (pace.scale > 0.86F ? helps : 1.0F) > wanted * 0.8F) since = -1;
    else if (since < 0) since = now;
    else if (now - since > 3) sixty = true, since = -1;
  }
} aim;

// The size for this picture.
float sizeFor(const Scene& sc) {
  const double now = secondsNow();
  const std::vector<std::string> reasons = pace.reasons();
  headsUp(reasons);
  static int seen = 0;
  if (const char* own = seen ? nullptr : std::getenv("TYRA_PC_PACE")) pace.set(own);
  static float wanted = 0;
  if (seen++ % 30 == 0 || sc.targetMs > 0) wanted = sc.targetMs > 0 ? sc.targetMs : 1000 / Tyra::Platform::Pc::frameRate();
  aim.choose(sc, wanted, now);
  pace.leastBraced = std::max(std::min(sc.leastBraced, pace.least), 0.70F * pace.least / 0.75F);
  if (counted.frameMs > 0) pace.sample(counted.frameMs, counted.cardMs, counted.processorMs, now);
  const float size = pace.evaluate(now);  // also ends heads-ups whose time is up
  return sc.renderScale > 0 ? std::clamp(sc.renderScale, 0.25F, 1.0F) : size;
}
std::string wordsOfPace() {
  static const char* const limits[] = {"not known", "nothing", "graphics chip", "processor"};
  char t[200];
  std::snprintf(t, sizeof t, "Sharp Enough: %.0f%%, aims at %.0f a second, held back by: %s", static_cast<double>(shown.scale * 100), static_cast<double>(1000 / pace.budget), limits[static_cast<int>(pace.limit)]);
  std::string s = t;
  const auto why = pace.reasons();
  for (size_t k = 0; k < why.size(); k++) s += (k ? ", " : "; heads-up: ") + why[k];
  return s;
}
