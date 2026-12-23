/*
# TyraX Xbox 360 target - the modern look: many of one thing with one order.
# Part of ../../ps3/src/ps3_modern.cpp, which asks for each on its own on the
# PS3.
# Licensed under Apache License 2.0
#
# Every order costs the processor and the chip's reader time, and a village is
# five thousand things of a few hundred shapes. Where each stands and its paint
# go into a list the chip reads by itself (x360_m_*_many.vcg).
*/

#pragma once

/** Every shape of it fits into one order. */
bool atOnce(const Draw& d, const Mesh& whole) {
  static const bool off = std::getenv("TYRA_360_ONE_BY_ONE") != nullptr;  // to compare
  if (off || d.skin >= 0 && whole.skin) return false;
  bool fits = whole.count <= 65532;
  for (const auto& l : d.lod) fits = fits && (l.mesh < 0 || meshes[l.mesh].count <= 65532);
  return fits;
}

struct AtOnce {
  float rows[12], tint[4];
};
/** The program and what else it is told stand already. `tint`: null for a
 * shadow. */
void drawListed(const Mesh& m, const std::vector<const Instance*>& list, const float* tint) {
  const u32 each = tint ? sizeof(AtOnce) : sizeof(AtOnce::rows), many = static_cast<u32>(list.size());
  u32 at = 0;
  u8* to = many ? static_cast<u8*>(TyraPs3::stream(many * each, &at)) : nullptr;
  if (!to) return;
  for (const Instance* one : list) {
    std::memcpy(to, one->rows, sizeof(AtOnce::rows));
    if (tint) {
      const float paint[4] = {one->tint[0] * tint[0], one->tint[1] * tint[1], one->tint[2] * tint[2], 1};
      std::memcpy(to + sizeof(AtOnce::rows), paint, 16);
    }
    to += each;
  }
  bindMesh(m, false, !tint);
  for (int k = 0; k < (tint ? 4 : 3); k++) bind(GCM_VERTEX_ATTRIB_TEX1 + k, at + static_cast<u32>(k) * 16, each, 4, kFloats, 1);
  TyraPs3::drawMany(m.indexOffset, m.count, m.wide, many);
  for (int k = 0; k < 4; k++) TyraPs3::unbind(GCM_VERTEX_ATTRIB_TEX1 + k);
  counted.triangles += many * (m.count / 3), ordersSent++;
}
/** With `lamps`, those that the same lamps reach go together. */
void drawAtOnce(const VertexSide& v, const Mesh& m, const std::vector<Kept>& kept, const float* tint, bool lamps, bool full) {
  static std::vector<const Instance*> list;
  list.clear();
  if (!lamps) {
    for (const Kept& k : kept) list.push_back(k.at);
    return drawListed(m, list, tint);
  }
  static std::vector<LampsOf> reach;
  static std::vector<char> done;
  reach.resize(kept.size()), done.assign(kept.size(), 0);
  for (size_t k = 0; k < kept.size(); k++) reach[k] = lampsFor(placed(*kept[k].at, m.centre), m.radius * sizeOf(*kept[k].at), full);
  for (size_t k = 0; k < kept.size(); k++) {
    if (done[k]) continue;
    list.clear();
    for (size_t j = k; j < kept.size(); j++)
      if (!done[j] && reach[j] == reach[k]) done[j] = 1, list.push_back(kept[j].at);
    giveLamps(v, reach[k]);
    drawListed(m, list, tint);
  }
}
