/*
# TyraX PS3 target - the sea of the modern look (Scene::sea). As on PC it is one
# sheet that goes with the eye, fine near it and coarse far off, but only the
# part in front of the camera, and the main processor lifts its corners: the
# PS3's graphics chip cannot look up the land's height for each of them. The
# sums are those of vendor/tyra/pc/shaders/modern_sea.glsl: change both. Only
# ps3_modern.cpp includes this, after pc_modern_sea.hpp.
# Licensed under Apache License 2.0
*/
#pragma once

struct SeaCorner {
  float at[3], normal[3], uv[2];  // uv: how high as a part of the highest, how near to breaking
};
constexpr int kSeaColumns = 97;
constexpr float kSeaFirst = 0.5F, kSeaGrows = 1.05F, kSeaWaves = 300.0F;

/** 0..1..0 and so on by looking up: sin() for each corner takes too long here. */
struct SeaTable {
  static constexpr int kSteps = 1024;
  float sine[kSteps + 1], wave[kSteps + 1];
  SeaTable() {
    for (int k = 0; k <= kSteps; k++) sine[k] = std::sin(6.2831853F * static_cast<float>(k) / kSteps), wave[k] = std::exp(1.4F * (sine[k] - 1)) - 0.42F;
  }
  static float look(const float* from, float turns) {
    const float at = (turns - std::floor(turns)) * kSteps;
    const int k = static_cast<int>(at);
    return from[k] + (from[k + 1] - from[k]) * (at - static_cast<float>(k));
  }
};

int seaRings = 0;
std::vector<float> seaRing;    // how far out each one is
void* seaOrder = nullptr;      // which corners make which triangle: the farthest first
u32 seaOrderAt = 0, seaOrderMany = 0;

bool makeSeaSheet() {
  if (seaOrder) return true;
  seaRing = {0.05F};
  for (float step = kSeaFirst; seaRing.back() < 5000; step *= seaRing.back() < kSeaWaves ? kSeaGrows : 1.6F) seaRing.push_back(seaRing.back() + step);
  seaRing.push_back(9000), seaRing.push_back(20000);
  seaRings = static_cast<int>(seaRing.size());
  std::vector<u16> order;
  for (int r = seaRings - 1; r-- > 0;)
    for (int k = 0; k + 1 < kSeaColumns; k++) {
      const auto a = static_cast<u16>(r * kSeaColumns + k), b = static_cast<u16>(a + kSeaColumns);
      for (int e : {a + 0, a + 1, b + 0, a + 1, b + 1, b + 0}) order.push_back(static_cast<u16>(e));
    }
  const u32 bytes = static_cast<u32>(order.size() * sizeof(u16));
  seaOrder = cardMemory(bytes, &seaOrderAt, true);
  if (!seaOrder) return false;
  std::memcpy(seaOrder, order.data(), bytes);
  seaOrderMany = static_cast<u32>(order.size());
  return true;
}

// Rings of the sheet from one to another, each on its own: on the Xbox 360 the
// other processors take a share.
template <class F>
void seaShare(const F& rings) {
#ifdef TYRA_XBOX360
  constexpr int kShares = 8;
  struct Share {
    const F* rings;
    int from, to;
  } shares[kShares];
  TyraPs3::Spu::Batch batch;
  for (int k = 0; k < kShares; k++) {
    shares[k] = {&rings, seaRings * k / kShares, seaRings * (k + 1) / kShares};
    TyraPs3::Spu::call(batch, [](void* of) {
      const Share& s = *static_cast<const Share*>(of);
      (*s.rings)(s.from, s.to);
    }, &shares[k]);
  }
  TyraPs3::Spu::wait(batch);
#else
  rings(0, seaRings);
#endif
}

