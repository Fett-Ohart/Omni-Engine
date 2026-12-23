/*
# TyraX PS3 target - what stands behind hills and walls isn't drawn: hide() and
# makeHider() of pc_modern.hpp, with the PC's own depth picture
# (pc_modern_hide.hpp) at a smaller size. The main processor draws it before
# anything else is chosen. Included by ps3_modern.cpp only.
# Licensed under Apache License 2.0
*/
#pragma once

// The hiders in view that are large enough to hide something, the largest to the
// eye first, and no more of them than kMostHiding triangles: of 13500 in a
// village the 1500 that this leaves on the screen hide nine tenths of what all
// of them would, in a ninth of the time.
constexpr size_t kMostHiding = 3000;
struct HiderNow {
  const Hider* shape;
  const float* rows;
  float size;  // to the eye, squared
};
std::vector<HiderNow> hidersNow;
void findHiders(const Eye& eye) {
  hidersNow.clear();
  for (const auto& [shape, where] : hiding) {
    const Hider& h = hiders[static_cast<size_t>(shape)];
    for (const Instance& at : groups[static_cast<size_t>(where)].list) {
      const V3 c = placed(at, h.centre), to = sub(c, eye.at);
      const float radius = h.radius * sizeOf(at);
      if (!within(eye.sides, c, radius) || radius * radius < 0.0004F * dot(to, to)) continue;
      hidersNow.push_back({&h, at.rows, radius * radius / (dot(to, to) + 1)});
    }
  }
  std::sort(hidersNow.begin(), hidersNow.end(), [](const HiderNow& a, const HiderNow& b) { return a.size > b.size; });
  size_t room = kMostHiding * 3;
  std::erase_if(hidersNow, [&](const HiderNow& h) {
    if (h.shape->triangles.size() > room) return true;
    return room -= h.shape->triangles.size(), false;
  });
}
void drawHiders(const M4& viewProj) {
  const u64 from = sysGetSystemTime();
  hidden.begin(viewProj.m);
  for (const HiderNow& h : hidersNow) hidden.add(h.shape->points, h.shape->triangles, h.rows);
  hidden.finish();
  counted.hideMs = static_cast<float>(sysGetSystemTime() - from) / 1000;
}

// A box round a thing in all its shapes, about the middle of the first: far
// trees have fewer, bigger leaves.
V3 boxOf(const Draw& d, const Mesh& whole) {
  V3 half = whole.half;
  for (const auto& l : d.lod)
    if (l.mesh >= 0 && meshes[l.mesh].count) {
      const Mesh& q = meshes[l.mesh];
      const V3 off = sub(q.centre, whole.centre);
      half = {std::max(half.x, std::fabs(off.x) + q.half.x), std::max(half.y, std::fabs(off.y) + q.half.y), std::max(half.z, std::fabs(off.z) + q.half.z)};
    }
  if (d.skin < 0) return half;
  const float most = whole.radius * 1.6F;  // joints move a body out of its box
  return {most, most, most};
}
bool behind(const HidePicture& h, const Group& g, const Mesh& m, const V3& box) {
  const float room = (std::sqrt(dot(m.centre, m.centre)) + std::sqrt(dot(box, box))) * g.biggest + 0.5F;
  const float half[3] = {g.half.x + room, g.half.y + room, g.half.z + room};
  constexpr float still[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
  return h.hides(&g.centre.x, half, still);
}
// Wind bends a thing out of its box; that much is in metres of the world.
bool behind(const HidePicture& h, const Instance& at, float size, const Mesh& m, const V3& box, float wind) {
  const float room = (wind > 0.01F ? 0.5F : 0.02F) / std::max(size, 1e-3F);
  const float half[3] = {box.x + room, box.y + room, box.z + room};
  return h.hides(&m.centre.x, half, at.rows);
}
