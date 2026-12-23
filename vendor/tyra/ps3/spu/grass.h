/*
# TyraX PS3 target - how a patch of grass grows, for the main processor and the
# SPUs alike (ps3_modern_grass.hpp says what for). modern_grass.vert of the PC
# build is the model.
# Licensed under Apache License 2.0
*/
#pragma once

#include <stdint.h>

namespace OmniSpu {

// A blade, once: the graphics chip reads it again for each of its corners and
// works out where that one is (shaders/ps3_m_grass.vcg). Positions: sixteenths
// of the range are metres, from the middle of the patch.
struct GrassBlade {
  int16_t at[4];     // its foot; w: a number of its own
  int16_t shape[4];  // which way it is wide (x, z), how tall (of two metres), how it curls
  uint8_t low[4], tip[4];  // its colours; w: how wide (of widestBlade()), which flower
  uint8_t normal[4];       // the land's; w: how much snow lies on it
};
static_assert(sizeof(GrassBlade) == 28);
inline float widestBlade(bool tufts, float radius) { return tufts ? 0.035F + radius * 0.00055F : 0.0185F + radius * 0.00024F; }

struct GrassLook {
  float flat, spring, autumn, bare, snow;  // the scene's, for the colours
  float mud, dust;                         // Scene::mud and parched
};
inline bool operator==(const GrassLook& a, const GrassLook& b) {
  return a.flat == b.flat && a.spring == b.spring && a.autumn == b.autumn && a.bare == b.bare && a.snow == b.snow && a.mud == b.mud && a.dust == b.dust;
}

enum GrassHow : uint32_t { kTufts = 1, kFull = 2, kRolls = 4 };
/** What is to grow, as it travels in a Job. Addresses are main memory's. */
struct GrassAsk {
  uint32_t out, grown, heights, grass, patches;
  uint32_t how;
  int32_t texels, x, z, cells;  // of the land's picture; the patch's place; blades a side
  float size, shift, step, radius;
  GrassLook look;
  uint32_t pad[7];
};
static_assert(sizeof(GrassAsk) == 28 * 4);
/** What came of it. */
struct Grown {
  int32_t blades;
  float y, low, high;
};

constexpr int kPatchSide = 1024, kPatchCells = 64;

inline float least(float a, float b) { return a < b ? a : b; }
inline float larger(float a, float b) { return a > b ? a : b; }
inline float within(float v, float a, float b) { return least(larger(v, a), b); }
inline int down(float v) {
  const int i = static_cast<int>(v);
  return i - (v < static_cast<float>(i));
}
inline float root(float v) { return __builtin_sqrtf(v); }
/** For 0 to 8, to a ten-thousandth: which way a blade points needs no more. */
inline float sine(float a) {
  a -= 6.2831853F * static_cast<float>(down(a * 0.15915494F + 0.5F));  // -pi to pi
  if (a > 1.5707963F) a = 3.1415927F - a;
  if (a < -1.5707963F) a = -3.1415927F - a;
  const float q = a * a;
  return a * (1 + q * (-0.16666583F + q * (0.0083320758F + q * -0.00019496F)));
}

// hash(), noise() and fbm() of modern_common.glsl.
inline float hashAt(float vx, float vy) {
  const auto part = [](float v) { return v - static_cast<float>(down(v)); };
  float x = part(vx * 0.1031F), y = part(vy * 0.1031F), z = x;
  const float more = x * (y + 33.33F) + y * (z + 33.33F) + z * (x + 33.33F);
  x += more, y += more, z += more;
  return part((x + y) * z);
}
/** `land.hash(i, j)` is hashAt() for whole places from -128 to 127, repeating. */
template <class Land>
float noise(Land& land, float x, float y) {
  const int i = down(x), j = down(y);
  float a = x - static_cast<float>(i), b = y - static_cast<float>(j);
  a = a * a * (3 - 2 * a), b = b * b * (3 - 2 * b);
  return (land.hash(i, j) * (1 - a) + land.hash(i + 1, j) * a) * (1 - b) + (land.hash(i, j + 1) * (1 - a) + land.hash(i + 1, j + 1) * a) * b;
}
template <class Land>
float fbm(Land& land, float x, float y) {
  float a = 0.5F, r = 0;
  for (int k = 0; k < 4; k++, a *= 0.5F) {
    r += a * noise(land, x, y);
    const float nx = 1.6F * x - 1.2F * y;
    y = 1.2F * x + 1.6F * y, x = nx;
  }
  return r;
}
inline float step01(float from, float to, float v) {
  v = within((v - from) / (to - from), 0.0F, 1.0F);
  return v * v * (3 - 2 * v);
}
inline float mixed(float a, float b, float t) { return a + (b - a) * t; }

/** Every blade goes to `out`. */
template <class Land, class Out>
Grown growGrass(const GrassAsk& ask, Land& land, Out&& out) {
  const bool tufts = ask.how & kTufts;
  const float widest = widestBlade(tufts, ask.radius);
  const float side = ask.step * static_cast<float>(ask.cells);
  const float x0 = static_cast<float>(ask.x) * side, z0 = static_cast<float>(ask.z) * side, mx = x0 + side / 2, mz = z0 + side / 2;
  Grown p = {0, land.high(mx, mz), 1e9F, -1e9F};
  const GrassLook& k = ask.look;
  const auto pack = [](float v) { return static_cast<int16_t>(within(v * (32767.0F / 16.0F), -32767.0F, 32767.0F)); };
  const auto byte = [](float v) { return static_cast<uint8_t>(within(v, 0.0F, 1.0F) * 255 + 0.5F); };
  for (int j = 0; j < ask.cells; j++)
    for (int i = 0; i < ask.cells; i++) {
      const float cx = static_cast<float>(ask.x * ask.cells + i), cz = static_cast<float>(ask.z * ask.cells + j);
      const float keep = hashAt(cx + 41.7F, cz + 41.7F), fx = hashAt(cx, cz), fz = hashAt(cx + 17.3F, cz + 17.3F);
      const float x = x0 + (static_cast<float>(i) + fx) * ask.step, z = z0 + (static_cast<float>(j) + fz) * ask.step;
      const float grown = land.grass(x, z);
      if (grown < 0.10F || keep > grown * 1.2F) continue;
      const float h = land.high(x, z), e = 0.8F;
      float nx = h - land.high(x + e, z), nz = h - land.high(x, z + e);
      const float nl = 1 / root(nx * nx + e * e + nz * nz);
      nx *= nl, nz *= nl;
      const float ny = e * nl;
      p.low = least(p.low, h), p.high = larger(p.high, h);
      const float patches = step01(0.25F, 0.6F, fbm(land, x * 0.11F, z * 0.11F));
      const float meadow = step01(0.56F, 0.70F, fbm(land, x * 0.075F + 19, z * 0.075F + 19));
      const float bloom = step01(0.52F, 0.66F, noise(land, x * 0.23F + 7, z * 0.23F + 7)) * step01(0.30F, 0.55F, noise(land, x * 0.03F + 31, z * 0.03F + 31));
      const float big = land.patches(x * 0.021F, z * 0.021F), mid = noise(land, x * 0.27F, z * 0.27F);
      float green = within(big * 1.15F - 0.08F + (mid - 0.5F) * 0.35F, 0.0F, 1.0F);
      green = mixed(green, 0.30F + 0.28F * step01(0.40F, 0.42F, green) + 0.28F * step01(0.56F, 0.58F, green), k.flat);
      constexpr float kDeep[3] = {0.225F, 0.345F, 0.150F}, kBright[3] = {0.410F, 0.480F, 0.225F}, kSpring[3] = {0.95F, 1.05F, 0.90F}, kStraw[3] = {0.560F, 0.450F, 0.230F};
      constexpr float kTip[3] = {1.32F, 1.26F, 1.10F}, kMore[3] = {0.035F, 0.03F, 0}, kHigh[3] = {0.05F, 0.03F, 0};
      const float straw = larger(larger(k.autumn * 0.70F, k.bare * 0.62F), k.dust > 0 ? k.dust * 0.42F * step01(0.25F, 0.75F, mid + big * 0.4F) : 0);
      // Trodden into the mud, beside paths first: where they are shows in how much grows.
      const float mire = k.mud > 0 ? k.mud * step01(0.66F - 0.10F * k.mud, 0.74F, fbm(land, x * 0.085F + 41, z * 0.085F + 41) + 0.30F * step01(0.02F, 0.45F, 1 - grown)) : 0;
      const float under = k.snow > 0 ? step01(1.05F - 0.63F * k.snow, 1.20F - 0.67F * k.snow, ny) : 0;
      for (int blade = 0; blade < (tufts ? 3 : 1); blade++) {
        const float b = static_cast<float>(blade);
        const float r1 = hashAt(cx + b * 5.7F, cz + b * 5.7F), r2 = hashAt(cx + 17.3F + b * 3.1F, cz + 17.3F + b * 3.1F),
                    r3 = hashAt(cx + 41.7F + b * 9.2F, cz + 41.7F + b * 9.2F), own = r1;
        float bx = x, bz = z;
        if (tufts) bx += (r1 - 0.5F) * ask.step * 0.9F, bz += (r2 - 0.5F) * ask.step * 0.9F;
        const float foot = tufts ? land.high(bx, bz) : h;
        float tall = (0.09F + 0.12F * r3) * (0.7F + 0.6F * patches) + meadow * (0.20F + 0.32F * r3);
        tall *= grown * (1 - 0.75F * mire) * mixed(1, 0.55F, under) * (1 - 0.25F * k.bare) * (tufts ? 1.25F : 1);
        const float away = tufts ? ask.radius * 0.5F : ask.radius * 0.4F;
        const float wide = tufts ? 0.035F + away * 0.0011F : 0.0075F + 0.005F * r1 + meadow * 0.006F + away * 0.0006F;
        const float angle = r2 * 6.283F, dx = sine(angle + 1.570796F), dz = sine(angle), curl = 0.25F + 0.45F * r3;
        const bool flower = !tufts && r1 > 1 - 0.055F * bloom * (1 + 2.2F * k.spring) * (1 - k.autumn) * (1 - k.bare);
        if (flower) tall = larger(tall * 1.2F, 0.16F + 0.10F * r3);
        const float kind = flower ? noise(land, x * 0.05F + 3, z * 0.05F + 3) : 0;
        float low[3], tip[3];
        const float shade = mixed(0.90F + 0.22F * r3, 1, k.flat * 0.85F);
        for (int c = 0; c < 3; c++) {
          float t = mixed(kDeep[c], kBright[c], green) * mixed(1, kSpring[c], k.spring);
          t = mixed(t, kStraw[c] * (0.75F + 0.55F * green), straw) * shade;
          low[c] = t * mixed(0.80F, 0.96F, k.flat);
          tip[c] = mixed(t * kTip[c] + kMore[c] + meadow * kHigh[c], t * 1.10F, k.flat * 0.7F);
        }
        const auto part = [](float v) { return static_cast<int16_t>(within(v, -1.0F, 1.0F) * 32767.0F); };
        GrassBlade v;
        v.at[0] = pack(bx - mx), v.at[1] = pack(foot - 0.02F - p.y), v.at[2] = pack(bz - mz), v.at[3] = part(own);
        v.shape[0] = part(dx), v.shape[1] = part(dz), v.shape[2] = part(tall * 0.5F), v.shape[3] = part(curl);
        for (int c = 0; c < 3; c++) v.low[c] = byte(low[c]), v.tip[c] = byte(tip[c]);
        v.low[3] = byte(wide / widest), v.tip[3] = static_cast<uint8_t>(!flower ? 0 : kind > 0.6F ? 85 : kind > 0.4F ? 170 : 255);
        v.normal[0] = byte(nx * 0.5F + 0.5F), v.normal[1] = byte(ny * 0.5F + 0.5F), v.normal[2] = byte(nz * 0.5F + 0.5F), v.normal[3] = byte(under);
        out(v), p.blades++;
      }
    }
  return p;
}

}  // namespace OmniSpu