void drawSea(const Scene& sc, V3 forward, float tanY, float aspect) {
  const Scene::Sea& s = sc.sea;
  if (s.high <= 0) return;
  const float eyeX = sc.eye[0], eyeZ = sc.eye[2], past = seaPast(s, eyeX, eyeZ);
  if (past < -5000 || (past < -30 && forward.x * s.out[0] + forward.z * s.out[1] < -0.85F) || !makeSeaSheet()) return;
  u32 offset = 0;
  auto* const first = static_cast<SeaCorner*>(TyraPs3::stream(static_cast<u32>(seaRings * kSeaColumns) * sizeof(SeaCorner), &offset));
  if (!first) return;

  // How far to each side the camera sees, the picture's corners included.
  // Looking steeply up or down that is all round.
  const float level = std::hypot(forward.x, forward.z), wide = tanY * aspect, down = std::fabs(forward.y) + tanY * level;
  const float ahead = level - tanY * std::fabs(forward.y);
  const float half = ahead > 0.15F && down < 2 ? std::min(std::atan2(wide, ahead) + 0.06F, 3.1415927F) : 3.1415927F;
  const float middle = std::atan2(forward.z, forward.x);
  static float ways[kSeaColumns][2];
  for (int k = 0; k < kSeaColumns; k++) {
    const float a = middle + half * (2 * static_cast<float>(k) / (kSeaColumns - 1) - 1);
    ways[k][0] = std::cos(a), ways[k][1] = std::sin(a);
  }

  static const SeaTable table;
  constexpr float kTurn = 1 / 6.2831853F;
  const auto part = [](float a, float b, float v) {
    const float q = std::clamp((v - a) / (b - a), 0.0F, 1.0F);
    return q * q * (3 - 2 * q);
  };
  const float t = sc.time;
  float a[2];
  seaWays(s, a);
  const float side[2] = {-a[1], a[0]};
  // The four long ones: turned a little against each other.
  struct Wave {
    float x, z, start, size, from, to, nearer, farther;
  } waves[4];
  const float told4[4][8] = {{0, 34, 0, 0.62F, 1, 6, 170, 300}, {0.55F, 19, 1.7F, 0.36F, 0.7F, 3.5F, 90, 170}, {-0.42F, 11.3F, 4.1F, 0.20F, 0.4F, 2.2F, 55, 100}, {1.3F, 6.7F, 2.9F, 0.11F, 0.3F, 1.5F, 32, 60}};
  for (int k = 0; k < 4; k++) {
    const float* w = told4[k];
    const float n = std::sqrt(1 + w[0] * w[0]) * w[1], turn = w[0];
    const float run = std::sqrt(9.81F * 6.2831853F / w[1]) * t * kTurn;
    waves[k] = {(a[0] + side[0] * turn) / n, (a[1] + side[1] * turn) / n, w[2] * kTurn - (run - std::floor(run)), w[3], w[4], w[5], w[6], w[7]};
  }
  const float sets0 = t * 0.11F * kTurn, shore0 = 0.9F * t * kTurn;
  const float knows = groundSize * 0.45F, surely = groundSize * 0.38F;
  const auto deepAt = [&](float x, float z) {
    const float off = std::max(std::fabs(x - sc.player[0]), std::fabs(z - sc.player[2]));
    if (off >= knows) return 30.0F;
    const float deep = sc.water - groundAt(x, z);
    return off <= surely ? deep : mixed(deep, 30.0F, part(surely, knows, off));
  };

  static std::vector<float> high;
  high.resize(static_cast<size_t>(seaRings) * kSeaColumns);
  seaShare([&](int from, int end) {
  SeaCorner* to = first + from * kSeaColumns;
  for (int r = from; r < end; r++) {
    const float away = seaRing[r];
    float fades[4];
    for (int k = 0; k < 4; k++) fades[k] = waves[k].size * (1 - part(waves[k].nearer, waves[k].farther, away));
    const float shore = 1 - part(110, 200, away);
    for (int c = 0; c < kSeaColumns; c++, to++) {
      const float x = eyeX + ways[c][0] * away, z = eyeZ + ways[c][1] * away;
      float up = 0, breaks = 0;
      const float open = away < kSeaWaves ? part(0, 60, seaPast(s, x, z)) : 0;
      if (open > 0) {
        const float deep = deepAt(x, z), across = x * side[0] + z * side[1];
        for (int k = 0; k < 4; k++) {
          const Wave& w = waves[k];
          if (fades[k] > 0 && deep > w.from) up += fades[k] * part(w.from, w.to, deep) * SeaTable::look(table.wave, x * w.x + z * w.z + w.start);
        }
        up *= 0.75F + 0.25F * SeaTable::look(table.sine, (across * 0.019F + (x * a[0] + z * a[1]) * 0.023F) * kTurn - sets0);
        // Where it gets shallow they turn to the shore, crowd together and break.
        if (deep < 4 && shore > 0) {
          const float dx = deepAt(x + 1.5F, z) - deep, dz = deepAt(x, z + 1.5F) - deep, steep = std::sqrt(dx * dx + dz * dz) / 1.5F;
          const float close = (1 - part(1.6F, 4, deep)) * (1 - part(0.09F, 0.22F, steep)) * shore;
          if (close > 0) {
            const float turns = 15 * kTurn * std::sqrt(std::max(deep, 0.0F) + 0.1F) + shore0 + kTurn * (1.1F * SeaTable::look(table.sine, across * 0.031F * kTurn) + 0.8F * SeaTable::look(table.sine, (across * 0.083F + 2) * kTurn));
            const float q = 0.5F + 0.5F * SeaTable::look(table.sine, turns + 0.7F * kTurn * SeaTable::look(table.sine, turns)), crest = q * q * q;
            up += std::min(0.16F + 0.62F * std::max(deep, 0.0F), 0.62F) * close * (crest - 0.3F);
            breaks = crest * close * (1 - part(0.9F, 2, deep)) * open;
          }
        }
        up *= open;
      }
      high[static_cast<size_t>(r) * kSeaColumns + c] = up * s.high;
      to->at[0] = x, to->at[1] = sc.water + up * s.high, to->at[2] = z;
      to->uv[0] = up, to->uv[1] = breaks;
    }
  }
  });
  // Which way each corner leans, from its neighbours' heights.
  const float apart = 2 * half / (kSeaColumns - 1);
  seaShare([&](int from, int end) {
  SeaCorner* to = first + from * kSeaColumns;
  for (int r = from; r < end; r++) {
    const int in = std::max(r - 1, 0), out = std::min(r + 1, seaRings - 1);
    const float overOut = 1 / (seaRing[out] - seaRing[in]), overSide = 1 / (2 * apart * seaRing[r]);
    const float* const row = &high[static_cast<size_t>(r) * kSeaColumns];
    const float *const rowIn = &high[static_cast<size_t>(in) * kSeaColumns], *const rowOut = &high[static_cast<size_t>(out) * kSeaColumns];
    for (int c = 0; c < kSeaColumns; c++, to++) {
      float gx = 0, gz = 0;
      if (seaRing[in] < kSeaWaves && r > 1) {
        const float slope = (rowOut[c] - rowIn[c]) * overOut;
        const float round = (row[std::min(c + 1, kSeaColumns - 1)] - row[std::max(c - 1, 0)]) * overSide * (c == 0 || c == kSeaColumns - 1 ? 2.0F : 1.0F);
        gx = slope * ways[c][0] - round * ways[c][1], gz = slope * ways[c][1] + round * ways[c][0];
      }
      to->normal[0] = -gx, to->normal[1] = 1, to->normal[2] = -gz;
    }
  }
  });

  gcmContextData* g = gpu();
  for (int at : kAll) TyraPs3::unbind(at);
  meshNow = nullptr;
  useVertex(kMesh);
  tellBox(kAsTheyAre);
  const VertexSide& v = vertexSide[kMesh];
  const float still[4] = {0, told.kind[1], told.kind[2], told.kind[3]}, rows[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}, plain[4] = {1, 1, 1, 1};
  v.set(v.kind, still), v.set(v.row, rows, 3), v.set(v.tint, plain);
  useFragment(kSea);
  TyraPs3::bindTexture(3, waveSheet, false, false), TyraPs3::bindTexture(0, ringSheet[ringNow].memory ? ringSheet[ringNow] : waveSheet, true, true);
  const auto give = [&](int attribute, u32 from, u32 size) { rsxBindVertexArrayAttrib(g, attribute, 0, offset + from, sizeof(SeaCorner), size, kFloats, GCM_LOCATION_CELL); };
  give(GCM_VERTEX_ATTRIB_POS, 0, 3), give(GCM_VERTEX_ATTRIB_NORMAL, 12, 3), give(GCM_VERTEX_ATTRIB_TEX0, 24, 2);
  rsxInvalidateVertexCache(g);
  rsxSetBlendEnable(g, GCM_TRUE);
  rsxSetBlendFunc(g, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_ZERO, GCM_ONE_MINUS_SRC_ALPHA);  // no outlines on what is seen through it
  rsxSetBlendEquation(g, GCM_FUNC_ADD, GCM_FUNC_ADD);
  rsxSetDepthWriteEnable(g, GCM_FALSE);
  rsxDrawIndexArray(g, GCM_TYPE_TRIANGLES, TyraPs3::placeOf(seaOrderAt), seaOrderMany, GCM_INDEX_TYPE_16B, TyraPs3::locationOf(seaOrderAt));
  counted.triangles += seaOrderMany / 3;
  for (int at : kAll) TyraPs3::unbind(at);
}
