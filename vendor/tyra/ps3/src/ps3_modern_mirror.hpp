/*
# TyraX PS3 target - what mirrors, still water and doorways show in the modern
# look: the world drawn once more, from behind the surface. Which of them get a
# picture is worked out by the PC's pc_modern_mirror.hpp. Only ps3_modern.cpp
# includes this, after that one.
# Licensed under Apache License 2.0
*/
#pragma once

// The first is as large as the screen, for a mirror or a doorway; the others
// half that. Made when a scene first needs one.
Sheet mirrorSheet[kMirrorPictures];
int mirrorPlace[kMirrorPictures];  // which of them each of mirrorViews has
u32 mirrorDepthAt = 0, mirrorDepthPitch = 0;

bool mirrorDepthRoom() {
#ifdef TYRA_XBOX360  // stays in the chip's own fast memory
  mirrorDepthAt = 1;
#endif
  if (!mirrorDepthAt) {
    const int bigW = TyraPs3::backBuffer().width, bigH = TyraPs3::backBuffer().height;
    mirrorDepthPitch = (static_cast<u32>(bigW) * 4 + 63) & ~63U;
    if (!sheetMemory(mirrorDepthPitch * static_cast<u32>(bigH), &mirrorDepthAt)) mirrorDepthAt = 0;
  }
  return mirrorDepthAt && TyraPs3::locationOf(mirrorDepthAt) == GCM_LOCATION_RSX;
}
bool mirrorRoom(int slot, int w, int h) {
  const int bigW = TyraPs3::backBuffer().width, bigH = TyraPs3::backBuffer().height, part = slot ? 2 : 1;
  Sheet& s = mirrorSheet[slot];
  if (!mirrorDepthRoom() || !s.size(std::min(w, bigW / part) & ~1, std::min(h, bigH / part) & ~1, false, bigW / part, bigH / part)) return false;
  if (TyraPs3::locationOf(s.image.offset) != GCM_LOCATION_RSX) return false;
  s.surface.depthOffset = mirrorDepthAt, s.surface.depthPitch = mirrorDepthPitch;
  return true;
}

// The sky, where nothing else is: one triangle, each corner looking its way.
void drawSky(V3 forward, V3 right, V3 up, float tanX, float tanY) {
  gcmContextData* g = gpu();
  u32 offset = 0;
  auto* v = static_cast<float*>(TyraPs3::stream(3 * 32, &offset));
  if (!v) return;
  for (int k = 0; k < 3; k++, v += 8) {
    const float x = k == 1 ? 3.0F : -1.0F, y = k == 2 ? 3.0F : -1.0F, sx = x * tanX, sy = y * tanY;
    const float corner[8] = {x, y, 0, 1, forward.x + right.x * sx + up.x * sy, forward.y + right.y * sx + up.y * sy, forward.z + right.z * sx + up.z * sy, 0};
    std::memcpy(v, corner, sizeof(corner));
  }
  for (int at : kAll) TyraPs3::unbind(at);
  meshNow = nullptr;
  useVertex(kSkyV);
  if (skyKind != kSky) TyraPs3::bindTexture(3, heapSheet, false, true);
  useFragment(static_cast<FragmentKind>(skyKind));
  TyraPs3::bindVec4(GCM_VERTEX_ATTRIB_POS, offset, 32);
  TyraPs3::bindVec4(GCM_VERTEX_ATTRIB_TEX0, offset + 16, 32);
  rsxInvalidateVertexCache(g);
  rsxSetDepthWriteEnable(g, GCM_FALSE);
  rsxDrawVertexArray(g, GCM_TYPE_TRIANGLES, 0, 3);
  rsxSetDepthWriteEnable(g, GCM_TRUE);
  drawStrange(forward, right, up, tanX, tanY);
}

void tellMirrors(const Scene& sc, const M4& viewProj) {
  float look[16], at[4] = {-1e9F, 0, 0, 0};
  rowsOf(viewProj, look, 4);
  for (size_t k = 0; k < mirrorViews.size(); k++)
    if (mirrorViews[k].water) {
      at[0] = mirrorViews[k].high, at[1] = std::fabs(at[0] - sc.water) < 0.05F ? 3.0F : 0.06F;  // the sea's waves are its own height
      const float gusts = std::clamp(std::hypot(sc.wind[0], sc.wind[1]) * 1.4F - 0.14F, 0.0F, 1.0F);
      at[2] = std::clamp(sc.waves, 0.0F, 3.0F) * mixed(1, 1.1F, gusts);
    }
  for (int k : {kWater, kSea, kMirror}) {
    const FragmentSide& f = fragmentSide[k];
    f.set("uLook0", look), f.set("uLook1", look + 4), f.set("uLook2", look + 12);
    if (k != kMirror) f.set("uMirrorAt", at);
  }
  fragmentNow = nullptr;
}

