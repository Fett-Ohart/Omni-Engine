/*
 * TyraX PS3 target, the modern look: rings on the water (Scene::stirs, shore).
 * The PC's square of moving water, half as wide (9 m each way); how it slopes
 * is a small picture that the water's programs read. Part of ps3_modern.cpp.
 */
#pragma once

constexpr float kRingSteep = 1.2F;  // the picture holds slopes from minus half of this to half

// The slopes of the water into the sheet, and where that stands.
void drawRings(const Ripples& rings, u32* to, float* where) {
  constexpr int side = Ripples::kSide;
  const float* h = &rings.out[4];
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
bool ringsMove(const Ripples& rings) { return rings.out[3] > 0 && rings.out.size() > 4; }
u32* ringsInto(int sheet) {
  TyraPs3::TextureImage& s = ringSheet[sheet];
  if (!s.memory) {
    s.width = s.height = Ripples::kSide, s.linear = true, s.pitch = Ripples::kSide * 4;
    s.memory = cardMemory(Ripples::kSide * Ripples::kSide * 4, &s.offset);
  }
  return static_cast<u32*>(s.memory);
}

#ifdef TYRA_XBOX360
// The water moves on another processor while this one draws: the rings are
// those of the picture before.
struct RingWork {
  Ripples rings;
  std::vector<Scene::Stir> stirs;
  u32* to = nullptr;
  float where[4] = {};
  bool moves = false;
};
void ringJob(void* of) {
  RingWork& w = *static_cast<RingWork*>(of);
  w.rings.move(w.stirs);
  w.moves = ringsMove(w.rings);
  if (w.moves && w.to) drawRings(w.rings, w.to, w.where);
}
void passRings(const Scene& sc) {
  static RingWork& w = *new RingWork;
  static TyraPs3::Spu::Batch& batch = *new TyraPs3::Spu::Batch;
  static bool under = false, shown = true;  // the first time says that there are none
  if (std::exchange(under, false)) {
    TyraPs3::Spu::wait(batch);
    const bool show = w.moves && w.to;
    if (show) ringNow = (ringNow + 1) % 3;
    if (show || shown) {
      const float none[4] = {};
      for (int k : {kWater, kSea, kBasin}) fragmentSide[k].set("uRings", show ? w.where : none);
    }
    shown = show;
  }
  if (!w.rings.ready(sc.time, sc.player, sc.stirs, sc.shore)) return;
  w.stirs = sc.stirs, w.to = ringsInto((ringNow + 1) % 3), under = true;
  TyraPs3::Spu::call(batch, ringJob, &w);
}
#else
void passRings(const Scene& sc) {
  static Ripples rings;
  static bool told_ = false;
  if (rainTurned) told_ = false;
  rings.pass(sc.time, sc.player, sc.stirs, sc.shore);
  const bool moves = ringsMove(rings);
  if (!moves && told_) return;
  float where[4] = {};
  if (moves) {
    ringNow = (ringNow + 1) % 3;
    u32* to = ringsInto(ringNow);
    if (!to) return;
    drawRings(rings, to, where);
  }
  told_ = !moves;
  for (int k : {kWater, kSea, kBasin}) fragmentSide[k].set("uRings", where);
}
#endif
