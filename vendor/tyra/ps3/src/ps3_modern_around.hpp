/*
# TyraX PS3 target - what curved shiny things show in the modern look
# (Scene::around): six pictures of all that lies round the player, one of them
# new with every picture. The PC keeps them in a cube; here they lie side by side
# in one sheet, the three directions beside each other, the opposite ones below,
# and shaders/ps3_modern_around.cgh finds the spot. A second sheet, an eighth as
# large, is for what is a little rough. Only ps3_modern.cpp includes this.
# Licensed under Apache License 2.0
*/
#pragma once

Sheet roundSheet, roundSoft;

bool roundRoom(int side) {
  Sheet& s = roundSheet;
  if (!mirrorDepthRoom() || !s.size(side * 3, side * 2, false, side * 3, side * 2) || !roundSoft.size(side * 3 / 8, side * 2 / 8, false, side * 3 / 8, side * 2 / 8)) return false;
  if (TyraPs3::locationOf(s.image.offset) != GCM_LOCATION_RSX || TyraPs3::locationOf(roundSoft.image.offset) != GCM_LOCATION_RSX) return false;
  s.surface.depthOffset = mirrorDepthAt, s.surface.depthPitch = mirrorDepthPitch;
  return true;
}
bool roundCounts() { return allRound.much > 0; }
bool besideRound(const Draw& d) {
  const auto& list = groups[static_cast<size_t>(d.instances)].list;
  const float reach = 20 + meshes[static_cast<size_t>(d.mesh)].radius;
  return std::any_of(list.begin(), list.end(), [&](const Instance& at) {
    const V3 to = sub(placed(at, meshes[static_cast<size_t>(d.mesh)].centre), allRound.at);
    return dot(to, to) < reach * reach;
  });
}