void drawGrass(const Scene& sc, const Eye& eye);
// What would be two or three dots of it stays away: a far tree's leaves, a cup.
Eye mirrorEye(const Scene& sc, size_t k, float tanY) {
  return {sidesOf(mirrorViews[k]), mirrorViews[k].eye, sc.detail * 0.6F, sc.cull, nullptr, 0, 2.5F * tanY / static_cast<float>(mirrorSheet[mirrorPlace[k]].surface.height)};
}
/** Finds which pictures there will be, and tells an add-on. As early as can be:
 * it may work out what they show while something else is drawn. */
void findReflections(const Scene& sc, const Eye& seen, const M4& viewProj, const TyraPs3::Surface& to, float tanY) {
  if (!addonMirrors()) chooseMirrors(sc, viewProj, seen);
  // One water a picture; the first of the others gets the large sheet.
  bool water = false, taken[kMirrorPictures] = {};
  size_t kept = 0;
  for (size_t k = 0; k < mirrorViews.size(); k++) {
    const MirrorView v = mirrorViews[k];
    if (v.water && water) continue;
    int slot = v.water || taken[0] ? 1 : 0;
    while (slot < kMirrorPictures && taken[slot]) slot++;
    const float share = v.door ? 1.0F : v.water ? sc.reflections : std::min(sc.reflections * 2, 1.0F);
    if (slot == kMirrorPictures || !mirrorRoom(slot, std::max(static_cast<int>(static_cast<float>(to.width) * share), 64), std::max(static_cast<int>(static_cast<float>(to.height) * share), 64))) continue;
    water = water || v.water, taken[slot] = true;
    mirrorPlace[kept] = slot, mirrorViews[kept++] = v;
  }
  mirrorViews.resize(kept);
  counted.mirrors = static_cast<int>(kept);
  for (size_t k = 0; k < kept; k++) addonView(4 + static_cast<int>(k), mirrorEye(sc, k, tanY));
}
/** Draws the pictures, before the scene itself. */
void drawReflections(const Scene& sc, const M4& viewProj, V3 forward, V3 right, V3 up, float tanX, float tanY, const float* tiles) {
  gcmContextData* g = gpu();
  const size_t kept = mirrorViews.size();
  if (!kept) return tellMirrors(sc, viewProj);

  float eyeWas[4];
  std::memcpy(eyeWas, told.eye, sizeof(eyeWas));
  const auto tellAll = [](const char* name, const float* value) {
    for (int k = 0; k < kLit; k++) fragmentSide[k].set(name, value);
  };
  const float none[4] = {-1e9F, 0, 0, 0};
  for (int k : {kWater, kSea}) fragmentSide[k].set("uMirrorAt", none);
  inMirror = true;
  rsxSetZMinMaxControl(g, GCM_TRUE, GCM_FALSE, GCM_FALSE);  // cut at the near edge; the engine has things pressed flat there
  for (size_t k = 0; k < kept; k++) {
    MirrorView& v = mirrorViews[k];
    const V3 n{v.plane[0], v.plane[1], v.plane[2]};
    // The way each direction turns: through the mirror, or out of the doorway.
    const float* leads = v.door ? draws[v.draw].leads : nullptr;
    const auto turned = [&](V3 q) {
      if (leads) return V3{leads[0] * q.x + leads[1] * q.y + leads[2] * q.z, leads[4] * q.x + leads[5] * q.y + leads[6] * q.z, leads[8] * q.x + leads[9] * q.y + leads[10] * q.z};
      const float twice = 2 * dot(n, q);
      return V3{q.x - n.x * twice, q.y - n.y * twice, q.z - n.z * twice};
    };
    const V3 ahead = turned(forward), side = turned(right), high = turned(up);
    // Nothing on this side of the surface: it takes the place of the near
    // edge, as far as the far edge allows ("oblique near plane").
    float most = 0;
    for (int c = 0; c < 4; c++) most = std::max(most, dot(n, ahead) + (c & 1 ? 1.0F : -1.0F) * tanX * dot(n, side) + (c & 2 ? 1.0F : -1.0F) * tanY * dot(n, high));
    if (most < 1e-4F) most = 1e-4F;
    M4 vp = v.viewProj;
    for (int c = 0; c < 4; c++) vp.m[c * 4 + 2] = v.plane[c] * 1.999F / most - vp.m[c * 4 + 3];

    const TyraPs3::Surface& s = mirrorSheet[mirrorPlace[k]].surface;
    TyraPs3::setSurface(s);
    TyraPs3::clearSurface(0, 0, 0, 0, true, true, false, 0);
    // Only the part that shows.
    const auto spot = [](float at, int most_) { return std::clamp(static_cast<int>(at * static_cast<float>(most_)), 0, most_); };
    const int x0 = spot(v.rect[0] * 0.5F + 0.5F, s.width), x1 = spot(v.rect[2] * 0.5F + 0.5F, s.width - 1) + 1, y0 = spot(0.5F - v.rect[3] * 0.5F, s.height), y1 = spot(0.5F - v.rect[1] * 0.5F, s.height - 1) + 1;
    rsxSetScissor(g, static_cast<u16>(x0), static_cast<u16>(y0), static_cast<u16>(std::max(x1 - x0, 1)), static_cast<u16>(std::max(y1 - y0, 1)));
    rowsOf(vp, told.view, 4);
    told.eye[0] = v.eye.x, told.eye[1] = v.eye.y, told.eye[2] = v.eye.z;
    vertexNow = nullptr, fragmentNow = nullptr, meshNow = nullptr;
    tellAll("uEye", told.eye);
    // Behind the player only the widest of the three shadow maps knows anything.
    const float wide[4] = {0, 0, tiles[2], tiles[3]};
    tellAll("uTiles", v.water ? tiles : wide);
    const Eye there = mirrorEye(sc, k, tanY);
    viewNow = 4 + static_cast<int>(k);
    drawThings(sc, there, false);
    if (sc.mirrorGrass && !v.door) drawGrass(sc, there);
    drawSky(ahead, side, high, tanX, tanY);
    if (!v.water) drawThings(sc, there, true);
    rsxSetBlendEnable(g, GCM_FALSE);
    rsxSetDepthWriteEnable(g, GCM_TRUE);
  }
  inMirror = false, viewNow = 0;
  rsxSetZMinMaxControl(g, GCM_FALSE, GCM_TRUE, GCM_FALSE);
  std::memcpy(told.eye, eyeWas, sizeof(eyeWas));
  vertexNow = nullptr, fragmentNow = nullptr, meshNow = nullptr;
  tellAll("uEye", told.eye), tellAll("uTiles", tiles);
  rsxInvalidateTextureCache(g, GCM_INVALIDATE_TEXTURE);
  tellMirrors(sc, viewProj);
}

