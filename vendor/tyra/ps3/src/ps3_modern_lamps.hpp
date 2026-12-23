/*
# TyraX PS3 target - lamps that throw shadows (Scene::lampShadows) and light up
# the mist (Scene::beams).
# Licensed under Apache License 2.0
#
# The PC asks for a lamp's shadow while it colours a dot. Here lamps are worked
# out for each corner of a mesh, so the shadows are taken off afterwards, over
# the finished 3D: ps3_m_lamp_shade.fcg works out how much of all the light on a
# spot comes from lamps that can't see it, and ps3_m_light.fcg takes that away.
# Which lamps, and which of their six sides are drawn anew: the PC's own
# pc_modern_lamp_shade.hpp. Included by ps3_modern.cpp only.
*/
#pragma once

constexpr int kLampTile = 256, kLampsShaded = 4;  // dots a side of a box; half the PC's, 3 MB for all
struct LampPass {
  LampShades shades;
  TyraPs3::TextureImage map;
  std::vector<float> all;  // eight numbers a lamp, as LampMap has them
  float last = 0;
  struct Caster {
    size_t draw;
    const Instance* at;
    int mesh;
    V3 middle;
    float radius;
    u64 print;
  };
  std::vector<Caster> near[LampShades::kMost];

  static u64 mix(u64 h, u64 v) {
    h = (h ^ v) * 0x9E3779B97F4A7C15ULL;
    return h ^ h >> 29;
  }
  // Is this spot within the box round a thing? A lantern is not in its own way.
  static bool holds(const Instance& at, const Mesh& m, const float spot[3]) {
    const float *r = at.rows, centre[3] = {m.centre.x, m.centre.y, m.centre.z}, half[3] = {m.half.x, m.half.y, m.half.z};
    for (int k = 0; k < 3; k++) {
      float along = 0, size = 0;
      for (int q = 0; q < 3; q++) along += r[q * 4 + k] * (spot[q] - r[q * 4 + 3]), size += r[q * 4 + k] * r[q * 4 + k];
      size = std::max(size, 1e-6F);
      if (std::fabs(along / size - centre[k]) > half[k] + 0.02F / std::sqrt(size)) return false;
    }
    return true;
  }
  // Long and thin, whatever its length: a street lamp's post with its head.
  static bool slim(const Instance& at, const Mesh& m) {
    const float *r = at.rows, half[3] = {m.half.x, m.half.y, m.half.z};
    float side[3];
    for (int k = 0; k < 3; k++) side[k] = 2 * half[k] * std::sqrt(r[k] * r[k] + r[k + 4] * r[k + 4] + r[k + 8] * r[k + 8]);
    std::sort(side, side + 3);
    return side[1] < 1.6F && side[2] < 12;
  }
  static float shines(const float* l) {
    float part = lampDusk;
    for (const Shut& s : shut) {
      const V3 to = sub({l[0], l[1], l[2]}, s.at);
      if (dot(to, to) < (s.reach + l[3]) * (s.reach + l[3])) part = std::max(part, s.how);
    }
    return part;
  }

