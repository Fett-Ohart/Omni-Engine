/*
# TyraX PS3 target - painted skies in the modern look (Scene::heaps, streaks,
# rainbow, aurora) and the night with its moons and the river of stars, after
# modern_sky.frag. Only ps3_modern.cpp includes this.
# Licensed under Apache License 2.0
*/
#pragma once

// The PC works out the puffs of tall clouds for every dot. Here they are a
// picture, made once: 48 steps round the horizon, 5 up. Red: the puffs; green
// and blue: what makes a heap stand tall there. Clouds drift by moving it.
TyraPs3::TextureImage heapSheet;
void makeHeaps() {
  if (heapSheet.width) return;
  constexpr int kWide = 1024, kHigh = 128, kRound = 48;
  const auto hash = [](int i, int j, int many) { return hashes[static_cast<size_t>((j & 255) * 256 + (i % many + many) % many)]; };
  const auto puffs = [&](float x, float y, int many) {
    const int ci = static_cast<int>(x), cj = static_cast<int>(y);
    float near = 9;
    for (int j = cj - 1; j <= cj + 1; j++)
      for (int i = ci - 1; i <= ci + 1; i++) {
        const float dx = static_cast<float>(i) + 0.15F + 0.7F * hash(i, j, many) - x, dy = static_cast<float>(j) + 0.15F + 0.7F * hash(i, j + 57, many) - y;
        near = std::min(near, dx * dx + dy * dy);
      }
    return 1 - std::sqrt(near);
  };
  const auto noise = [&](float x, int row, int many) {  // half way between two rows
    const int i = static_cast<int>(x);
    float f = x - static_cast<float>(i);
    f = f * f * (3 - 2 * f);
    const auto h = [&](int k) { return (hash(k, row, many) + hash(k, row + 1, many)) * 0.5F; };
    return h(i) * (1 - f) + h(i + 1) * f;
  };
  const auto byte = [](float v) { return static_cast<u8>(std::clamp(v, 0.0F, 1.0F) * 255 + 0.5F); };
  std::vector<u8> sheet(kWide * kHigh * 4, 255);
  for (int x = 0; x < kWide; x++) {
    const float across = (static_cast<float>(x) + 0.5F) * kRound / kWide;
    const u8 big = byte(noise(across * 0.25F, 3, kRound / 4)), mid = byte(noise(across, 8, kRound));
    for (int y = 0; y < kHigh; y++) {
      const float up = (static_cast<float>(y) + 0.5F) * 5 / kHigh;
      u8* to = &sheet[static_cast<size_t>(y * kWide + x) * 4];
      to[0] = byte(0.62F * puffs(across, up, kRound) + 0.26F * puffs(across * 2, up * 2 + 9, kRound * 2) + 0.11F * puffs(across * 5, up * 5 + 31, kRound * 5));
      to[1] = big, to[2] = mid;
    }
  }
  TyraPs3::makeTexture(heapSheet, sheet.data(), kWide, kHigh, false);
}

int skyKind = kSky;  // this picture's
int skyFor(const Scene& sc, bool isDay, float starry) {
  if (sc.heaps <= 0 && sc.streaks <= 0 && (isDay ? sc.rainbow <= 0 : sc.aurora <= 0 && sc.moons.empty() && starry <= 0)) return kSky;
  makeHeaps();
  return isDay ? kSkyDay : kSkyNight;
}
void tellPainted(const FragmentSide& f, const Scene& sc, bool isDay, float turn, const float* light, float clouds) {
  const auto part = [](float v) { return std::clamp(v, 0.0F, 1.0F); };
  const float paint[4] = {part(sc.heaps), part(sc.streaks), isDay ? part(sc.rainbow) : 0, isDay ? 0 : part(sc.aurora)};
  const float blows = std::sqrt(sc.wind[0] * sc.wind[0] + sc.wind[1] * sc.wind[1]);
  const float way[4] = {blows > 0.01F ? sc.wind[0] / blows : 0.94F, blows > 0.01F ? sc.wind[1] / blows : 0.34F, 1 - clouds, 0}, lit[4] = {light[0], light[1], light[2], 0};
  f.set("uPaint", paint), f.set("uWay", way), f.set("uLight", lit);
  if (isDay) return;
  static const std::vector<Moon> kOne(1);
  const auto put = [](float* o, float x, float y, float z, float w) { o[0] = x, o[1] = y, o[2] = z, o[3] = w; };
  const std::vector<Moon>& moons = sc.moons.empty() ? kOne : sc.moons;
  for (size_t k = 0; k < 2; k++) {
    float to[4] = {0, -1, 0.01F, 0.03F}, look[4] = {0, 0, 0, 1};  // no second one: under the ground
    if (k < moons.size()) {
      const Moon& m = moons[k];
      const float road = turn - 3.14159265F * m.behind / (24.0F - kSunset + kSunrise);
      const V3 at = unit({std::cos(road), std::sin(road) * 0.85F, m.lean});
      put(to, at.x, at.y, at.z, 0.0346F * m.size), put(look, m.color[0], m.color[1], m.color[2], part(m.full));
    }
    f.set(k ? "uOther" : "uMoon", to), f.set(k ? "uOtherLook" : "uMoonLook", look);
  }
}
