/*
 * TyraX PS3 target, the modern look: rings on the water (Scene::stirs, shore).
 * The PC's square of moving water, half as wide (9 m each way); how it slopes
 * is a small picture that the water's programs read. Part of ps3_modern.cpp.
 */
#pragma once

constexpr float kRingSteep = 1.2F;  // the picture holds slopes from minus half of this to half

void passRings(const Scene& sc) {
  static Ripples rings;
  static bool told_ = false;
  if (rainTurned) told_ = false;
  rings.pass(sc.time, sc.player, sc.stirs, sc.shore);
  constexpr int side = Ripples::kSide;
  const bool moves = rings.out[3] > 0 && rings.out.size() > 4;
  if (!moves && told_) return;
  float where[4] = {};
  if (moves) {
    ringNow = (ringNow + 1) % 3;
    TyraPs3::TextureImage& s = ringSheet[ringNow];
    if (!s.memory) {
      s.width = s.height = side, s.linear = true, s.pitch = side * 4;
      s.memory = cardMemory(side * side * 4, &s.offset);
    }
    if (!s.memory) return;
    const float* h = &rings.out[4];
    auto* to = static_cast<u32*>(s.memory);
    const auto part = [](float slope) { return static_cast<u32>(std::clamp(slope * (255 / kRingSteep) + 128.5F, 0.0F, 255.0F)); };
    constexpr float each = 0.5F / Ripples::kCell;
    for (int z = 0; z < side; z++)
      for (int x = 0; x < side; x++, h++, to++) {
        const bool rim = !x || !z || x == side - 1 || z == side - 1;
        *to = rim ? 0xFF808080U : 0xFF000080U | part((h[1] - h[-1]) * each) << 16 | part((h[side] - h[-side]) * each) << 8;
      }
    const float whole = side * Ripples::kCell;
    where[0] = 1 / whole, where[1] = 0.5F / side - rings.out[0] / whole, where[2] = 0.5F / side - rings.out[1] / whole, where[3] = kRingSteep;
  }
  told_ = !moves;
  for (int k : {kWater, kSea}) fragmentSide[k].set("uRings", where);
}