  void gather() {
    for (auto& n : near) n.clear();
    for (size_t n = 0; n < draws.size(); n++) {
      const Draw& d = draws[n];
      if (d.mesh < 0 || d.instances < 0 || !castsShadow(d) || d.material == Material::Land || d.material == Material::Terrain) continue;
      const Mesh& whole = meshes[d.mesh];
      if (!whole.count || whole.stand) continue;
      const Group& g = groups[d.instances];
      const float room = (std::sqrt(dot(whole.centre, whole.centre)) + whole.radius) * g.biggest;
      int ask[LampShades::kMost], asks = 0;
      for (int k = 0; k < LampShades::kMost; k++) {
        const auto& s = shades.slots[k];
        if (s.lamp < 0) continue;
        const V3 to = sub(g.centre, {s.at[0], s.at[1], s.at[2]});
        const float far = s.reach + g.radius + room;
        if (g.radius < 0 || dot(to, to) < far * far) ask[asks++] = k;
      }
      if (!asks) continue;
      for (const Instance& at : g.list) {
        Caster one{n, &at, d.mesh, {}, -1, 0};
        for (int q = 0; q < asks; q++) {
          const auto& s = shades.slots[ask[q]];
          // Its own place first, which is quick: groups can be large.
          const float x = at.rows[3] - s.at[0], z = at.rows[11] - s.at[2], reach = s.reach + room;
          if (x * x + z * z >= reach * reach) continue;
          if (one.radius < 0) one.middle = placed(at, whole.centre), one.radius = whole.radius * sizeOf(at);
          const V3 to = sub(one.middle, {s.at[0], s.at[1], s.at[2]});
          const float far = s.reach + one.radius;
          if (dot(to, to) >= far * far) continue;
          if (d.skin < 0 && (one.radius < 1.5F || slim(at, whole)) && holds(at, whole, s.at)) continue;
          if (!one.print) {
            // Simpler shapes will do, and for bodies, which move all the time,
            // simpler ones still.
            for (int k = 0; k < (d.skin >= 0 ? 2 : 1); k++)
              if (d.lod[k].mesh >= 0 && meshes[d.lod[k].mesh].count && !meshes[d.lod[k].mesh].stand) one.mesh = d.lod[k].mesh;
            u64 h = mix(7, static_cast<u64>(one.mesh));
            u32 word[12];
            std::memcpy(word, at.rows, sizeof(word));
            for (const u32 w : word) h = mix(h, w);
            one.print = (d.skin >= 0 ? mix(h, pictureNumber) : h) | 1;  // whoever has joints moves
          }
          near[ask[q]].push_back(one);
        }
      }
    }
  }

  /** Chooses the lamps and draws what is new of their shadows. */
  void draw(const Scene& sc, const Eye& eye) {
    #ifdef TYRA_XBOX360  // not yet: its sheets can't be drawn into in parts
    const int most = 0;
#else
    const int most = std::clamp(sc.lampShadows, 0, kLampsShaded);
#endif
    all.clear();
    if (most || shades.inUse())
      for (const Lamp& l : lampsNow) all.insert(all.end(), {l.at[0], l.at[1], l.at[2], 1 / std::sqrt(l.at[3]), l.color[0], l.color[1], l.color[2], 0});
    const float dt = std::clamp(sc.time - last, 0.0F, 0.1F);
    last = sc.time;
    shades.choose(all, sc.eye, most, dt, [&](int lamp) { return shines(&all[static_cast<size_t>(lamp) * 8]); },
                  [&](const float* at, float reach) { return within(eye.sides, {at[0], at[1], at[2]}, reach); });
    if (std::none_of(std::begin(shades.slots), std::end(shades.slots), [](const auto& s) { return s.lamp >= 0; })) return;
    if (!map.memory) {
      map.width = kLampTile * kLampsShaded, map.height = kLampTile * LampShades::kSides, map.pitch = static_cast<u32>(map.width) * 2;
      map.memory = sheetMemory(map.pitch * static_cast<u32>(map.height), &map.offset);
      map.linear = map.compare = true, map.format = GCM_TEXTURE_FORMAT_DEPTH16;
      if (!map.memory) return;
    }
    gather();
    static u64 now[LampShades::kMost][LampShades::kSides];
    for (int k = 0; k < LampShades::kMost; k++)
      for (int q = 0; q < LampShades::kSides; q++) {
        now[k][q] = 1;
        for (const Caster& c : near[k])
          if (LampShades::inSide(q, shades.slots[k].at, &c.middle.x, c.radius)) now[k][q] = mix(now[k][q], c.print);
      }
    const auto& jobs = shades.todo(now, std::max(sc.lampSides, 1));
    counted.lampSides = static_cast<int>(jobs.size()), counted.lampShadows = shades.inUse();
    if (jobs.empty()) return;
#ifndef TYRA_XBOX360
    drawInto(map);
    gcmContextData* g = gpu();
    for (const auto& j : jobs) {
      const auto& s = shades.slots[j.slot];
      const int x = j.slot * kLampTile, y = j.side * kLampTile;
      const float half = kLampTile * 0.5F, scale[4] = {half, half, 1, 0}, offset[4] = {static_cast<float>(x) + half, static_cast<float>(y) + half, 0, 0};
      rsxSetViewport(g, static_cast<u16>(x), static_cast<u16>(y), kLampTile, kLampTile, 0.0F, 1.0F, scale, offset);
      rsxSetScissor(g, static_cast<u16>(x), static_cast<u16>(y), kLampTile, kLampTile);
      rsxSetClearDepthStencil(g, 0xffffff00);
      rsxClearSurface(g, GCM_CLEAR_Z);
      // One side of a box: near / distance straight ahead, 1 - that is the depth.
      const int a = j.side / 2, b = (a + 1) % 3, c = (a + 2) % 3;
      const float way = j.side % 2 ? -1.0F : 1.0F;
      std::memset(told.view, 0, sizeof(told.view));
      told.view[b] = told.view[4 + c] = 1 / LampShades::kEdge, told.view[3] = -s.at[b] / LampShades::kEdge, told.view[7] = -s.at[c] / LampShades::kEdge;
      told.view[8 + a] = told.view[12 + a] = way, told.view[15] = -way * s.at[a], told.view[11] = told.view[15] - LampShades::kNear;
      vertexNow = nullptr, fragmentNow = nullptr, meshNow = nullptr;
      size_t before = ~static_cast<size_t>(0);
      const VertexSide* v = nullptr;
      const Mesh* m = nullptr;
      for (const Caster& one : near[j.slot]) {
        if (!LampShades::inSide(j.side, s.at, &one.middle.x, one.radius)) continue;
        if (one.draw != before) {
          before = one.draw;
          const Draw& d = draws[one.draw];
          m = &meshes[one.mesh];
          const bool skinned = d.skin >= 0 && m->skin;
          const VertexKind kind = skinned ? kShadowSkin : kShadow;
          v = &vertexSide[kind], useVertex(kind);
          const float how[4] = {d.wind, 0, 0, 0};
          v->set(v->kind, how);
          if (skinned) giveSkin(*v, d.skin);
          const int color = d.surface >= 0 ? surfaces[d.surface].color : d.texture;
          const bool leaves = d.material == Material::Leaves, holes = !leaves && color >= 0 && pictures[color].holes;
          useFragment(leaves ? kLeafHoles : holes ? kHoles : kNone);
          if (leaves || holes) TyraPs3::bindTexture(0, leaves ? leafSheet : pictureOf(color), false, false);
          bindMesh(*m, skinned, true);
        }
        v->set(v->row, one.at->rows, 3), drawMesh(*m);
      }
    }
#endif
  }
} lampPass;

