/*
 * What a flat mirror or still water shows: the same world, seen by an eye that
 * stands as far behind the surface as the real one stands in front of it. A
 * doorway to another place is the same with an eye that stands there. This
 * part works out which surfaces get a picture of their own and what each sees;
 * pc_modern_vk.cpp includes it, after its maths and its culling, and draws
 * them before the scene; so does the PS3's ps3_modern.cpp.
 */
#pragma once

namespace Tyra {
namespace Platform {
namespace Modern {
namespace {



struct MirrorView {
  M4 viewProj;
  V3 eye{};
  float plane[4] = {};  // what lies behind it isn't drawn
  float rect[4] = {1, 1, -1, -1};  // the part of the screen it covers, -1..1
  bool water = false, door = false;
  float high = 0;  // where the water stands
  int side = -1;  // one of the six of Scene::around, see lookRound()
  int w = 1, h = 1;  // dots its picture is drawn with
  size_t draw = 0, instance = 0;  // which mirror, unless it is the water
  float worth = 0;
};
std::vector<MirrorView> mirrorViews;

V3 placed(const float* r, V3 q) {
  return {r[0] * q.x + r[1] * q.y + r[2] * q.z + r[3], r[4] * q.x + r[5] * q.y + r[6] * q.z + r[7],
          r[8] * q.x + r[9] * q.y + r[10] * q.z + r[11]};
}
float over(const float* plane, V3 q) { return plane[0] * q.x + plane[1] * q.y + plane[2] * q.z + plane[3]; }

// The way back of one that only turns and moves.
M4 back(const float* r) {
  M4 o;
  o.m[15] = 1;
  for (int c = 0; c < 3; c++)
    for (int k = 0; k < 3; k++) o.m[c * 4 + k] = r[c * 4 + k];
  for (int k = 0; k < 3; k++) o.m[12 + k] = -(r[k] * r[3] + r[4 + k] * r[7] + r[8 + k] * r[11]);
  return o;
}

// The same for a piece of a level sheet, cut off where it reaches past the eye.
void coverSheet(float* rect, const M4& vp, const Mesh& m, const Instance& at) {
  constexpr float kNear = 0.05F;
  float s[4][3];  // across, up, how far in front
  for (int k = 0; k < 4; k++) {
    const V3 q = placed(at.rows, {m.centre.x + (k == 1 || k == 2 ? m.half.x : -m.half.x), m.centre.y, m.centre.z + (k > 1 ? m.half.z : -m.half.z)});
    for (int c = 0; c < 3; c++) {
      const int r = c == 2 ? 3 : c;
      s[k][c] = vp.m[r] * q.x + vp.m[r + 4] * q.y + vp.m[r + 8] * q.z + vp.m[r + 12];
    }
  }
  float own[4] = {1e30F, 1e30F, -1e30F, -1e30F};
  const auto grow = [&](float x, float y, float w) {
    const float v[2] = {x / w, y / w};
    for (int c = 0; c < 2; c++) own[c] = std::min(own[c], v[c]), own[c + 2] = std::max(own[c + 2], v[c]);
  };
  for (int k = 0; k < 4; k++) {
    const float *a = s[k], *b = s[(k + 1) % 4];
    if (a[2] >= kNear) grow(a[0], a[1], a[2]);
    if ((a[2] >= kNear) == (b[2] >= kNear)) continue;
    const float t = (kNear - a[2]) / (b[2] - a[2]);
    grow(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, kNear);
  }
  if (own[0] >= 1 || own[1] >= 1 || own[2] <= -1 || own[3] <= -1) return;  // beside the screen
  for (int c = 0; c < 2; c++) rect[c] = std::min(rect[c], std::max(own[c], -1.0F)), rect[c + 2] = std::max(rect[c + 2], std::min(own[c + 2], 1.0F));
}

// A sheet in up to 8x8 pieces, by where its triangles have their middles, and
// each height by itself: a lake and the river that leaves it may be one sheet.
// What slopes is left out, for no picture is right there.
std::vector<std::pair<V3, V3>> partsOf(const Mesh& m, const std::vector<Vertex>& v, const std::vector<uint32_t>& corners) {
  constexpr int kSide = 8;
  struct Box {
    float x0 = 1e30F, z0 = 1e30F, x1 = -1e30F, z1 = -1e30F, y0 = 1e30F, y1 = -1e30F;
  };
  std::map<std::pair<int, int>, Box> box;
  const auto cell = [](float at, float centre, float half) { return std::clamp(static_cast<int>((at - centre + half) / std::max(half * 2, 1e-3F) * kSide), 0, kSide - 1); };
  for (size_t k = 0; k + 2 < corners.size(); k += 3) {
    float x = 0, z = 0;
    const float a = v[corners[k]].pos[1], b1 = v[corners[k + 1]].pos[1], c1 = v[corners[k + 2]].pos[1];
    if (std::max({a, b1, c1}) - std::min({a, b1, c1}) >= 0.01F) continue;
    for (size_t e = 0; e < 3; e++) x += v[corners[k + e]].pos[0] / 3, z += v[corners[k + e]].pos[2] / 3;
    Box& b = box[{cell(z, m.centre.z, m.half.z) * kSide + cell(x, m.centre.x, m.half.x), static_cast<int>(std::lround(a * 50))}];
    for (size_t e = 0; e < 3; e++) {
      const float* q = v[corners[k + e]].pos;
      b.x0 = std::min(b.x0, q[0]), b.x1 = std::max(b.x1, q[0]), b.z0 = std::min(b.z0, q[2]), b.z1 = std::max(b.z1, q[2]), b.y0 = std::min(b.y0, q[1]), b.y1 = std::max(b.y1, q[1]);
    }
  }
  std::vector<std::pair<V3, V3>> out;
  for (const auto& [where, b] : box)
    out.push_back({{(b.x0 + b.x1) / 2, (b.y0 + b.y1) / 2, (b.z0 + b.z1) / 2}, {(b.x1 - b.x0) / 2, (b.y1 - b.y0) / 2, (b.z1 - b.z0) / 2}});
  return out;
}

// Swaps the two sides of a plane.
M4 reflection(const float* p) {
  M4 r;
  r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1;
  for (int c = 0; c < 4; c++)
    for (int k = 0; k < 3; k++) r.m[c * 4 + k] -= 2 * p[k] * p[c];
  return r;
}

// Grows the rectangle by where a box lands on the screen.
void cover(float* rect, const M4& vp, const Mesh& m, const Instance& at) {
  for (int k = 0; k < 8; k++) {
    const V3 q = placed(at.rows, {m.centre.x + (k & 1 ? m.half.x : -m.half.x), m.centre.y + (k & 2 ? m.half.y : -m.half.y),
                                  m.centre.z + (k & 4 ? m.half.z : -m.half.z)});
    float s[4];
    for (int c = 0; c < 4; c++) s[c] = vp.m[c] * q.x + vp.m[c + 4] * q.y + vp.m[c + 8] * q.z + vp.m[c + 12];
    if (s[3] < 0.1F) {  // reaches past the eye: it may be anywhere
      rect[0] = rect[1] = -1, rect[2] = rect[3] = 1;
      return;
    }
    for (int c = 0; c < 2; c++) {
      const float v = std::clamp(s[c] / s[3], -1.0F, 1.0F);
      rect[c] = std::min(rect[c], v), rect[c + 2] = std::max(rect[c + 2], v);
    }
  }
}

// What a view may leave out: whatever is not seen through its own part of the
// screen, and whatever is behind the surface.
Sides sidesOf(const MirrorView& v) {
  M4 part = v.viewProj;
  for (int axis = 0; axis < 2; axis++) {
    const float mid = (v.rect[axis] + v.rect[axis + 2]) / 2, half = std::max((v.rect[axis + 2] - v.rect[axis]) / 2, 1e-3F);
    for (int c = 0; c < 4; c++) part.m[c * 4 + axis] = (part.m[c * 4 + axis] - mid * part.m[c * 4 + 3]) / half;
  }
  Sides s = sidesOf(part);
  std::copy(v.plane, v.plane + 4, s.p[4]);
  return s;
}

// Grows the rectangle by what can be seen of a piece of water, down to pieces a
// few steps wide: most of a river's sheet lies under land.
void coverSeen(float* rect, const M4& vp, const Eye& seen, const Instance& at, V3 middle, V3 half) {
  Mesh piece;
  piece.centre = middle, piece.half = half, piece.radius = std::sqrt(dot(half, half));
  if (!inside(seen.sides, piece, at)) return;
  float grown[4] = {rect[0], rect[1], rect[2], rect[3]};
  coverSheet(grown, vp, piece, at);
  if (std::equal(grown, grown + 4, rect)) return;  // it lies in what is known to be seen
  if (seen.hidden && behind(*seen.hidden, at, piece, 0)) return;
  const V3 from = sub(placed(at.rows, middle), seen.at);
  const float wide = std::max(half.x, half.z);
  if (!seen.hidden || wide < 0.6F || wide < 0.03F * std::sqrt(dot(from, from))) return void(std::copy(grown, grown + 4, rect));
  for (int k = 0; k < 4; k++)
    coverSeen(rect, vp, seen, at, {middle.x + (k & 1 ? 0.5F : -0.5F) * half.x, middle.y, middle.z + (k & 2 ? 0.5F : -0.5F) * half.z}, {half.x / 2, half.y, half.z / 2});
}

/** Picks the surfaces that get a picture: the water, and the mirrors that
 * fill most of the screen. */
void chooseMirrors(const Scene& sc, const M4& viewProj, const Eye& seen) {
  mirrorViews.clear();
  int room = std::clamp(sc.mirrors, 0, kMirrorPictures), doors = 0;
  const bool reflects = sc.reflections > 0 && room;
  // Waters by how high they stand: a picture shows one of them.
  constexpr size_t kWaters = 8;
  std::vector<MirrorView> waters;
  for (size_t d = 0; d < draws.size(); d++) {
    const Draw& q = draws[d];
    if (q.material != Material::Mirror && q.material != Material::Water) continue;
    if (!reflects && !q.through) continue;
    const Mesh& m = meshes[static_cast<size_t>(q.mesh)];
    const auto& list = groups[static_cast<size_t>(q.instances)].list;
    for (size_t i = 0; i < list.size(); i++) {
      const Instance& at = list[i];
      if (!inside(seen.sides, m, at) || (seen.hidden && behind(*seen.hidden, at, m, 0))) continue;
      const V3 centre = placed(at.rows, m.centre);
      if (q.material == Material::Water) {
        if (inTub(q.surface)) continue;  // a tub has no picture of its own
        if (q.mesh == seaMesh[1] && q.mesh >= 0) continue;  // from far inland the sky's colours do
        if (m.radius < 2 || (m.parts.empty() && m.half.y >= 0.01F)) continue;  // the shade of a fish is no water
        const auto at_ = [&](float high) -> MirrorView* {
          if (seen.at.y <= high + 0.02F) return nullptr;
          auto w = std::find_if(waters.begin(), waters.end(), [&](const MirrorView& v) { return std::fabs(v.high - high) < 0.05F; });
          if (w == waters.end()) {
            if (waters.size() == kWaters) return nullptr;
            w = waters.insert(w, MirrorView{});
            w->water = true, w->high = high;
          }
          return &*w;
        };
        if (m.parts.empty())
          if (MirrorView* w = at_(centre.y)) cover(w->rect, viewProj, m, at);
        // Piece by piece: a river's box is mostly land, and one sheet may hold
        // a lake and the river that runs down to it. What slopes shows the sky.
        for (const auto& [middle, half] : m.parts)
          if (MirrorView* w = at_(placed(at.rows, middle).y)) coverSeen(w->rect, viewProj, seen, at, middle, half);
        continue;
      }
      if (!m.flat) continue;
      const float* r = at.rows;
      const V3 n = unit({r[0] * m.facing.x + r[1] * m.facing.y + r[2] * m.facing.z, r[4] * m.facing.x + r[5] * m.facing.y + r[6] * m.facing.z,
                         r[8] * m.facing.x + r[9] * m.facing.y + r[10] * m.facing.z});
      MirrorView v;
      v.plane[0] = n.x, v.plane[1] = n.y, v.plane[2] = n.z, v.plane[3] = -dot(n, centre);
      if (over(v.plane, seen.at) < 0.02F) continue;  // seen from behind
      cover(v.rect, viewProj, m, at);
      v.draw = d, v.instance = i;
      // Without its picture a mirror looks broken, water only plain, and a
      // doorway leads nowhere: that one gets its picture first.
      v.door = q.through;
      v.worth = (q.through ? 1000 : 3) * (v.rect[2] - v.rect[0]) * (v.rect[3] - v.rect[1]);
      if (v.worth > (q.through ? 0.0F : 0.002F)) mirrorViews.push_back(v), doors += q.through;
    }
  }
  // As many as sizeMirrors() makes: with reflections off, one for a doorway.
  if (!reflects) room = doors ? 1 : 0;
  for (MirrorView& w : waters) {
    if (w.rect[2] <= w.rect[0]) continue;
    w.plane[1] = 1, w.plane[3] = -w.high;
    w.worth = (w.rect[2] - w.rect[0]) * (w.rect[3] - w.rect[1]);
    if (w.worth > 0.002F) mirrorViews.push_back(w);
  }
  std::stable_sort(mirrorViews.begin(), mirrorViews.end(), [](const auto& a, const auto& b) { return a.worth > b.worth; });
  if (mirrorViews.size() > static_cast<size_t>(room)) mirrorViews.resize(static_cast<size_t>(room));
  for (MirrorView& v : mirrorViews) {
    if (v.door) {
      const float* to = draws[v.draw].leads;
      v.viewProj = mul(viewProj, back(to)), v.eye = placed(to, seen.at);
      // Out there it is what lies behind the doorway that is seen.
      const V3 n{v.plane[0], v.plane[1], v.plane[2]}, at = placed(to, {-n.x * v.plane[3], -n.y * v.plane[3], -n.z * v.plane[3]});
      const V3 out{-(to[0] * n.x + to[1] * n.y + to[2] * n.z), -(to[4] * n.x + to[5] * n.y + to[6] * n.z), -(to[8] * n.x + to[9] * n.y + to[10] * n.z)};
      v.plane[0] = out.x, v.plane[1] = out.y, v.plane[2] = out.z, v.plane[3] = -dot(out, at) - 0.002F;
      continue;
    }
    v.viewProj = mul(viewProj, reflection(v.plane));
    const float far = 2 * over(v.plane, seen.at);
    v.eye = {seen.at.x - far * v.plane[0], seen.at.y - far * v.plane[1], seen.at.z - far * v.plane[2]};
    // Waves and bumps look a little past the edge.
    const float more = v.water ? 0.16F : 0.05F;
    for (int k = 0; k < 2; k++) v.rect[k] = std::max(v.rect[k] - more, -1.0F), v.rect[k + 2] = std::min(v.rect[k + 2] + more, 1.0F);
    // What stands in the water goes on a little below its surface.
    v.plane[3] += v.water ? 0.04F : -0.004F;
  }
}

// The picture of all that lies round the player, for curved shiny things: a
// cube, one side of it new with every picture. It counts once all six are there.
struct Round {
  V3 at{};
  int done = 0, next = 0;
  float much = 0, before = 0;
};
Round allRound;

MirrorView lookRound(const Scene& sc) {
  // From the middle of the player's body: what is near enough to be the player
  // isn't drawn, or it would hide everything else.
  constexpr float kUp = 1.1F, kNear = 0.6F;
  Round& r = allRound;
  const V3 at{sc.player[0], sc.player[1] + kUp, sc.player[2]}, went = sub(at, r.at);
  if (dot(went, went) > 25) r.done = 0, r.much = 0;  // somewhere else all at once
  r.at = at;
  MirrorView v;
  v.side = r.next, r.next = (r.next + 1) % 6;
  // As the card looks sides up: which way is right, up and forward in each.
  constexpr float kSides[6][3][3] = {{{0, 0, -1}, {0, 1, 0}, {1, 0, 0}}, {{0, 0, 1}, {0, 1, 0}, {-1, 0, 0}}, {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},
                                     {{1, 0, 0}, {0, 0, 1}, {0, -1, 0}}, {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}},  {{-1, 0, 0}, {0, 1, 0}, {0, 0, -1}}};
  const auto& s = kSides[v.side];
  std::memset(v.viewProj.m, 0, sizeof(v.viewProj.m));
  constexpr int kRow[3] = {0, 1, 3};
  for (int k = 0; k < 3; k++) {
    for (int c = 0; c < 3; c++) v.viewProj.m[c * 4 + kRow[k]] = s[k][c];
    v.viewProj.m[12 + kRow[k]] = -(s[k][0] * at.x + s[k][1] * at.y + s[k][2] * at.z);
  }
  v.viewProj.m[14] = kNear;
  v.eye = at, v.draw = static_cast<size_t>(-1);
  v.rect[0] = v.rect[1] = -1, v.rect[2] = v.rect[3] = 1;
  v.w = v.h = sc.around;
  return v;
}

}  // namespace
}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
