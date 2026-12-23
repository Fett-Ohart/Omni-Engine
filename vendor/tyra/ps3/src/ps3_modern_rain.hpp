/*
 * TyraX PS3 target, the modern look: rings where rain falls on water and puddles
 * (Scene::rain). Water, sea and wet land have a second program each for it, so
 * that dry days cost nothing. Part of ps3_modern.cpp.
 */
#pragma once

// 32 steps of a square of 4 x 4 rings, 8 across and 4 down: how they slope, red
// along x, green along z (shaders/ps3_modern_rain.cgh).
constexpr int kRainAcross = 8, kRainDown = 4, kRainSide = 128, kRainRings = 4;
TyraPs3::TextureImage rainSheet;
void makeRain() {
  if (rainSheet.width) return;
  constexpr int kWide = kRainAcross * kRainSide, kSteps = kRainAcross * kRainDown, kCell = kRainSide / kRainRings;
  std::vector<u8> dots(static_cast<size_t>(kWide * kRainDown * kRainSide) * 4, 128);
  for (int j = 0; j < kRainRings; j++)
    for (int i = 0; i < kRainRings; i++) {
      const auto hash = [&](int k) { return hashes[static_cast<size_t>((j * 7 + k) * 256 + i * 5 + k * 3)]; };
      const float x = 0.32F + 0.36F * hash(1), z = 0.32F + 0.36F * hash(2), begins = hash(3);
      for (int step = 0; step < kSteps; step++) {
        float age = static_cast<float>(step) / kSteps + begins;
        age -= std::floor(age);
        const int left = (step % kRainAcross) * kRainSide + i * kCell, top = (step / kRainAcross) * kRainSide + j * kCell;
        for (int v = 0; v < kCell; v++)
          for (int u = 0; u < kCell; u++) {
            const float dx = (static_cast<float>(u) + 0.5F) / kCell - x, dz = (static_cast<float>(v) + 0.5F) / kCell - z, r = std::sqrt(dx * dx + dz * dz), off = (r - age * 0.32F) * 26;
            if (r > 0.34F || off * off > 16) continue;
            const float slope = std::sin(off * 1.6F) * std::exp(-off * off * 0.35F) * (1 - age) * (1 - age) * between01(0.34F, 0.28F, r) / std::max(r, 0.01F);
            u8* to = &dots[static_cast<size_t>((top + v) * kWide + left + u) * 4];
            to[0] = static_cast<u8>(128.5F + 127 * std::clamp(dx * slope, -1.0F, 1.0F)), to[1] = static_cast<u8>(128.5F + 127 * std::clamp(dz * slope, -1.0F, 1.0F));
          }
      }
    }
  TyraPs3::makeTexture(rainSheet, dots.data(), kWide, kRainDown * kRainSide, false);
}

bool raining = false, rainTurned = false;  // rainTurned: in this picture, so the programs know nothing yet
/** Before anything is told to the programs: which ones water and wet land have. */
void rainPrograms(const Scene& sc) {
  const float falls = std::clamp(sc.rain, 0.0F, 1.0F);
  const bool now = falls > 0;
  rainTurned = now != raining;
  if (rainTurned) {
    if (now) makeRain();
    raining = now;
    std::swap(fragmentSide[kWater], fragmentSide[kRainWater]), std::swap(fragmentSide[kSea], fragmentSide[kRainSea]), std::swap(fragmentSide[kSpecialLand], fragmentSide[kRainLand]);
    fragmentNow = nullptr;
  }
  if (now) {
    float at[8] = {};
    constexpr float kPace[3] = {1.25F, 1.07F, 1.43F};
    for (int k = 0; k < 3; k++) {
      const int step = static_cast<int>(std::fmod(sc.time * kPace[k], 1.0F) * (kRainAcross * kRainDown));
      at[k * 2] = static_cast<float>(step % kRainAcross), at[k * 2 + 1] = static_cast<float>(step / kRainAcross);
    }
    at[6] = falls;
    for (int k : {kWater, kSea, kSpecialLand}) fragmentSide[k].set("uRainStep", at), fragmentSide[k].set("uRainStep3", at + 4);
    TyraPs3::bindTexture(10, rainSheet, false, false);
  }
}
