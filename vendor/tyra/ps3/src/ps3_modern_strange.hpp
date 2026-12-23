/*
# TyraX PS3 target - skies of another world in the modern look (Scene::other),
# after modern_sky.frag. The PC works out bands, whirls, plates, pillars and the
# ring for every dot of the sky; here the processor finds where each of them
# stands and the chip draws only its dots, over the sky and with a program of
# its own. The usual clouds lie in the sky already, so whirls, plates and
# pillars stand before them, where the PC has them behind. Only ps3_modern.cpp
# includes this.
# Licensed under Apache License 2.0
*/
#pragma once

struct Strange {
  bool any = false;
  float veins[4] = {}, ring[4] = {}, charge[4] = {}, mid[4] = {0, 0, 0, 1};  // as the shaders want them
  float whirls = 0, plates = 0, towers = 0, planet = 0, ringWide = 1;
  float shade[3] = {1, 1, 1};
  V3 disc{0, 1, 0};
  float storm = 0;
} strange;

/** What the PC's render() does with Scene::other: the hour's colours, and what stands in the sky. */
void strangeSky(const Scene& sc, Hour& now) {
  const OtherSky& o = sc.other;
  static bool told_ = false;
  if (rainTurned || banksTurned) told_ = false;
  strange = {};
  if (o.part > 0) {
    const auto to01 = [](float v) { return std::clamp(v, 0.0F, 1.0F); };
    // As bright as this hour is beside a fine afternoon; dusk keeps some of its red.
    static const Hour kFine = skyAt(15.5F, 0);
    const auto grey = [](const float* c) { return 0.25F * c[0] + 0.55F * c[1] + 0.20F * c[2]; };
    const float part = to01(o.part), clear = 1 - to01(sc.clouds);
    const float how = part * (now.day > 0 ? 0.60F + 0.40F * now.day : 1.0F) * (1 - 0.35F * to01(sc.clouds)), much = how * (now.day + (1 - now.day) * to01(o.nights));
    const float bright = grey(now.horizon) / grey(kFine.horizon);
    const auto turns = [&](float* c, const float* to, const float* fine) {
      const float k = grey(c) / grey(fine);
      for (int e = 0; e < 3; e++) c[e] += (to[e] * k - c[e]) * much;
    };
    if (o.mid[0] >= 0)
      for (int c = 0; c < 3; c++) strange.mid[c] = (o.mid[c] - 0.5F * (o.top[c] + o.low[c])) * bright * much;
    turns(now.top, o.top, kFine.top), turns(now.horizon, o.low, kFine.horizon), turns(now.cloud, o.cloud, kFine.cloud);
    for (int c = 0; c < 3; c++) {
      now.light[c] *= 1 + (o.sun[c] - 1) * much, strange.shade[c] = 1 + (o.shade[c] - 1) * much;
      strange.veins[c] = o.vein[c] * bright, strange.ring[c] = o.ringColor[c] * (0.12F + 1.15F * bright), strange.charge[c] = o.charge[c];
    }
    strange.veins[3] = to01(o.veins) * how * clear, strange.ring[3] = to01(o.ring) * part * clear, strange.charge[3] = to01(o.charged) * part;
    strange.whirls = to01(o.spirals) * part * clear, strange.plates = to01(o.plates) * part * clear, strange.towers = to01(o.towers) * part * clear;
    strange.planet = to01(o.planet) * part * clear, strange.ringWide = std::clamp(o.ringWide, 0.03F, 1.0F);
    // Where the sky has clouds of its own kind, few of the usual ones.
    strange.mid[3] = std::max(1 - 2.6F * std::max({strange.whirls, strange.plates, strange.towers, strange.ring[3] * strange.ringWide * 0.45F}), 0.0F);
    strange.any = strange.veins[3] + strange.ring[3] + strange.whirls + strange.plates + strange.towers + strange.planet > 0;
  }
  if (o.part <= 0 && told_) return;
  told_ = o.part <= 0;
  // The water, the leaves and the sand of such a world.
  const float part = std::clamp(o.part, 0.0F, 1.0F);
  const auto four = [&](const float* c, float much) { return std::array<float, 4>{c[0], c[1], c[2], std::clamp(much, 0.0F, 1.0F) * part}; };
  const auto deep = four(o.deep, o.water);
  auto glow = four(o.glowing, o.glow);
  glow[3] *= 1 - 0.35F * now.day;
  for (int k : {kWater, kSea}) fragmentSide[k].set("uOwn", deep.data()), fragmentSide[k].set("uGlows", glow.data());
  const auto sand = four(o.sand, o.sandy);
  for (int k : {kLand, kSpecialLand}) fragmentSide[k].set("uSand", sand.data());
  const auto first = four(o.leaves[0], o.leafy), second = four(o.leaves[1], 0), third = four(o.leaves[2], 0);
  for (int k : {kLeaves, kSpecialLeaves}) fragmentSide[k].set("uGrove", first.data()), fragmentSide[k].set("uGrove2", second.data()), fragmentSide[k].set("uGrove3", third.data());
  for (int k : {kSky, kSkyDay, kSkyNight, kVeins, kRing, kPlanet}) fragmentSide[k].set("uMid", strange.mid);
  for (int k : {kRing, kPlanet}) {
    float ring[4] = {strange.ring[0], strange.ring[1], strange.ring[2], k == kRing ? strange.ring[3] : strange.planet};
    fragmentSide[k].set("uRing", ring);
  }
  fragmentSide[kVeins].set("uVeins", strange.veins), fragmentSide[kPillar].set("uCharge", strange.charge);
  if (strange.towers > 0) makeHeaps();
}