// For the passes over the picture.
LampsShown lampsShown(V3 eye, V3 forward, const Eye& view) {
  LampsShown to;
  to.map = &lampPass.map;
  std::memset(to.at, 0, sizeof(to.at)), std::memset(to.color, 0, sizeof(to.color));
  for (auto& a : to.at) a[1] = -1000, a[3] = 1;
  std::vector<bool> taken(lampsNow.size());
  const auto put = [&](size_t lamp, int place, float strong) {
    const Lamp& l = lampsNow[lamp];
    const float whole[4] = {l.at[0], l.at[1], l.at[2], 1 / std::sqrt(l.at[3])}, part = std::max(LampPass::shines(whole), 0.01F);
    std::memcpy(to.at[place], l.at, 16), to.at[place][3] = l.at[3] / (part * part);
    std::memcpy(to.color[place], l.color, 12), to.color[place][3] = strong, taken[lamp] = true;
  };
  for (int k = 0; k < kLampsShaded && lampPass.map.memory; k++) {
    const auto& s = lampPass.shades.slots[k];
    if (s.lamp < 0 || s.strong <= 0 || !lampPass.map.memory || static_cast<size_t>(s.lamp) >= lampsNow.size()) continue;
    put(static_cast<size_t>(s.lamp), k, s.strong), to.shaded++;
  }
  static std::vector<std::pair<float, size_t>> order;
  order.clear();
  const V3 spot{eye.x + forward.x * 6, eye.y + forward.y * 6, eye.z + forward.z * 6};
  for (size_t k = 0; k < lampsNow.size(); k++) {
    const V3 at{lampsNow[k].at[0], lampsNow[k].at[1], lampsNow[k].at[2]}, away = sub(at, spot);
    if (!taken[k] && within(view.sides, at, 1 / std::sqrt(lampsNow[k].at[3]))) order.push_back({dot(away, away), k});
  }
  std::sort(order.begin(), order.end());
  to.many = to.shaded;
  for (size_t k = 0; k < order.size(); k++) {
    // A free place among the first four holds a lamp without shadows.
    int place = 0;
    while (place < 8 && to.at[place][1] != -1000) place++;
    if (place == 8) break;
    put(order[k].second, place, 0), to.many++;
  }
  return to;
}
