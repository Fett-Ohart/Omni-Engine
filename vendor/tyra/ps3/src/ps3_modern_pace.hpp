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

// The size for this picture.
float sizeFor(const Scene& sc) {
  const double now = secondsNow();
  const std::vector<std::string> reasons = pace.reasons();
  headsUp(reasons);
  static int seen = 0;
  if (const char* own = seen ? nullptr : std::getenv("TYRA_PC_PACE")) pace.set(own);
  if (seen++ % 30 == 0 || pace.budget <= 0) pace.budget = sc.targetMs > 0 ? sc.targetMs : 1000 / Tyra::Platform::Pc::frameRate();
  pace.least = std::clamp(sc.leastScale, 0.25F, 1.0F), pace.leastBraced = std::clamp(sc.leastBraced, 0.25F, pace.least);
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
