/*
# TyraX PS3 target - soft cards (Material::Haze): smoke, sparks, drops, prints
# and leaves. The PC thinks up every dot of one in every picture; here each kind
# is painted once, into one sheet, and a card is lit as a whole by the main
# processor. Only ps3_modern.cpp includes this.
# Licensed under Apache License 2.0
*/
#pragma once

TyraPs3::TextureImage hazeSheet;
constexpr int kHazeAcross = 8, kHazeDown = 4, kHazeDots = 128, kPuffs = 8, kFlames = 8;
// Where each kind starts in the sheet. Of puffs there are eight different ones,
// of flames eight steps of one that flickers.
constexpr int kHazeAt[9] = {0, 8, 16, 1, 2, 3, 4, 5, 6};

float between01(float a, float b, float x) {
  const float t = std::clamp((x - a) / (b - a), 0.0F, 1.0F);
  return t * t * (3 - 2 * t);
}
float pawAt(float x, float y) {
  float d = 1 - between01(0.55F, 1.0F, std::hypot(x / 0.52F, (y + 0.30F) / 0.46F));
  for (int k = 0; k < 4; k++) {
    const float side = static_cast<float>(k) - 1.5F;
    d = std::max(d, 1 - between01(0.45F, 1.0F, std::hypot((x - side * 0.36F) / 0.17F, (y - 0.52F + 0.14F * side * side) / 0.25F)));
  }
  return d;
}
/** Light (0..2) and cover of one dot; x, y from -1 to 1. */
void hazeDot(int cell, float x, float y, float& light, float& a) {
  const float r = std::hypot(x, y);
  light = 1, a = 0;
  if (cell >= kHazeAt[Card::Flame] && cell < kHazeAt[Card::Flame] + kFlames) {
    const float phase = static_cast<float>(cell - kHazeAt[Card::Flame]) * (6.2831853F / kFlames), high = y * 0.5F + 0.5F;
    const float tx = x * mixed(1.5F, 2.6F, high) + 0.25F * std::sin(y * 4 + phase) * high, ty = y * 0.95F + 0.05F;
    a = 1 - between01(0.35F, 0.95F, std::hypot(tx, ty));
    light = 0.7F + 0.9F * a;
  } else if (cell >= kHazeAt[Card::Puff] && cell < kHazeAt[Card::Puff] + kPuffs) {
    // Its ragged edge comes from the noise that the clouds are made of.
    const float seed = static_cast<float>(cell - kHazeAt[Card::Puff]) * 5.3F, scale = static_cast<float>(kPatchSide) / kPatchCells;
    const auto at = [&](float v) { return static_cast<size_t>(static_cast<int>((v * 1.7F + seed + 8) * scale) & (kPatchSide - 1)); };
    const float lumps = static_cast<float>(patchesRed[at(y) * kPatchSide + at(x)]) / 255;
    a = between01(1.0F, 0.15F, r + (0.5F - lumps) * 0.75F) * (1 - between01(0.8F, 1.0F, r));
    light = 0.82F + 0.36F * lumps;
  } else if (cell == kHazeAt[Card::Drop]) {
    a = (1 - between01(0.75F, 1.0F, r)) * mixed(0.95F, 0.6F, std::min(r, 1.0F));
    light = mixed(1.0F, 0.45F, between01(0.3F, 0.9F, r));
  } else if (cell == kHazeAt[Card::Spark]) {
    const float rest = std::max(1 - r, 0.0F);
    a = 0.4F * rest * rest + 1 - between01(0.18F, 0.42F, r);
  } else if (cell == kHazeAt[Card::Bubble]) {
    a = between01(0.55F, 0.9F, r) * (1 - between01(0.92F, 1.0F, r)) * 0.8F + (r < 0.92F ? 0.06F : 0) + 1 - between01(0.05F, 0.2F, std::hypot(x + 0.35F, y - 0.38F));
  } else if (cell == kHazeAt[Card::Print]) {
    const float in = pawAt(x, y), rim = pawAt(x * 0.86F, y * 0.86F) * (1 - in);
    a = std::max(in, rim * 0.6F), light = 1 - 0.60F * in + 0.12F * rim;
  } else if (cell == kHazeAt[Card::Ripple]) {
    a = between01(0.16F, 0.0F, std::fabs(r - 0.84F)) + 0.55F * between01(0.12F, 0.0F, std::fabs(r - 0.50F));
  } else if (cell == kHazeAt[Card::Leaf]) {
    const float off = std::fabs(x), wide = 0.46F * std::pow(std::max(1 - y * y, 0.0F), 0.8F) * (1 - 0.25F * y), vein = off * 3 - y * 3 + 8;
    a = off <= wide || (off <= 0.05F && y <= -0.7F) ? 1.0F : 0.0F;
    light = 0.80F + 0.35F * between01(0.03F, 0.10F, off) * (0.75F + 0.5F * (vein - std::floor(vein)));
  } else if (cell == kHazeAt[Card::Wing]) {
    const float w = std::min(std::hypot((x - 0.05F) / 0.92F, (y - 0.38F) / 0.58F), std::hypot((x + 0.20F) / 0.70F, (y + 0.42F) / 0.55F));
    a = w <= 1 ? 1.0F : 0.0F;
    light = mixed(1.0F, 0.12F, between01(0.70F, 0.86F, w)) + between01(0.16F, 0.10F, std::hypot(x - 0.42F, y - 0.52F));
  }
  a = std::clamp(a, 0.0F, 1.0F);
}
void makeHazeSheet() {
  constexpr int w = kHazeAcross * kHazeDots, h = kHazeDown * kHazeDots;
  std::vector<u8> dots(static_cast<size_t>(w) * h * 4);
  u8* to = dots.data();
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++, to += 4) {
      float light = 1, a = 0;
      const auto across = [](int k) { return (static_cast<float>(k % kHazeDots) + 0.5F) / (kHazeDots / 2) - 1; };
      hazeDot(y / kHazeDots * kHazeAcross + x / kHazeDots, across(x), across(y), light, a);
      to[0] = static_cast<u8>(std::clamp(light * 0.5F, 0.0F, 1.0F) * 255 + 0.5F), to[1] = static_cast<u8>(a * 255 + 0.5F), to[2] = 0, to[3] = 255;
    }
  TyraPs3::makeTexture(hazeSheet, dots.data(), w, h, true);
}

