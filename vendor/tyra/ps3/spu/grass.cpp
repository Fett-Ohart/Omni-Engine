/*
# TyraX PS3 target - one patch of grass is one job. The part
# of the land under it is fetched first; the blades leave in pieces of 16 KB,
# straight to where the graphics chip reads them.
# Licensed under Apache License 2.0
*/
#include "grass.h"
#include "kit.h"

namespace OmniSpu {
namespace {

constexpr int kSide = 96;  // the largest piece of land, in dots of its picture

// A piece of a picture in main memory, up to kSide dots a side.
template <class T, int kWide>
struct Piece {
  T dots[kWide * (kWide + 32 / static_cast<int>(sizeof(T)))] __attribute__((aligned(16)));
  int x0, z0, wide, row, texels;
  bool rolls;
  bool load(uint32_t from, int side, bool around, int xa, int za, int xb, int zb) {
    constexpr int kStep = 16 / static_cast<int>(sizeof(T));  // moves are 16 bytes and more
    texels = side, rolls = around;
    if (!rolls) {
      const auto held = [&](int v) { return v < 0 ? 0 : v > side - 1 ? side - 1 : v; };
      xa = held(xa), xb = held(xb), za = held(za), zb = held(zb);
    }
    x0 = xa & ~(kStep - 1), z0 = za;
    wide = ((xb - x0) / kStep + 1) * kStep, row = zb - za + 1;
    if (wide > kWide + kStep || row > kWide || wide > side) return false;
    for (int z = 0; z < row; z++) {
      const int tz = rolls ? (z0 + z) & (side - 1) : z0 + z;
      for (int x = 0; x < wide;) {
        const int tx = rolls ? (x0 + x) & (side - 1) : x0 + x, now = wide - x < side - tx ? wide - x : side - tx;
        if (now <= 0) break;
        get(&dots[z * wide + x], from + static_cast<uint32_t>(tz * side + tx) * sizeof(T), static_cast<uint32_t>(now) * sizeof(T), 2);
        x += now;
      }
    }
    settle(2);
    return true;
  }
  float at(int x, int z) const {
    if (!rolls) x = x < 0 ? 0 : x > texels - 1 ? texels - 1 : x, z = z < 0 ? 0 : z > texels - 1 ? texels - 1 : z;
    return static_cast<float>(dots[(z - z0) * wide + (x - x0)]);
  }
  float between(float u, float v) const {
    const int i = down(u), j = down(v);
    const float a = u - static_cast<float>(i), b = v - static_cast<float>(j);
    return (at(i, j) * (1 - a) + at(i + 1, j) * a) * (1 - b) + (at(i, j + 1) * (1 - a) + at(i + 1, j + 1) * a) * b;
  }
};

constexpr uint32_t kPiece = 16384;
struct Meadow {
  uint8_t leaving[2][kPiece + 128];
  Piece<float, kSide> heights;
  Piece<uint8_t, kSide> grass;
  Piece<uint8_t, 64> patches;
};
// The kit runs no constructors here, so a reference that is set at the start
// would stay empty.
inline Meadow& meadow() { return roomFor<Meadow>(); }

// The noise's whole places, as they are asked for: the same few again and again.
constexpr int kKept = 1024;
uint32_t keptFor[kKept];
float kept[kKept];

struct Land {
  float scale, shift;
  float high(float x, float z) const { return meadow().heights.between((x + shift) * scale - 0.5F, (z + shift) * scale - 0.5F); }
  float grass(float x, float z) const { return meadow().grass.between((x + shift) * scale - 0.5F, (z + shift) * scale - 0.5F) / 255.0F; }
  float patches(float x, float z) const {
    constexpr float kDots = static_cast<float>(kPatchSide / kPatchCells);
    return meadow().patches.between(x * kDots - 0.5F, z * kDots - 0.5F) / 255.0F;
  }
  float hash(int i, int j) const {
    const uint32_t name = 0x10000U | static_cast<uint32_t>((j & 255) << 8 | (i & 255)), slot = (static_cast<uint32_t>(j & 31) << 5 | static_cast<uint32_t>(i & 31)) & (kKept - 1);
    if (keptFor[slot] != name) {
      const auto place = [](int k) { return static_cast<float>(k < 128 ? k : k - 256); };
      keptFor[slot] = name, kept[slot] = hashAt(place(i & 255), place(j & 255));
    }
    return kept[slot];
  }
};

struct Out {
  uint32_t to, at = 0;
  int which = 0;
  void operator()(const GrassBlade& v) {
    __builtin_memcpy(meadow().leaving[which] + at, &v, sizeof(v));
    at += sizeof(v);
    if (at < kPiece) return;
    settle(4U + static_cast<uint32_t>(which ^ 1));  // the other one must have left
    put(meadow().leaving[which], to, kPiece, 4U + static_cast<uint32_t>(which));
    at -= kPiece, to += kPiece;
    __builtin_memcpy(meadow().leaving[which ^ 1], meadow().leaving[which] + kPiece, 32);
    which ^= 1;
  }
  void rest() {
    if (at) put(meadow().leaving[which], to, (at + 15) & ~15U, 4U + static_cast<uint32_t>(which));
    settle(4), settle(5);
  }
};

Grown grown __attribute__((aligned(16)));

}  // namespace

void grow(Job& job) {
  const GrassAsk& ask = *reinterpret_cast<const GrassAsk*>(job.a);
  const Land land = {static_cast<float>(ask.texels) / ask.size, ask.shift};
  const float side = ask.step * static_cast<float>(ask.cells), x0 = static_cast<float>(ask.x) * side, z0 = static_cast<float>(ask.z) * side;
  const auto dot = [&](float v) { return down((v + ask.shift) * land.scale - 0.5F); };
  const auto patch = [&](float v) { return down(v * 0.021F * static_cast<float>(kPatchSide / kPatchCells) - 0.5F); };
  const bool rolls = ask.how & kRolls;
  const float more = ask.step;  // tufts stand up to half a step beside their spot
  grown = {-1, 0, 0, 0};        // too much land for one job: the main processor sees to it
  if (meadow().heights.load(ask.heights, ask.texels, rolls, dot(x0 - more), dot(z0 - more), dot(x0 + side + more + 0.8F) + 1, dot(z0 + side + more + 0.8F) + 1) &&
      meadow().grass.load(ask.grass, ask.texels, rolls, dot(x0), dot(z0), dot(x0 + side) + 1, dot(z0 + side) + 1) &&
      meadow().patches.load(ask.patches, kPatchSide, true, patch(x0), patch(z0), patch(x0 + side) + 1, patch(z0 + side) + 1)) {
    Out out{ask.out};
    grown = growGrass(ask, land, out);
    out.rest();
  }
  put(&grown, ask.grown, sizeof(grown), 3);
}

}  // namespace OmniSpu