/** Torn storm clouds and lightning in them, as render() on PC: a dark ceiling,
 * brighter only where it lets light in. After the moons have changed `now`. */
void stormSky(const Scene& sc, Hour& now) {
  const auto to01 = [](float v) { return std::clamp(v, 0.0F, 1.0F); };
  const float torn = to01(sc.storm), flash = to01(sc.flash[3]);
  strange.storm = torn;
  if (torn <= 0 && flash <= 0) return;
  constexpr float kFlash[3] = {0.30F, 0.38F, 0.60F};
  for (int c = 0; c < 3; c++) {
    now.top[c] = now.top[c] * (1 - 0.62F * torn) + kFlash[c] * 0.5F * flash, now.horizon[c] = now.horizon[c] * (1 - 0.42F * torn) + kFlash[c] * 0.4F * flash;
    now.cloud[c] *= 1 - 0.15F * torn, now.light[c] *= 1 - 0.35F * torn, strange.mid[c] *= 1 - torn;
  }
  if (sc.other.part > 0)
    for (int k : {kSky, kSkyDay, kSkyNight}) fragmentSide[k].set("uMid", strange.mid);
}
void tellStorm(const Scene& sc, const Hour& now, const V3& sun) {
  if (strange.storm <= 0) return;
  strange.any = true;
  const bool blows = sc.wind[0] != 0 || sc.wind[1] != 0;
  const float gone[2] = {blows ? sc.blown[0] : 6.6F * sc.time, blows ? sc.blown[1] : 3.6F * sc.time}, wide = std::hypot(sc.gap[0], sc.gap[1]);
  const V3 to = unit(wide > 0.01F ? V3{sc.gap[0] / wide, 0.24F, sc.gap[1] / wide} : V3{sun.x, 0.24F * std::max(0.1F, std::hypot(sun.x, sun.z)), sun.z}), at = unit({sc.flash[0], sc.flash[1] + 1e-4F, sc.flash[2]});
  const float drift[4] = {std::fmod(gone[0] * 0.0009F + sc.time * 0.004F, 640.0F), std::fmod(gone[1] * 0.0009F + sc.time * 0.002F, 640.0F), std::clamp(sc.mist * 2, 0.0F, 1.0F), strange.storm};
  const float gap[4] = {to.x, to.y, to.z, strange.storm * now.day}, flash[4] = {at.x, at.y, at.z, std::clamp(sc.flash[3], 0.0F, 1.0F)};
  fragmentSide[kStorm].set("uStorm", drift), fragmentSide[kStorm].set("uGap", gap), fragmentSide[kStorm].set("uFlash", flash);
}