/** `low`, `high`: shade from below and above, as the fragment programs have it. */
void drawHaze(const Scene& sc, const Eye& eye, const float* low, const float* high) {
  struct Corner {
    float at[3], uv[2], color[4];
  };
  size_t most = 0;
  for (const Draw& d : draws)
    if (d.material == Material::Haze && d.mesh >= 0 && d.instances >= 0) most += groups[d.instances].list.size();
  if (!most) return;
  u32 offset = 0;
  auto* const first = static_cast<Corner*>(TyraPs3::stream(static_cast<u32>(most * 4 * sizeof(Corner)), &offset));
  if (!first) return;
  Corner* to = first;
  const V3 sun{told.sun[0], told.sun[1], told.sun[2]};
  for (const Draw& d : draws) {
    if (d.material != Material::Haze || d.mesh < 0 || d.instances < 0) continue;
    for (const Instance& card : groups[d.instances].list) {
      const float* r = card.rows;
      const V3 at{r[3], r[7], r[11]}, view = unit(sub(eye.at, at));
      const float opacity = r[2], which = r[6], size = std::sqrt(r[0] * r[0] + r[4] * r[4] + r[8] * r[8] + r[1] * r[1] + r[5] * r[5] + r[9] * r[9]);
      if (opacity < 0.002F || (eye.cull && !within(eye.sides, at, size))) continue;
      if (which >= 9) continue;  // Sheet, Beam and Wisp: not here yet
      const int look = std::clamp(static_cast<int>(which), 0, 8);
      const float seed = (which - std::floor(which)) * 40;
      const bool shining = look < 5 && r[10] > 0.5F;
      V3 right{r[0], r[4], r[8]}, up{r[1], r[5], r[9]};
      int cell = kHazeAt[look];
      if (look == Card::Puff) {  // slowly turning
        cell += static_cast<int>(seed) % kPuffs;
        const float turn = sc.time * 0.25F + seed, c = std::cos(turn), s = std::sin(turn);
        const V3 a = right, b = up;
        right = {a.x * c + b.x * s, a.y * c + b.y * s, a.z * c + b.z * s}, up = {b.x * c - a.x * s, b.y * c - a.y * s, b.z * c - a.z * s};
      } else if (look == Card::Flame) {
        const float step = (seed + sc.time * 7) / 6.2831853F;
        cell += static_cast<int>((step - std::floor(step)) * kFlames) % kFlames;
      }
      float color[4];
      if (shining) {
        for (int k = 0; k < 3; k++) color[k] = std::pow(std::max(card.tint[k], 0.0F), 2.2F) * mixed(4.0F, 2.2F, told.sun[3]);
        color[3] = -opacity;
      } else {
        V3 n = unit({view.x, view.y + 1, view.z});
        if (look > 4) {
          n = unit(cross(right, up));
          if (dot(n, view) < 0) n = {-n.x, -n.y, -n.z};
        }
        const float through = look == Card::Leaf ? 0.7F : look == Card::Wing ? 0.6F : look > 4 ? 0.0F : 0.35F, d1 = dot(n, sun), high01 = n.y * 0.5F + 0.5F;
        float open = 1;
        for (const Shut& s : shut) {
          const V3 off = sub(s.at, at);
          if (dot(off, off) < s.reach * s.reach) open = std::min(open, 1 - s.how);
        }
        const float lit = (mixed(std::max(d1, 0.0F), between01(-0.05F, 0.35F, d1), 0.55F) + through * std::max(-d1, 0.0F)) * open;
        float lamps[3] = {};
        const float reach = open < 0.5F ? 1.0F : lampDusk;
        if (reach > 0)
          for (const Lamp& l : lampsNow) {
            const V3 off = sub({l.at[0], l.at[1], l.at[2]}, at);
            const float two = dot(off, off), fade = 1 - two * l.at[3];
            if (fade <= 0) continue;
            const float face = std::max(dot(n, off) / std::sqrt(two + 0.0001F) * 0.7F + 0.3F, 0.0F), much = reach * fade * fade * face / (0.6F + two * 0.35F);
            for (int k = 0; k < 3; k++) lamps[k] += l.color[k] * much;
          }
        for (int k = 0; k < 3; k++)
          color[k] = std::pow(std::max(card.tint[k], 0.0F), 2.2F) * (told.sunColor[k] * lit + mixed(low[k], high[k], high01) * (0.03F + 0.97F * open) + lamps[k]);
        color[3] = opacity;
      }
      const float u = static_cast<float>(cell % kHazeAcross) + 0.5F, v = static_cast<float>(cell / kHazeAcross) + 0.5F;
      constexpr float kIn = 0.5F - 1.0F / kHazeDots;  // not into the neighbours
      for (int k = 0; k < 4; k++, to++) {
        const float x = k == 1 || k == 2 ? 1.0F : -1.0F, y = k > 1 ? 1.0F : -1.0F;
        *to = {{at.x + right.x * x + up.x * y, at.y + right.y * x + up.y * y, at.z + right.z * x + up.z * y},
               {(u + x * kIn) / kHazeAcross, (v + y * kIn) / kHazeDown},
               {color[0], color[1], color[2], color[3]}};
      }
    }
  }
  const u32 many = static_cast<u32>(to - first);
  if (!many) return;
  gcmContextData* g = gpu();
  for (int a : kAll) TyraPs3::unbind(a);
  meshNow = nullptr;
  useVertex(kHazeV);
  useFragment(kHazeF);
  TyraPs3::bindTexture(0, hazeSheet, true, true);
  rsxSetBlendEnable(g, GCM_TRUE);
  rsxSetBlendFunc(g, GCM_ONE, GCM_ONE_MINUS_SRC_ALPHA, GCM_ZERO, GCM_ONE_MINUS_SRC_ALPHA);
  rsxSetBlendEquation(g, GCM_FUNC_ADD, GCM_FUNC_ADD);
  rsxSetDepthWriteEnable(g, GCM_FALSE);
  const auto give = [&](int attribute, u32 from, u32 size) { rsxBindVertexArrayAttrib(g, attribute, 0, offset + from, sizeof(Corner), size, kFloats, GCM_LOCATION_CELL); };
  give(GCM_VERTEX_ATTRIB_POS, 0, 3), give(GCM_VERTEX_ATTRIB_TEX0, 12, 2), give(GCM_VERTEX_ATTRIB_TEX1, 20, 4);
  rsxInvalidateVertexCache(g);
  rsxDrawVertexArray(g, GCM_TYPE_QUADS, 0, many);
  counted.triangles += many / 2;
  for (int a : kAll) TyraPs3::unbind(a);
}
