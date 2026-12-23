/*
 * TyraX PS3 target, the modern look: a simpler shape of a thing (simplerShape())
 * has no corner that the thing itself doesn't have. So it is drawn with the
 * thing's own corners and only brings its list of which ones; two shapes with
 * the very same corners have them once. A game does nothing for it: what
 * simplerShape() gave is known again when it comes to makeMesh(). The thing has
 * to be there first. Part of ps3_modern.cpp.
 */
#pragma once

#ifndef TYRA_XBOX360
/** What simplerShape() left of a shape: whoever has the corners `few` can use those of `whole`. */
struct Left {
  u64 few, whole;
  std::vector<u32> which;
};
std::vector<Left> leftOver;  // not made into a mesh yet, the oldest first
std::mutex leftLock;         // shapes get simpler on other threads too
constexpr size_t kLeftMost = 1U << 20;  // numbers kept in it, 4 MB

u64 cornersKey(const std::vector<Vertex>& v) {
  static_assert(sizeof(Vertex) % 4 == 0);
  if (v.size() < 64) return 0;
  u64 h = 14695981039346656037ULL ^ v.size();
  u32 words[sizeof(Vertex) / 4];
  for (const Vertex& q : v) {
    std::memcpy(words, &q, sizeof(words));
    for (const u32 w : words) h = (h ^ w) * 1099511628211ULL, h ^= h >> 29;
  }
  return h ? h : 1;
}
/** simpler() of pc_modern_simpler.hpp, and what is left is kept in mind. */
template <class... More>
bool simplerOf(const std::vector<Vertex>& v, const std::vector<uint32_t>& i, float part, float most, std::vector<Vertex>& outV, std::vector<uint32_t>& outI, More... more) {
  std::vector<uint32_t> which;
  if (!simpler(v, i, part, most, outV, outI, &which, more...)) return false;
  Left l{cornersKey(outV), cornersKey(v), {which.begin(), which.end()}};
  if (!l.few) return true;
  // upload() keeps corners that are alike once, so it will number them like this.
  if (std::vector<u32> first, now; alikeCorners(v, first, now))
    for (u32& k : l.which) k = now[k];
  const std::lock_guard<std::mutex> one(leftLock);
  leftOver.push_back(std::move(l));
  size_t all = 0;
  for (const Left& o : leftOver) all += o.which.size();
  while (all > kLeftMost) all -= leftOver.front().which.size(), leftOver.erase(leftOver.begin());
  return true;
}
/** In upload(), once the size of m is known: true when it needs no corners of its own. */
bool shareCorners(Mesh& m, const std::vector<Vertex>& v, const std::vector<uint32_t>& i, bool stiff, bool skinned) {
  m.key = cornersKey(v);
  if (!m.key) return false;
  u64 key = m.key;
  std::vector<u32> which;
  {
    const std::lock_guard<std::mutex> one(leftLock);
    const auto l = std::find_if(leftOver.begin(), leftOver.end(), [&](const Left& o) { return o.few == m.key; });
    if (l != leftOver.end()) key = l->whole, which = std::move(l->which), leftOver.erase(l);
  }
  const auto owner = std::find_if(meshes.begin(), meshes.end(), [&](const Mesh& o) { return o.key == key && o.vertices; });
  if (owner == meshes.end() || (skinned && !owner->jointed)) return false;
  if (std::vector<u32> first; which.empty() && !alikeCorners(v, first, which)) which = {};
  const bool wide = owner->corners > 65535;
  // Longer numbers in its list must not cost more than the corners do.
  if (wide && v.size() <= 65535 && i.size() * 2 >= v.size() * sizeof(SmallVertex)) return false;
  void* ix = cardMemory(static_cast<u32>(i.size() * (wide ? 4 : 2)), &m.indexOffset);
  if (!ix) return false;
  m.key = 0, m.from = static_cast<int>(owner - meshes.begin()), owner->users++;
  m.wide = wide, m.small = owner->small, m.vertexOffset = owner->vertexOffset;
  std::copy(std::begin(owner->box), std::end(owner->box), m.box);
  m.indices = ix, m.count = static_cast<u32>(i.size()), m.corners = static_cast<u32>(v.size());
  const auto index = [&](size_t k) { return which.empty() ? i[k] : which[i[k]]; };
  writeOrders(m);
  if (wide)
    for (size_t k = 0; k < i.size(); k++) static_cast<u32*>(ix)[k] = index(k);
  else
    putShorts(ix, i.size(), index);
  if (skinned) m.skin = owner->skin, m.skinOffset = owner->skinOffset, m.lent = true;
  else if (stiff) m.stiff = owner->corners;
  return true;
}
/** The corners of `mesh` have moved. */
void tellUsers(int mesh) {
  const Mesh& m = meshes[static_cast<size_t>(mesh)];
  for (Mesh& o : meshes)
    if (o.from == mesh) {
      o.vertexOffset = m.vertexOffset;
      if (o.lent) o.skin = m.skin, o.skinOffset = m.skinOffset;
    }
}
/** m goes. Whoever is drawn with its corners keeps them: one of those has them from now on. */
void handOver(Mesh& m) {
  if (m.from >= 0) {
    meshes[static_cast<size_t>(m.from)].users--;
    return;
  }
  if (!m.users) return;
  const int mine = static_cast<int>(&m - meshes.data());
  int heir = -1;
  for (size_t k = 0; k < meshes.size(); k++)
    if (meshes[k].from == mine && (heir < 0 || (meshes[k].lent && !meshes[static_cast<size_t>(heir)].lent))) heir = static_cast<int>(k);
  if (heir < 0) return;
  Mesh& h = meshes[static_cast<size_t>(heir)];
  for (Mesh& o : meshes)
    if (o.from == mine) o.from = heir;
  h.from = -1, h.vertices = m.vertices, h.key = m.key, h.corners = m.corners, h.users = m.users - 1;
  m.vertices = nullptr;
  if (h.lent) h.lent = false, h.jointed = true, m.skin = nullptr;
}
#else
// There is room enough, and nobody has tried it there.
template <class... More>
bool simplerOf(const std::vector<Vertex>& v, const std::vector<uint32_t>& i, float part, float most, std::vector<Vertex>& outV, std::vector<uint32_t>& outI, More... more) {
  return simpler(v, i, part, most, outV, outI, nullptr, more...);
}
bool shareCorners(Mesh&, const std::vector<Vertex>&, const std::vector<uint32_t>&, bool, bool) { return false; }
void handOver(Mesh&) {}
#endif