/** Over the sky, seen as drawSky() was told. */
void drawStrange(V3 forward, V3 right, V3 up, float tanX, float tanY) {
  if (!strange.any) return;
  gcmContextData* g = gpu();
  struct Corner {
    float at[4], way[4], first[4], second[4];
  };
  static std::vector<Corner> corners;
  // What stands in the sky only changes with the sky, so where its corners are
  // is worked out once and not for every picture and mirror.
  struct Piece {
    V3 at[4];
    float first[4], second[4];
  };
  struct Kept {
    float of = -1;  // what it was made for
    std::vector<Piece> pieces;
  };
  static std::vector<Piece>* making;
  const V3 across{right.x / tanX, right.y / tanX, right.z / tanX}, upward{up.x / tanY, up.y / tanY, up.z / tanY};
  const auto seenAt = [&](V3 w, float* at) { at[0] = dot(w, across), at[1] = dot(w, upward), at[3] = dot(w, forward); };
  const auto corner = [&](V3 w, const float* first, const float* second) {
    Corner c;
    seenAt(w, c.at), c.at[2] = c.at[3] * 0.99999F;
    c.way[0] = w.x, c.way[1] = w.y, c.way[2] = w.z, c.way[3] = 0;
    std::memcpy(c.first, first, 16), std::memcpy(c.second, second, 16);
    return c;
  };
  // A piece small enough to be flat, unless it lies outside of the picture.
  const auto piece = [&](const V3 (&w)[4], const float* first, const float* second) {
    float a[4][4];
    for (int k = 0; k < 4; k++)
      if (seenAt(w[k], a[k]); a[k][3] < 0.02F) return;
    for (int side = 0; side < 2; side++) {
      const auto past = [&](float way) { return a[0][side] * way > a[0][3] && a[1][side] * way > a[1][3] && a[2][side] * way > a[2][3] && a[3][side] * way > a[3][3]; };
      if (past(1) || past(-1)) return;
    }
    for (int k = 0; k < 4; k++) corners.push_back(corner(w[k], first, second));
  };
  const auto draw = [&](FragmentKind kind) {
    if (corners.empty()) return;
    u32 offset = 0;
    const u32 many = static_cast<u32>(corners.size());
    if (void* to = TyraPs3::stream(many * sizeof(Corner), &offset)) {
      std::memcpy(to, corners.data(), many * sizeof(Corner));
      useFragment(kind);
      constexpr int kSlots[4] = {GCM_VERTEX_ATTRIB_POS, GCM_VERTEX_ATTRIB_TEX0, GCM_VERTEX_ATTRIB_TEX1, GCM_VERTEX_ATTRIB_TEX2};
      for (int k = 0; k < 4; k++) TyraPs3::bindVec4(kSlots[k], offset + static_cast<u32>(k) * 16, sizeof(Corner));
      rsxInvalidateVertexCache(g);
      rsxDrawVertexArray(g, GCM_TYPE_QUADS, 0, many);
      counted.triangles += many / 2;
    }
    corners.clear();
  };
  const auto keep = [](const V3 (&w)[4], const float* first, const float* second) {
    Piece& p = making->emplace_back();
    std::copy_n(w, 4, p.at), std::memcpy(p.first, first, 16), std::memcpy(p.second, second, 16);
  };
  const auto standing = [&](FragmentKind kind, Kept& kept, float of, const auto& make) {
    if (kept.of != of) kept.of = of, kept.pieces.clear(), making = &kept.pieces, make();
    for (const Piece& p : kept.pieces) piece(p.at, p.first, p.second);
    draw(kind);
  };
  const auto round = [](float turn, float y) {  // the way round the horizon as atan2(x, z) / 2 pi + 0.5
    const float a = (turn - 0.5F) * 6.2831853F, h = std::sqrt(std::max(1 - y * y, 0.0F));
    return V3{std::sin(a) * h, y, std::cos(a) * h};
  };
  const auto wall = [&](float from, float to, float low, float high, int across, int tall, const float* first, const float* second) {
    for (int x = 0; x < across; x++)
      for (int y = 0; y < tall; y++) {
        const auto at = [&](int i, int j) { return round(from + (to - from) * static_cast<float>(i) / static_cast<float>(across), low + (high - low) * static_cast<float>(j) / static_cast<float>(tall)); };
        keep({at(x, y), at(x + 1, y), at(x + 1, y + 1), at(x, y + 1)}, first, second);
      }
  };
  constexpr float kNone[4] = {};

  for (int at : kAll) TyraPs3::unbind(at);
  meshNow = nullptr;
  useVertex(kStrangeV);
  rsxSetBlendEnable(g, GCM_TRUE);
  rsxSetBlendFunc(g, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_ZERO, GCM_ONE);
  rsxSetBlendEquation(g, GCM_FUNC_ADD, GCM_FUNC_ADD);
  rsxSetDepthWriteEnable(g, GCM_FALSE);

  static Kept ring, whirls, towers, plates;
  if (strange.ring[3] > 0) standing(kRing, ring, strange.ringWide, [&] {
    constexpr V3 kPole{0.63885F, 0.74718F, -0.18325F};
    const V3 a = unit(cross(kPole, {0, 1, 0})), b = cross(kPole, a);
    const float wide = 0.115F * strange.ringWide, first[4] = {0.5F / wide, 0, 0, 0};
    const auto at = [&](int k, float off) {
      const float turn = static_cast<float>(k) * 6.2831853F / 64, h = std::sqrt(1 - off * off);
      return V3{kPole.x * off + (a.x * std::cos(turn) + b.x * std::sin(turn)) * h, kPole.y * off + (a.y * std::cos(turn) + b.y * std::sin(turn)) * h, kPole.z * off + (a.z * std::cos(turn) + b.z * std::sin(turn)) * h};
    };
    for (int k = 0; k < 64; k++) {
      const V3 w[4] = {at(k, -0.10F - wide - 0.002F), at(k + 1, -0.10F - wide - 0.002F), at(k + 1, -0.10F + wide + 0.002F), at(k, -0.10F + wide + 0.002F)};
      if (std::max({w[0].y, w[1].y, w[2].y, w[3].y}) > 0) keep(w, first, kNone);
    }
  });
  if (strange.planet > 0) {
    constexpr V3 kAt{-0.75621F, 0.40876F, -0.51095F}, kSide{-0.55986F, 0, 0.82859F};
    const V3 high = cross(kAt, kSide);
    const float first[4] = {dot(strange.disc, kSide), dot(strange.disc, high), 0, 0};
    const auto at = [&](float x, float y) { return V3{kAt.x + (kSide.x * x + high.x * y) * 0.12F, kAt.y + (kSide.y * x + high.y * y) * 0.12F, kAt.z + (kSide.z * x + high.z * y) * 0.12F}; };
    piece({at(-1, -1), at(1, -1), at(1, 1), at(-1, 1)}, first, kNone);
    draw(kPlanet);
  }
  const auto all = [&](FragmentKind kind) {  // the whole sky, as two triangles
    for (const auto& [x, y] : {std::pair{-1.0F, -1.0F}, {1.0F, -1.0F}, {1.0F, 1.0F}, {-1.0F, 1.0F}}) {
      const float sx = x * tanX, sy = y * tanY;
      corners.push_back(corner({forward.x + right.x * sx + up.x * sy, forward.y + right.y * sx + up.y * sy, forward.z + right.z * sx + up.z * sy}, kNone, kNone));
    }
    draw(kind);
  };
  if (strange.veins[3] > 0) all(kVeins);
  if (strange.whirls > 0) standing(kWhirl, whirls, strange.whirls, [&] {
    // Each has a square of the sky to itself: u = d.xz / (d.y + 0.2) * 0.95 + (0.3, 0.1).
    const auto way = [](float ux, float uz) {
      const float px = (ux - 0.3F) / 0.95F, pz = (uz - 0.1F) / 0.95F, q = px * px + pz * pz;
      const float y = (-0.2F * q + std::sqrt(std::max(0.04F * q * q - (1 + q) * (0.04F * q - 1), 0.0F))) / (1 + q);
      return V3{px * (y + 0.2F), y, pz * (y + 0.2F)};
    };
    for (int cz = -4; cz <= 4; cz++)
      for (int cx = -4; cx <= 4; cx++) {
        const auto h = [&](float more) { return hashAt(static_cast<float>(cx) + more, static_cast<float>(cz) + more); };
        const float r1 = h(2.3F), r2 = h(8.1F), r3 = h(15.9F), r4 = h(27.1F);
        if (r1 > 0.08F + 0.52F * strange.whirls) continue;
        const float big = 0.34F + 0.52F * r2 * r2 + 0.10F * r4, arms = r4 < 0.45F ? 2.0F : r4 < 0.8F ? 3.0F : 1.0F;
        const float first[4] = {static_cast<float>(cx) + 0.5F + 0.36F * (r2 - 0.5F), static_cast<float>(cz) + 0.5F + 0.36F * (r3 - 0.5F), big, 1 + 0.7F * r3};
        const float second[4] = {r4 * 6, (r3 < 0.5F ? 1.0F : -1.0F) * arms, mixed(5, 9, r3), r2 * 30};
        constexpr int kRound = 12, kOut = 4;
        const auto at = [&](int k, int out) {
          const float turn = static_cast<float>(k) * 6.2831853F / kRound, r = (1.25F * big * 1.035F + 0.07F) * static_cast<float>(out) / kOut;
          return way(first[0] + r * std::cos(turn), first[1] + r * std::sin(turn));
        };
        for (int k = 0; k < kRound; k++)
          for (int out = 0; out < kOut; out++) {
            const V3 w[4] = {at(k, out), at(k + 1, out), at(k + 1, out + 1), at(k, out + 1)};
            if (std::max({w[0].y, w[1].y, w[2].y, w[3].y}) > 0.05F) keep(w, first, second);
          }
      }
  });
  if (strange.towers > 0) TyraPs3::bindTexture(3, heapSheet, false, true), standing(kPillar, towers, strange.towers, [&] {
    for (int k = 0; k < 5; k++) {
      const float cell = static_cast<float>(k), r1 = hashAt(cell, 43), r2 = hashAt(cell, 47);
      if (r1 > 0.35F + 0.65F * strange.towers) continue;
      const float tall = 3.2F + 1.9F * r2, wide = 0.95F + 0.5F * r1, middle = (cell + 0.5F) * 8 + 3 * (r1 - 0.5F), reach = wide * 3.4F + 0.35F;
      const float first[4] = {middle, tall, wide, 0}, second[4] = {r1, r2, 0, 0};
      wall((middle - reach) / 40, (middle + reach) / 40, -0.004F, tall * 1.2F / 11, 8, 3, first, second);
    }
  });
  if (strange.plates > 0) standing(kPlates, plates, strange.plates, [&] {
    for (int k = 0; k < 17; k++) {
      const float cell = static_cast<float>(k), r1 = hashAt(cell, 3), r2 = hashAt(cell, 11);
      if (r1 > 0.35F + 0.60F * strange.plates) continue;
      const float middle = cell + 0.5F + 0.35F * (r2 - 0.5F), low = 0.09F + 0.20F * hashAt(cell, 21), first[4] = {middle, low, cell, 0};
      float second[4], top = 0;
      for (int n = 0; n < 4; n++) {
        const bool there = static_cast<float>(n) <= 1.5F + 2.6F * r2;
        second[n] = there ? hashAt(cell, 31 + static_cast<float>(n)) : -1;
        if (there) top = low + 0.046F * static_cast<float>(n) + 0.055F;
      }
      wall((middle - 0.95F) / 17, (middle + 0.95F) / 17, low - 0.045F, top, 4, 1, first, second);
    }
  });
  if (strange.storm > 0) all(kStorm);
  for (int at : kAll) TyraPs3::unbind(at);
  rsxSetBlendEnable(g, GCM_FALSE);
  rsxSetDepthWriteEnable(g, GCM_TRUE);
}
