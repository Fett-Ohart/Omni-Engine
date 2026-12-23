/*
 * TyraX PS3 target, the modern look: fog in banks (Scene::banks). Whatever the
 * air is worked out for has a second program for it, so that even fog and clear
 * days cost nothing. Part of ps3_modern.cpp.
 */
#pragma once

bool banking = false, banksTurned = false;  // banksTurned: in this picture, so the programs know nothing yet
/** Before anything is told to the programs: which ones the picture is drawn with. */
void bankPrograms(const Scene& sc) {
  const float many = sc.mist > 0 ? std::clamp(sc.banks, 0.0F, 1.0F) : 0.0F;
  const bool now = many > 0;
  banksTurned = now != banking;
  if (banksTurned) {
    banking = now;
    constexpr VertexKind corners[][2] = {{kMesh, kBanksMesh}, {kMeshNight, kBanksMeshNight}, {kSkin, kBanksSkin}, {kSkinNight, kBanksSkinNight}, {kFurV, kBanksFur}, {kStandV, kBanksStand},
                                         {kStandMany, kBanksStandMany}, {kGrassV, kBanksGrass}, {kGrassNight, kBanksGrassNight}, {kHazeV, kBanksHaze}, {kSheetV, kBanksSheet},
#ifdef TYRA_XBOX360
                                         {kMeshMany, kBanksMeshMany}, {kMeshNightMany, kBanksMeshNightMany},
#endif
    };
    constexpr FragmentKind dots[][2] = {{kSky, kBanksSky}, {kSkyDay, kBanksSkyDay}, {kSkyNight, kBanksSkyNight}, {kStorm, kBanksStorm}, {kGlow, kBanksGlow}, {kWindow, kBanksWindow}};
    for (const auto& k : corners) std::swap(vertexSide[k[0]], vertexSide[k[1]]);
    for (const auto& k : dots) std::swap(fragmentSide[k[0]], fragmentSide[k[1]]);
    vertexNow = nullptr, fragmentNow = nullptr;
  }
  if (!now) return;
  // The PC takes 0.35 of the wind's way off the place, at 0.0085 a metre. 640 is
  // a whole number of cells for both sizes of noise (2.7 of them to one).
  const bool blows = sc.wind[0] != 0 || sc.wind[1] != 0;
  const float gone[2] = {blows ? sc.blown[0] : 6.6F * sc.time, blows ? sc.blown[1] : 3.6F * sc.time}, mist = std::clamp(sc.mist, 0.0F, 1.0F);
  // Three looks, 0.66 and 0.34 of each; from 0.30 to 0.72 the banks grow thicker.
  const float all[12] = {std::fmod(sc.time * 0.004F - gone[0] * 0.002975F, 640.0F), std::fmod(sc.time * 0.003F - gone[1] * 0.002975F, 640.0F), 0.667F / 3 / 0.42F, 0.30F / 0.42F,
                         0.0085F, 2.7F, 0.1031F, 33.33F,
                         1 - 0.82F * many, 2.3F * many, 1400, 0};
  const float sky[4] = {many, mist * mist * 0.12F * std::exp(-std::max(sc.eye[1] - sc.water, 0.0F) / 36.0F), 0, 0};
  std::memcpy(told.banks, all, sizeof(all));
  for (int k : {kSky, kSkyDay, kSkyNight, kStorm, kGlow, kWindow}) {
    const FragmentSide& f = fragmentSide[k];
    f.set("uBanks", all), f.set("uBankSize", all + 4), f.set("uBankMuch", all + 8), f.set("uBankSky", sky);
  }
}
