/*
 * TyraX PS3 target, the modern look: hair on bodies (Material::Fur), in thin
 * layers over the body's own shape, the outermost first. Fewer than on the PC,
 * and only in the picture itself. Part of ps3_modern.cpp.
 */
#pragma once

constexpr float kHairWide = 0.0036F;  // metres from one lock to the next, as in modern_fur.glsl
constexpr float kHairThin = 0.0023F;  // the same for Surface::fine
constexpr int kHairLayers = 10;       // so near that one could touch it; the PC has 18

// 32 x 32 locks of 8 x 8 dots. Red: how high hair stands on a spot: up to there
// the PC would find one (hairs() in modern_mesh.frag), which gets thinner upwards.
void makeHairSheet() {
  constexpr int kLocks = 32, kDots = 8, kSide = kLocks * kDots;
  std::vector<float> chance(kLocks * kLocks * 5);
  u32 seed = 77;
  for (float& c : chance) seed = seed * 1664525U + 1013904223U, c = static_cast<float>(seed >> 12) / 1048576.0F;
  std::vector<u8> dots(kSide * kSide * 4);
  for (int y = 0; y < kSide; y++)
    for (int x = 0; x < kSide; x++) {
      const float u = (static_cast<float>(x) + 0.5F) / kDots, v = (static_cast<float>(y) + 0.5F) / kDots;
      float most = 0;
      const float* whose = &chance[0];
      for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) {
          const int cx = static_cast<int>(u) + i, cy = static_cast<int>(v) + j;
          const float* c = &chance[static_cast<size_t>(((cy + kLocks) % kLocks) * kLocks + (cx + kLocks) % kLocks) * 5];
          const float away = std::hypot(u - static_cast<float>(cx) - 0.2F - 0.6F * c[0], v - static_cast<float>(cy) - 0.2F - 0.6F * c[1]);
          const float high = (0.4F + 0.6F * c[2]) * std::sqrt(std::clamp((0.85F - away) / 0.69F, 0.0F, 1.0F));
          if (high > most) most = high, whose = c;
        }
      u8* to = &dots[static_cast<size_t>(y * kSide + x) * 4];
      to[0] = static_cast<u8>(most * 255), to[1] = static_cast<u8>(whose[3] * 255), to[2] = static_cast<u8>(whose[4] * 255), to[3] = 255;
    }
  TyraPs3::makeTexture(hairSheet, dots.data(), kSide, kSide, true);
}

// 64 x 64 thin hairs of 4 x 4 dots, each ending in a point: thinHair() in
// modern_mesh.glsl, solved for how high it still covers a spot.
void makeThinSheet() {
  constexpr int kHairs = 64, kDots = 4, kSide = kHairs * kDots;
  std::vector<u8> dots(kSide * kSide * 4);
  u32 seed = 991;
  const auto roll = [&] { return seed = seed * 1664525U + 1013904223U, static_cast<float>(seed >> 12) / 1048576.0F; };
  std::vector<float> near(kHairs * kHairs);
  for (float& c : near) c = roll();
  for (int cy = 0; cy < kHairs; cy++)
    for (int cx = 0; cx < kHairs; cx++) {
      const float x = 0.5F + (roll() - 0.5F) * 0.5F, y = 0.5F + (roll() - 0.5F) * 0.5F, high = 0.45F + 0.55F * roll(), own = roll();
      for (int j = 0; j < kDots; j++)
        for (int i = 0; i < kDots; i++) {
          const float away = std::hypot((static_cast<float>(i) + 0.5F) / kDots - x, (static_cast<float>(j) + 0.5F) / kDots - y);
          u8* to = &dots[static_cast<size_t>((cy * kDots + j) * kSide + cx * kDots + i) * 4];
          to[0] = static_cast<u8>(255 * high * std::pow(std::max(1 - away / 0.62F, 0.0F), 1 / 1.4F));
          to[1] = static_cast<u8>(255 * own), to[2] = static_cast<u8>(255 * near[static_cast<size_t>(cy / 7 * kHairs + cx / 7)]), to[3] = 255;
        }
    }
  TyraPs3::makeTexture(thinSheet, dots.data(), kSide, kSide, true);
}

void drawFur(const Scene& sc, const Eye& eye) {
  static std::vector<Kept> kept[4];
  const VertexSide& v = vertexSide[kFurV];
  int bound = -1;
  for (size_t n = 0; n < draws.size(); n++) {
    const Draw& d = draws[n];
    if (d.material != Material::Fur || d.mesh < 0 || d.instances < 0 || d.skin < 0 || !meshes[d.mesh].skin) continue;
    choose(d, meshes[d.mesh], -1, eye, kept, counted);
    if (!kept[0].size() && !kept[1].size() && !kept[2].size() && !kept[3].size()) continue;
    Surface own = surfaceType("fur");
    if (d.surface >= 0) own = surfaces[d.surface];
    if (own.fine ? !thinSheet.memory : !hairSheet.memory) own.fine ? makeThinSheet() : makeHairSheet();
    const FragmentKind which = own.fine ? kFurFine : kFurF;
    useVertex(kFurV);
    const float still[4] = {0, told.kind[1], told.kind[2], told.kind[3]}, mud[4] = {std::clamp(d.mud, 0.0F, 1.0F), own.fine ? 1.0F : 0.0F, 0, 0}, surface[4] = {0, own.through, own.sheen * (1 - std::clamp(d.wet, 0.0F, 1.0F)), 0};
    v.set(v.kind, still), v.set(v.mud, mud);
    giveSkin(v, d.skin);
    fragmentSide[which].set("uSurface", surface), fragmentNow = nullptr;
    useFragment(which);
    if (bound != which) TyraPs3::bindTexture(3, own.fine ? thinSheet : hairSheet, false, false), bound = which;
    TyraPs3::bindTexture(0, pictureOf(own.color >= 0 ? own.color : d.texture), false, false);
    for (int level = 0; level < 4; level++) {
      const Mesh& m = level ? meshes[d.lod[level - 1].mesh] : meshes[d.mesh];
      if (kept[level].empty() || !m.count) continue;
      bindMesh(m, true, false);
      for (const Kept& k : kept[level]) {
        const V3 at = placed(*k.at, m.centre), to = sub(at, eye.at);
        const int layers = std::clamp(kHairLayers - static_cast<int>(std::sqrt(dot(to, to))), 4, kHairLayers);
        const float tint[4] = {k.at->tint[0] * own.tint[0], k.at->tint[1] * own.tint[1], k.at->tint[2] * own.tint[2], 1};
        v.set(v.row, k.at->rows, 3), v.set(v.tint, tint);
        giveLamps(v, at, m.radius * sizeOf(*k.at), inTheDark[n]);
        for (int i = 0; i < layers; i++) {
          const float layer[4] = {1 - static_cast<float>(i) / static_cast<float>(layers), own.fur > 0 ? own.fur : 0.02F, 1 / (own.fine ? kHairThin : kHairWide), std::clamp(d.wet, 0.0F, 1.0F)};
          v.set(v.fur, layer);
          drawMesh(m);
        }
      }
    }
  }
}