/** The mirrors with a picture of their own, over what drawThings() made of them. */
void drawMirrors(const Eye& eye) {
  int waterAt = -1;
  for (size_t k = 0; k < mirrorViews.size(); k++) {
    const MirrorView& v = mirrorViews[k];
    if (v.water) {
      waterAt = mirrorPlace[k];
      continue;
    }
    const Draw& d = draws[v.draw];
    const Mesh& m = meshes[static_cast<size_t>(d.mesh)];
    const Instance& at = groups[static_cast<size_t>(d.instances)].list[v.instance];
    if (!m.count || (eye.cull && !inside(eye.sides, m, at))) continue;
    Surface own = bare(d.texture < 0);
    own.color = d.texture;
    if (d.surface >= 0) own = surfaces[static_cast<size_t>(d.surface)];
    const float surface[4] = {own.brush, own.through, own.sheen, 0}, shine[4] = {std::clamp(own.roughness, 0.0F, 1.0F), own.metal, 0, 0}, door[4] = {v.door ? 1.0F : 0.0F, 0, 0, 0};
    fragmentSide[kMirror].set("uSurface", surface), fragmentSide[kMirror].set("uShine", shine), fragmentSide[kMirror].set("uDoor", door);
    fragmentNow = nullptr;
    const bool night = lampsReach(v.draw);
    const VertexKind side = night ? kMeshNight : kMesh;
    useVertex(side);
    const VertexSide& to = vertexSide[side];
    const float kind[4] = {0, told.kind[1], told.kind[2], told.kind[3]}, tint[4] = {at.tint[0] * own.tint[0], at.tint[1] * own.tint[1], at.tint[2] * own.tint[2], 1};
    to.set(to.kind, kind), to.set(to.row, at.rows, 3), to.set(to.tint, tint);
    if (night) giveLamps(to, placed(at, m.centre), m.radius * sizeOf(at), false);
    useFragment(kMirror);
    TyraPs3::bindTexture(0, pictureOf(own.color), false, false), TyraPs3::bindTexture(4, mirrorSheet[mirrorPlace[k]].image, true, true);
    bindMesh(m, false, false);
    drawMesh(m);
  }
  if (waterAt >= 0) TyraPs3::bindTexture(4, mirrorSheet[waterAt].image, true, true);
}