/** Draws one side, before the mirrors. `disc`: where the sky has its sun. */
void drawRound(const Scene& sc, const float* disc, const float* tiles) {
#ifdef TYRA_XBOX360  // not yet: its sheets can't be drawn into in parts
  const int side = 0;
#else
  // Nothing shiny in sight for a while: no work. It fades in again within ten pictures.
  const int side = sc.around <= 0 || pictureNumber > roundAsked + 60 ? 0 : sc.around < 48 ? 32 : sc.around < 96 ? 64 : 128;
#endif
  static int sideWas = 0;
  if (side != sideWas) allRound = {}, sideWas = side;
  static float at[4], sizes[4];
  static int rest = 0;
  // All six at once would be six pictures' work: one at a time, and once they
  // are there only with every third picture.
  if (side && allRound.done >= 6 && rest > 0 && roundSheet.image.memory) {
    rest--;
    TyraPs3::bindTexture(8, roundSheet.image, true, true), TyraPs3::bindTexture(9, roundSoft.image, true, true);
  } else if (side && roundRoom(side)) {
    rest = 2;
    gcmContextData* g = gpu();
    // What kSides of lookRound() says: right, up and ahead of each.
    constexpr V3 kLook[6][3] = {{{0, 0, -1}, {0, 1, 0}, {1, 0, 0}}, {{0, 0, 1}, {0, 1, 0}, {-1, 0, 0}}, {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},
                                {{1, 0, 0}, {0, 0, 1}, {0, -1, 0}}, {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {{-1, 0, 0}, {0, 1, 0}, {0, 0, -1}}};
    const MirrorView v = lookRound(sc);
    const V3* look = kLook[v.side];
    // Depth from -1 to 1, near to endless.
    M4 vp = v.viewProj;
    const float near = vp.m[14];
    for (int c = 0; c < 4; c++) vp.m[c * 4 + 2] = vp.m[c * 4 + 3];
    vp.m[14] -= 2 * near;
    // A little more than a quarter of the way round, so that the outermost dot of
    // the soft sheet looks along the very edge: there two sides know the same, and
    // a rough round thing shows no seam between them.
    const float own = 1.0F - 8.0F / static_cast<float>(side);
    for (int c = 0; c < 4; c++) vp.m[c * 4] *= own, vp.m[c * 4 + 1] *= own;

    float eyeWas[4];
    std::memcpy(eyeWas, told.eye, sizeof(eyeWas));
    const auto tellAll = [](const char* name, const float* value) {
      for (int k = 0; k < kLit; k++) fragmentSide[k].set(name, value);
    };
    const float none[4] = {-1e9F, 0, 0, 0}, nothing[4] = {}, away[4] = {0, -1, 0, disc[3]}, wide[4] = {0, 0, tiles[2], tiles[3]};
    for (int k : {kWater, kSea}) fragmentSide[k].set("uMirrorAt", none);
    tellAll("uRound", nothing);
    fragmentSide[skyKind].set("uDisc", away);  // the shine on things is the sun's already
    inMirror = inRound = true;
    rsxSetZMinMaxControl(g, GCM_TRUE, GCM_FALSE, GCM_FALSE);
    TyraPs3::setSurface(roundSheet.surface);
    const int x0 = v.side / 2 * side, y0 = v.side % 2 * side;
    const float half = static_cast<float>(side) * 0.5F, scale[4] = {half, -half, 0.5F, 0}, middle[4] = {static_cast<float>(x0) + half, static_cast<float>(y0) + half, 0.5F, 0};
    rsxSetViewport(g, static_cast<u16>(x0), static_cast<u16>(y0), static_cast<u16>(side), static_cast<u16>(side), 0.0F, 1.0F, scale, middle);
    for (int k = 0; k < 8; k++) rsxSetViewportClip(g, k, roundSheet.surface.width, roundSheet.surface.height);
    rsxSetScissor(g, static_cast<u16>(x0), static_cast<u16>(y0), static_cast<u16>(side), static_cast<u16>(side));
    TyraPs3::clearSurface(0, 0, 0, 0, true, true, false, 0);
    rowsOf(vp, told.view, 4);
    told.eye[0] = v.eye.x, told.eye[1] = v.eye.y, told.eye[2] = v.eye.z;
    vertexNow = nullptr, fragmentNow = nullptr, meshNow = nullptr;
    tellAll("uEye", told.eye), tellAll("uTiles", wide);
    // Few dots: far shapes do, and what would be a few of them stays away.
    const Eye there{sidesOf(vp), v.eye, sc.detail * 0.2F, sc.cull, nullptr, 0, 4.0F / static_cast<float>(side)};
    drawThings(sc, there, false);
    drawSky(look[2], look[0], look[1], 1 / own, 1 / own);
    drawThings(sc, there, true);
    rsxSetBlendEnable(g, GCM_FALSE);
    inMirror = inRound = false;
    rsxSetZMinMaxControl(g, GCM_FALSE, GCM_TRUE, GCM_FALSE);
    std::memcpy(told.eye, eyeWas, sizeof(eyeWas));
    fragmentSide[skyKind].set("uDisc", disc);
    tellAll("uEye", told.eye), tellAll("uTiles", tiles);

    u32 offset = 0;
    if (auto* c = static_cast<float*>(TyraPs3::stream(3 * 16, &offset))) {
      const float corners[12] = {-1, -1, 0, 1, 3, -1, 2, 1, -1, 3, 0, -1}, step[4] = {1.0F / static_cast<float>(side * 3), 1.0F / static_cast<float>(side * 2), 0, 0};
      std::memcpy(c, corners, sizeof corners);
      for (int k : kAll) TyraPs3::unbind(k);
      TyraPs3::setSurface(roundSoft.surface);
      rsxInvalidateTextureCache(g, GCM_INVALIDATE_TEXTURE);
      rsxSetDepthTestEnable(g, GCM_FALSE), rsxSetDepthWriteEnable(g, GCM_FALSE);
      vertexNow = nullptr;
      useVertex(kScreenV);
      TyraPs3::bindVec4(GCM_VERTEX_ATTRIB_POS, offset);
      rsxInvalidateVertexCache(g);
      TyraPs3::bindTexture(0, roundSheet.image, true, true);
      fragmentSide[kEighth].set("uStep", step);
      fragmentNow = nullptr;
      fullScreen(kEighth);
      rsxSetDepthTestEnable(g, GCM_TRUE);
    }
    rsxSetDepthWriteEnable(g, GCM_TRUE);
    vertexNow = nullptr, fragmentNow = nullptr, meshNow = nullptr;
    rsxInvalidateTextureCache(g, GCM_INVALIDATE_TEXTURE);

    allRound.done = std::min(allRound.done + 1, 6);
    if (allRound.done == 6) allRound.much = std::min(allRound.much + 0.2F, 1.0F);
    at[0] = v.eye.x, at[1] = v.eye.y, at[2] = v.eye.z, at[3] = allRound.much;
    sizes[0] = own, sizes[2] = 1.2F * own * static_cast<float>(side) / 1.57F;
    TyraPs3::bindTexture(8, roundSheet.image, true, true), TyraPs3::bindTexture(9, roundSoft.image, true, true);
  } else {
    allRound = {}, at[3] = 0, rest = 0;
    TyraPs3::bindTexture(8, pictureOf(-1), true, true), TyraPs3::bindTexture(9, pictureOf(-1), true, true);
  }
  for (int k : {kShinyRound, kShinyPeopleRound, kDetailRound, kDetailPeopleRound, kSpecialRound, kSpecialPeopleRound, kWindow, kClear}) fragmentSide[k].set("uRound", at), fragmentSide[k].set("uRoundSize", sizes);
}
