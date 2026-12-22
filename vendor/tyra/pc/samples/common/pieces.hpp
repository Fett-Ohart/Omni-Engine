/*
 * Shapes the modern-look samples share: noise, a small mesh builder, and the
 * village pieces. Everything is made by code.
 */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "pc_modern.hpp"

namespace M = Tyra::Platform::Modern;

namespace {

constexpr float kPi = 3.14159265F;

// ---------------------------------------------------------------- the land

float hash2(int x, int y) {
  uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return static_cast<float>((h ^ (h >> 16)) & 0xFFFFFF) / 16777215.0F;
}
float noise2(float x, float y) {
  const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
  float fx = x - ix, fy = y - iy;
  fx = fx * fx * (3 - 2 * fx);
  fy = fy * fy * (3 - 2 * fy);
  const float a = hash2(ix, iy) + (hash2(ix + 1, iy) - hash2(ix, iy)) * fx;
  const float b = hash2(ix, iy + 1) + (hash2(ix + 1, iy + 1) - hash2(ix, iy + 1)) * fx;
  return a + (b - a) * fy;
}
float fbm2(float x, float y, int octaves) {
  float a = 0.5F, r = 0;
  for (int i = 0; i < octaves; i++) {
    r += a * noise2(x, y);
    const float nx = 1.6F * x + 1.2F * y;
    y = -1.2F * x + 1.6F * y;
    x = nx;
    a *= 0.5F;
  }
  return r;
}
float smooth(float a, float b, float x) {
  const float t = std::clamp((x - a) / (b - a), 0.0F, 1.0F);
  return t * t * (3 - 2 * t);
}
float mix(float a, float b, float t) { return a + (b - a) * t; }

// ---------------------------------------------------------- building shapes

struct V3 {
  float x, y, z;
};
struct Shape {
  std::vector<M::Vertex> v;
  std::vector<uint32_t> i;
  // Where the next pieces go: turn about Y, then move.
  float ox = 0, oy = 0, oz = 0, turn = 0;

  void vert(V3 p, V3 n, float u, float w, const float c[3]) {
    const float cs = std::cos(turn), sn = std::sin(turn);
    M::Vertex q{};
    q.pos[0] = ox + p.x * cs + p.z * sn;
    q.pos[1] = oy + p.y;
    q.pos[2] = oz - p.x * sn + p.z * cs;
    q.normal[0] = n.x * cs + n.z * sn;
    q.normal[1] = n.y;
    q.normal[2] = -n.x * sn + n.z * cs;
    q.uv[0] = u;
    q.uv[1] = w;
    for (int k = 0; k < 3; k++)
      q.color[k] = static_cast<uint8_t>(std::clamp(c[k], 0.0F, 1.0F) * 255);
    q.color[3] = 255;
    q.weights[0] = 255;
    v.push_back(q);
  }
  // A box with its own tilt about X and Z.
  void box(V3 at, V3 half, const float c[3], float tiltX = 0, float tiltZ = 0, float yaw = 0) {
    auto spin = [&](V3 p) {
      float y = p.y * std::cos(tiltX) - p.z * std::sin(tiltX);
      float z = p.y * std::sin(tiltX) + p.z * std::cos(tiltX);
      float x = p.x * std::cos(tiltZ) - y * std::sin(tiltZ);
      y = p.x * std::sin(tiltZ) + y * std::cos(tiltZ);
      return V3{x * std::cos(yaw) + z * std::sin(yaw), y, -x * std::sin(yaw) + z * std::cos(yaw)};
    };
    static const int f[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (const auto& n : f) {
      const V3 nn{(float)n[0], (float)n[1], (float)n[2]};
      const V3 a = n[1] ? V3{1, 0, 0} : V3{0, 1, 0};
      const V3 b{nn.y * a.z - nn.z * a.y, nn.z * a.x - nn.x * a.z, nn.x * a.y - nn.y * a.x};
      const uint32_t base = static_cast<uint32_t>(v.size());
      for (int k = 0; k < 4; k++) {
        const float s = k == 0 || k == 3 ? -1.0F : 1.0F, t = k < 2 ? -1.0F : 1.0F;
        const V3 p = spin({(nn.x + a.x * s + b.x * t) * half.x, (nn.y + a.y * s + b.y * t) * half.y,
                           (nn.z + a.z * s + b.z * t) * half.z});
        vert({at.x + p.x, at.y + p.y, at.z + p.z}, spin(nn), 0, 0, c);
      }
      for (int k : {0, 1, 2, 0, 2, 3}) i.push_back(base + k);
    }
  }
  void tube(V3 from, V3 to, float r0, float r1, const float c[3], int sides = 9) {
    const V3 d{to.x - from.x, to.y - from.y, to.z - from.z};
    const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    const V3 up{d.x / len, d.y / len, d.z / len};
    V3 a = std::fabs(up.y) > 0.9F ? V3{1, 0, 0} : V3{0, 1, 0};
    V3 s{up.y * a.z - up.z * a.y, up.z * a.x - up.x * a.z, up.x * a.y - up.y * a.x};
    const float sl = std::sqrt(s.x * s.x + s.y * s.y + s.z * s.z);
    s = {s.x / sl, s.y / sl, s.z / sl};
    const V3 t{up.y * s.z - up.z * s.y, up.z * s.x - up.x * s.z, up.x * s.y - up.y * s.x};
    const uint32_t base = static_cast<uint32_t>(v.size());
    for (int k = 0; k <= sides; k++) {
      const float g = k * 2 * kPi / sides, cs = std::cos(g), sn = std::sin(g);
      const V3 n{s.x * cs + t.x * sn, s.y * cs + t.y * sn, s.z * cs + t.z * sn};
      vert({from.x + n.x * r0, from.y + n.y * r0, from.z + n.z * r0}, n, 0, 0, c);
      vert({to.x + n.x * r1, to.y + n.y * r1, to.z + n.z * r1}, n, 0, 0, c);
    }
    for (int k = 0; k < sides; k++)
      for (int q : {0, 1, 2, 2, 1, 3}) i.push_back(base + k * 2 + q);
  }
};

struct Dice {
  uint32_t s;
  float operator()(float a = 0, float b = 1) {
    s = s * 1664525u + 1013904223u;
    return a + (b - a) * static_cast<float>((s >> 8) & 0xFFFF) / 65535.0F;
  }
};

void shadeOf(const float base[3], float k, float out[3]) {
  for (int j = 0; j < 3; j++) out[j] = base[j] * k;
}

const float kPlaster[3] = {0.88F, 0.77F, 0.58F}, kBeam[3] = {0.44F, 0.30F, 0.19F},
            kStone[3] = {0.68F, 0.62F, 0.50F}, kGlow[3] = {1.0F, 0.72F, 0.34F},
            kPlank[3] = {0.47F, 0.34F, 0.21F};

// A cottage: stone foot, plaster and timber, a
// flared roof of uneven red tiles with moss, round-topped door, warm windows.
// Leafy cards on a wall or a box, `out` pointing away from it.
void ivy(Shape& leaves, Dice& d, V3 at, V3 out, float size, const float tint[3]) {
  static int card = 0;
  V3 n{out.x + d(-0.6F, 0.6F), out.y + d(-0.2F, 0.7F), out.z + d(-0.6F, 0.6F)};
  const float nl = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
  n = {n.x / nl, n.y / nl, n.z / nl};
  const float ul = std::sqrt(n.x * n.x + n.z * n.z) + 1e-4F;
  const V3 u{n.z / ul, 0, -n.x / ul};
  const V3 w{n.y * u.z - n.z * u.y, n.z * u.x - n.x * u.z, n.x * u.y - n.y * u.x};
  float c[3];
  shadeOf(tint, d(0.75F, 1.15F), c);
  const float cu = static_cast<float>(card % 64), cv = static_cast<float>(card / 64 % 64);
  card++;
  const uint32_t base = static_cast<uint32_t>(leaves.v.size());
  for (int e = 0; e < 4; e++) {
    const float a = e == 0 || e == 3 ? -1.0F : 1.0F, b = e < 2 ? -1.0F : 1.0F;
    leaves.vert({at.x + (u.x * a + w.x * b) * size, at.y + (u.y * a + w.y * b) * size, at.z + (u.z * a + w.z * b) * size},
                n, cu + (a > 0 ? 0.995F : 0.005F), cv + (b > 0 ? 0.995F : 0.005F), c);
  }
  for (int e : {0, 1, 2, 0, 2, 3}) leaves.i.push_back(base + e);
}

void barrel(Shape& s, V3 at, float r) {
  const float iron[3] = {0.30F, 0.29F, 0.28F};
  s.tube({at.x, at.y, at.z}, {at.x, at.y + r * 1.2F, at.z}, r * 0.82F, r, kPlank, 14);
  s.tube({at.x, at.y + r * 1.2F, at.z}, {at.x, at.y + r * 2.4F, at.z}, r, r * 0.82F, kPlank, 14);
  s.tube({at.x, at.y + r * 2.2F, at.z}, {at.x, at.y + r * 2.21F, at.z}, r * 0.84F, 0.01F, kBeam, 14);
  for (float q : {0.45F, 1.75F})
    s.tube({at.x, at.y + r * q, at.z}, {at.x, at.y + r * (q + 0.2F), at.z}, r * 0.98F, r * 1.0F, iron, 14);
}

// The line of a cottage's roof, for drawing it and for standing on it.
struct Roof {
  float hw, hl, wallH;  // half sizes, and the height of the walls
  static constexpr float over = 0.65F;
  float ridge() const { return wallH + 0.3F + hw * 1.24F; }
  // The ridge and eaves lift towards both ends, like the drawings.
  float lift(float z) const { const float t = z / (hl + over); return 0.38F * t * t; }
  float y(float x) const {  // steep at the top, flaring out at the eaves
    const float t = std::clamp(std::fabs(x) / (hw + over), 0.0F, 1.0F);
    return ridge() - (ridge() - wallH - 0.05F) * (1.28F * t - 0.28F * t * t * t);
  }
};

void cottage(Shape& s, Shape& glow, Shape& leaves, Dice& d, float w, float l, float wallH, bool open = false) {
  const float hw = w / 2, hl = l / 2;
  float c[3];
  if (!open) {
    s.box({0, 0.1F + wallH / 2, 0}, {hw, wallH / 2 + 0.3F, hl}, kPlaster);
  } else {  // hollow, with a way in at +Z
    const float mid = 0.1F + wallH / 2, high = wallH / 2 + 0.3F, t = 0.09F, beside = (hw - 0.52F) / 2;
    for (float a : {-1.0F, 1.0F}) {
      s.box({a * (hw - t), mid, 0}, {t, high, hl}, kPlaster);
      s.box({a * (0.52F + beside), mid, hl - t}, {beside, high, t}, kPlaster);
    }
    s.box({0, mid, -hl + t}, {hw, high, t}, kPlaster);
    s.box({0, (2.06F + wallH + 0.4F) / 2, hl - t}, {0.54F, (wallH + 0.4F - 2.06F) / 2, t}, kPlaster);
  }
  for (int side = 0; side < 4; side++) {
    const bool alongX = side < 2;
    const float len = alongX ? w : l, off = alongX ? hl : hw, sign = side % 2 ? -1.0F : 1.0F;
    for (int row = 0; row < 3; row++)
      for (float a = -len / 2 - 0.05F; a < len / 2; ) {
        const float n = d(0.28F, 0.55F);
        shadeOf(kStone, d(0.75F, 1.15F), c);
        const float mid = std::min(a + n / 2, len / 2);
        if (open && side == 0 && std::fabs(mid) < 0.75F) {
          a += n;
          continue;
        }
        const V3 p = alongX ? V3{mid, 0.05F + row * 0.27F, sign * off} : V3{sign * off, 0.05F + row * 0.27F, mid};
        s.box(p, alongX ? V3{n / 2 - 0.02F, 0.125F, d(0.10F, 0.16F)} : V3{d(0.10F, 0.16F), 0.125F, n / 2 - 0.02F}, c);
        a += n;
      }
    const int posts = std::max(2, static_cast<int>(len / 1.4F));
    for (int k = 0; k <= posts; k++) {
      const float a = -len / 2 + len * k / posts;
      const V3 p = alongX ? V3{a, wallH / 2 + 0.3F, sign * off} : V3{sign * off, wallH / 2 + 0.3F, a};
      s.box(p, {0.10F, wallH / 2 + 0.1F, 0.10F}, kBeam);
    }
    for (float y : {0.86F, wallH + 0.32F}) {
      if (open && side == 0 && y < 2) {
        const float beside = (hw + 0.12F - 0.6F) / 2;
        for (float a : {-1.0F, 1.0F}) s.box({a * (0.6F + beside), y, off}, {beside, 0.09F, 0.11F}, kBeam);
        continue;
      }
      const V3 p = alongX ? V3{0, y, sign * off} : V3{sign * off, y, 0};
      s.box(p, alongX ? V3{hw + 0.12F, 0.09F, 0.11F} : V3{0.11F, 0.09F, hl + 0.12F}, kBeam);
    }
  }
  // Gable ends (the ridge runs along Z).
  const Roof roof{hw, hl, wallH};
  const float ridge = roof.ridge(), over = Roof::over;
  auto lift = [&](float z) { return roof.lift(z); };
  auto roofY = [&](float x) { return roof.y(x); };
  for (float sign : {-1.0F, 1.0F}) {
    const int n = 14;
    for (int k = 0; k < n; k++) {
      const float x0 = -hw + w * k / n, x1 = -hw + w * (k + 1) / n, xm = (x0 + x1) / 2;
      (void)xm;
      const float bottom = wallH + 0.2F, up = lift(hl);
      const uint32_t base = static_cast<uint32_t>(s.v.size());
      const V3 n{0, 0, sign};
      s.vert({x0, bottom, sign * hl}, n, 0, 0, kPlaster);
      s.vert({x1, bottom, sign * hl}, n, 0, 0, kPlaster);
      s.vert({x1, std::max(roofY(x1) + up, bottom), sign * hl}, n, 0, 0, kPlaster);
      s.vert({x0, std::max(roofY(x0) + up, bottom), sign * hl}, n, 0, 0, kPlaster);
      for (int q : {0, 1, 2, 0, 2, 3}) s.i.push_back(base + q);
    }
    s.box({0, (ridge + wallH) / 2 + 0.1F, sign * (hl + 0.02F)}, {0.09F, (ridge - wallH) / 2 - 0.1F, 0.08F}, kBeam);
    s.box({0, wallH + w * 0.26F, sign * (hl + 0.03F)}, {hw * 0.56F, 0.08F, 0.08F}, kBeam);
    for (int half = -1; half <= 1; half += 2)  // barge boards
      for (int k = 0; k < 7; k++) {
        const float a = (hw + over) * k / 7, b = (hw + over) * (k + 1) / 7;
        const float ya = roofY(a), yb = roofY(b);
        s.box({half * (a + b) / 2, (ya + yb) / 2 - 0.05F + 0.36F, sign * (hl + over - 0.05F)},
              {std::hypot(b - a, yb - ya) / 2 + 0.03F, 0.13F, 0.07F}, kBeam, 0, half * std::atan2(yb - ya, b - a));
      }
  }
  // Tiles.
  const int rows = 11;
  for (int half = -1; half <= 1; half += 2)
    for (int r = 0; r < rows; r++) {
      const float a = (hw + over) * r / rows, b = (hw + over) * (r + 1) / rows;
      const float ya = roofY(a), yb = roofY(b), slope = std::atan2(yb - ya, b - a);
      const float tileL = std::hypot(b - a, yb - ya) / 2 * 1.22F;
      for (float z = -hl - over + (r % 2 ? 0.0F : 0.17F); z < hl + over; z += 0.35F) {
        const float moss = noise2(z * 0.7F + r * 0.4F + s.ox, half * 3.0F + r * 0.35F + s.oz);
        const float red[3] = {0.74F, 0.35F + 0.07F * d(), 0.23F}, green[3] = {0.44F, 0.48F, 0.24F};
        const float m = smooth(0.60F, 0.75F, moss), k = d(0.78F, 1.12F);
        for (int j = 0; j < 3; j++) c[j] = mix(red[j], green[j], m) * k;
        s.box({half * (a + b) / 2, (ya + yb) / 2 + 0.07F + d(0, 0.03F) + lift(z), z}, {tileL, 0.04F, 0.165F}, c,
              0, half * (slope + 0.10F));
      }
    }
  for (float z = -hl - over; z < hl + over; z += 0.42F) {
    const float red[3] = {0.62F, 0.27F, 0.16F};
    shadeOf(red, d(0.85F, 1.1F), c);
    s.box({0, ridge + 0.10F + lift(z + 0.2F), z + 0.2F}, {0.18F, 0.11F, 0.215F}, c);
  }
  // Door, on the +Z gable.
  const float doorC[3] = {0.40F, 0.25F, 0.14F};
  for (int k = -2; k <= 2; k++) {
    shadeOf(doorC, d(0.85F, 1.15F), c);
    const float up = 0.95F + 0.06F * (4 - k * k) * 0.5F, high = 0.92F + 0.03F * (4 - k * k);
    if (open) s.box({-0.52F, up, hl - 0.62F + k * 0.2F}, {0.05F, high, 0.095F}, c);  // stands open, inwards
    else s.box({k * 0.2F, up, hl + 0.09F}, {0.095F, high, 0.05F}, c);
  }
  s.box({-0.60F, 1.0F, hl + 0.12F}, {0.09F, 1.05F, 0.09F}, kStone);
  s.box({0.60F, 1.0F, hl + 0.12F}, {0.09F, 1.05F, 0.09F}, kStone);
  s.box({0, 2.18F, hl + 0.12F}, {0.72F, 0.12F, 0.10F}, kStone);
  s.box({0, 0.0F, hl + 0.55F}, {0.8F, 0.12F, 0.45F}, kStone);
  // Windows.
  auto window = [&](float x, float y, float z, bool onX) {
    const V3 pane = onX ? V3{0.02F, 0.38F, 0.32F} : V3{0.32F, 0.38F, 0.02F};
    glow.ox = s.ox, glow.oy = s.oy, glow.oz = s.oz, glow.turn = s.turn;
    glow.box({x, y, z}, pane, kGlow);
    for (float q : {-1.0F, 0.0F, 1.0F}) {
      s.box(onX ? V3{x, y, z + q * 0.33F} : V3{x + q * 0.33F, y, z}, onX ? V3{0.05F, 0.44F, q == 0 ? 0.02F : 0.05F} : V3{q == 0 ? 0.02F : 0.05F, 0.44F, 0.05F}, kBeam);
      s.box({x, y + q * 0.41F, z}, onX ? V3{0.05F, q == 0 ? 0.02F : 0.05F, 0.38F} : V3{0.38F, q == 0 ? 0.02F : 0.05F, 0.05F}, kBeam);
    }
  };
  window(hw + 0.07F, 1.75F, -hl * 0.45F, true);
  window(hw + 0.07F, 1.75F, hl * 0.45F, true);
  window(-hw - 0.07F, 1.75F, 0, true);
  window(0, wallH + w * 0.13F + 0.42F, hl + 0.05F, false);
  // Flower boxes under the long-side windows.
  const float leafy[3] = {0.33F, 0.47F, 0.18F};
  const float bloom[3][3] = {{0.86F, 0.42F, 0.40F}, {0.93F, 0.78F, 0.38F}, {0.62F, 0.50F, 0.82F}};
  leaves.ox = s.ox, leaves.oy = s.oy, leaves.oz = s.oz, leaves.turn = s.turn;
  for (float z : {-hl * 0.45F, hl * 0.45F}) {
    s.box({hw + 0.27F, 1.18F, z}, {0.16F, 0.12F, 0.46F}, kPlank);
    for (int k = 0; k < 26; k++)
      ivy(leaves, d, {hw + 0.28F + d(-0.12F, 0.14F), 1.36F + d(-0.06F, 0.14F), z + d(-0.44F, 0.44F)}, {0.5F, 0.6F, 0},
          k % 3 ? 0.13F : 0.08F, k % 3 ? leafy : bloom[k % 9 / 3]);
  }
  // Ivy climbing one front corner, and along the eave above it.
  for (int k = 0; k < 170; k++) {
    const float up = d(), spread = (1 - up * 0.75F) * 0.95F;
    const bool front = d() < 0.55F;
    const float in = d(0, spread) * d();
    ivy(leaves, d, front ? V3{-hw + in, 0.15F + up * (wallH + 0.3F), hl + 0.13F} : V3{-hw - 0.13F, 0.15F + up * (wallH + 0.3F), hl - in},
        front ? V3{0, 0.1F, 1} : V3{-1, 0.1F, 0}, d(0.12F, 0.22F), leafy);
  }
  // Bushes hugging the walls.
  for (int b = 0; b < 5; b++) {
    const float side = b % 2 ? 1.0F : -1.0F, bz = d(-hl, hl * 0.9F), size = d(0.35F, 0.6F);
    for (int k = 0; k < 60; k++) {
      const float cy = d(-0.2F, 1), g = d(0, 2 * kPi), r = std::sqrt(1 - cy * cy);
      const V3 n{r * std::cos(g), cy, r * std::sin(g)};
      ivy(leaves, d, {side * (hw + 0.45F) + n.x * size * 0.8F, 0.1F + n.y * size, bz + n.z * size}, n, d(0.14F, 0.24F), leafy);
    }
  }
  // A lantern by the door, a barrel or two.
  s.box({-0.86F, 2.0F, hl + 0.26F}, {0.03F, 0.03F, 0.22F}, kBeam);
  glow.box({-0.86F, 1.78F, hl + 0.42F}, {0.07F, 0.10F, 0.07F}, kGlow);
  s.box({-0.86F, 1.91F, hl + 0.42F}, {0.11F, 0.03F, 0.11F}, kBeam);
  s.box({-0.86F, 1.66F, hl + 0.42F}, {0.10F, 0.025F, 0.10F}, kBeam);
  barrel(s, {hw - 0.35F, 0, hl + 0.75F}, 0.34F);
  if (d() < 0.6F) barrel(s, {hw + 0.42F, 0, hl + 0.45F}, 0.30F);
  // Chimney.
  for (int k = 0; k < 12; k++) {
    shadeOf(kStone, d(0.75F, 1.1F), c);
    s.box({hw * 0.5F, roofY(hw * 0.5F) - 0.5F + k * 0.2F, -hl * 0.5F}, {d(0.30F, 0.34F), 0.095F, d(0.30F, 0.34F)}, c);
  }
  // A coloured banner by the door.
  const float cloth[4][3] = {{0.16F, 0.47F, 0.50F}, {0.72F, 0.24F, 0.26F}, {0.80F, 0.60F, 0.20F}, {0.42F, 0.30F, 0.55F}};
  const float* cl = cloth[static_cast<int>(d(0, 3.99F))];
  s.box({hw * 0.68F, 2.35F, hl + 0.35F}, {0.24F, 0.55F, 0.015F}, cl);
  s.box({hw * 0.68F, 2.93F, hl + 0.22F}, {0.30F, 0.035F, 0.035F}, kBeam);
}

// Height of the bridge's walking surface `x` metres from its middle; -100 off it.
float archTop(float x) {
  const float t = x / 14.5F;
  return std::fabs(t) > 1 ? -100.0F : 1.35F + 2.25F * std::cos(t * kPi / 2);
}

void bridge(Shape& s, Dice& d, float mid = 0, float z0 = 0) {
  float c[3];
  for (float a = -14.5F; a < 14.4F; a += 0.45F) {
    const float y = archTop(a + 0.2F), y2 = archTop(std::min(a + 0.65F, 14.5F));
    const float tilt = std::atan2(y2 - y, 0.45F);
    for (float z = -1.8F; z < 1.8F; z += 0.6F) {
      shadeOf(kStone, d(0.80F, 1.1F), c);
      s.box({mid + a + 0.22F, y - 0.12F, z0 + z + 0.3F}, {0.235F, 0.13F + d(0, 0.012F), 0.29F}, c, 0, tilt);
    }
    // The arch under it, and the parapets.
    const float t = a / 9.2F;
    const float under = std::fabs(t) < 1 ? -1.6F + 4.35F * std::sqrt(1 - t * t) : -2.5F;
    for (float side : {-1.0F, 1.0F}) {
      for (float q = under; q < y - 0.2F; q += 0.42F) {
        shadeOf(kStone, d(0.68F, 1.0F), c);
        s.box({mid + a + 0.22F, std::min(q + 0.2F, y - 0.2F), z0 + side * 1.95F}, {0.235F, 0.205F, d(0.2F, 0.25F)}, c);
      }
      shadeOf(kStone, d(0.85F, 1.12F), c);
      s.box({mid + a + 0.22F, y + 0.33F, z0 + side * 2.0F}, {0.235F, 0.36F, d(0.17F, 0.21F)}, c, 0, tilt);
    }
    if (std::fabs(t) < 1) {
      shadeOf(kStone, 0.6F, c);
      s.box({mid + a + 0.22F, under + 0.1F, z0}, {0.24F, 0.12F, 1.8F}, c);
    }
  }
  for (float e : {-14.3F, 14.3F})
    for (float side : {-1.0F, 1.0F}) {
      s.box({mid + e, 1.9F, z0 + side * 2.05F}, {0.36F, 0.95F, 0.36F}, kStone);
      s.box({mid + e, 2.95F, z0 + side * 2.05F}, {0.45F, 0.12F, 0.45F}, kStone);
    }
}

// From x0, 14.5 m long towards +x; `z0` is its middle line.
void dock(Shape& s, Dice& d, float x0 = 0, float z0 = 0) {
  float c[3];
  for (float x = x0; x < x0 + 14.5F; x += 0.32F) {
    shadeOf(kPlank, d(0.8F, 1.15F), c);
    s.box({x + 0.15F, 1.49F, z0 + d(-0.05F, 0.05F)}, {0.145F, 0.05F, 1.32F}, c, 0, d(-0.02F, 0.02F));
  }
  for (float x = x0 + 1; x < x0 + 15; x += 3.3F)
    for (float z : {z0 - 1.2F, z0 + 1.2F}) s.tube({x, -3, z}, {x, 2.35F, z}, 0.17F, 0.15F, kBeam);
}

void tree(Shape& wood, Shape& leaves, Dice& d, const float tint[3]) {
  const float h = d(4.2F, 5.6F);
  const float bark[3] = {0.50F, 0.39F, 0.29F};
  const V3 bend{d(-0.5F, 0.5F), h * 0.55F, d(-0.5F, 0.5F)}, top{bend.x * 1.6F, h, bend.z * 1.6F};
  wood.tube({0, -0.6F, 0}, {bend.x * 0.2F, 0.7F, bend.z * 0.2F}, 0.55F, 0.30F, bark);
  wood.tube({bend.x * 0.2F, 0.7F, bend.z * 0.2F}, bend, 0.30F, 0.23F, bark);
  wood.tube(bend, top, 0.23F, 0.09F, bark);
  int card = 0;
  const int blobs = 8;
  for (int b = 0; b < blobs; b++) {
    const float g = b * 2.4F, r = b == 0 ? 0.0F : d(1.2F, 1.9F);
    const V3 at{top.x + std::cos(g) * r, h * (b == 0 ? 1.18F : d(0.74F, 1.08F)), top.z + std::sin(g) * r};
    if (b) wood.tube(bend, {at.x, at.y - 0.4F, at.z}, 0.12F, 0.04F, bark, 6);
    const float size = b == 0 ? 1.6F : d(1.15F, 1.65F);
    for (int k = 0; k < 95; k++) {
      const float cy = d(-1, 1), a = d(0, 2 * kPi), sy = std::sqrt(1 - cy * cy);
      const V3 n{sy * std::cos(a), cy, sy * std::sin(a)};
      const float out = size * d(0.72F, 1.0F);
      const V3 p{at.x + n.x * out, at.y + n.y * out * 0.8F, at.z + n.z * out};
      // A card facing roughly outwards, lit as if the clump were a ball.
      V3 f{n.x + d(-0.7F, 0.7F), n.y + d(-0.7F, 0.7F), n.z + d(-0.7F, 0.7F)};
      const float fl = std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z) + 1e-4F;
      f = {f.x / fl, f.y / fl, f.z / fl};
      V3 u = std::fabs(f.y) > 0.9F ? V3{1, 0, 0} : V3{f.z, 0, -f.x};
      const float ul = std::sqrt(u.x * u.x + u.y * u.y + u.z * u.z);
      u = {u.x / ul, u.y / ul, u.z / ul};
      const V3 w{f.y * u.z - f.z * u.y, f.z * u.x - f.x * u.z, f.x * u.y - f.y * u.x};
      const float q = d(0.36F, 0.56F);
      V3 ln{p.x - top.x * 0.8F, (p.y - h * 0.85F) * 1.2F, p.z - top.z * 0.8F};
      const float ll = std::sqrt(ln.x * ln.x + ln.y * ln.y + ln.z * ln.z) + 1e-4F;
      ln = {ln.x / ll * 0.6F + n.x * 0.4F, ln.y / ll * 0.6F + n.y * 0.4F, ln.z / ll * 0.6F + n.z * 0.4F};
      float c[3];
      shadeOf(tint, d(0.82F, 1.12F) * (0.80F + 0.25F * (p.y / h)), c);
      const uint32_t base = static_cast<uint32_t>(leaves.v.size());
      const float cu = static_cast<float>(card % 64), cv = static_cast<float>(card / 64);
      card++;
      for (int e = 0; e < 4; e++) {
        const float su = e == 0 || e == 3 ? -1.0F : 1.0F, sv = e < 2 ? -1.0F : 1.0F;
        leaves.vert({p.x + (u.x * su + w.x * sv) * q, p.y + (u.y * su + w.y * sv) * q, p.z + (u.z * su + w.z * sv) * q},
                    ln, cu + (su > 0 ? 0.995F : 0.005F), cv + (sv > 0 ? 0.995F : 0.005F), c);
      }
      for (int e : {0, 1, 2, 0, 2, 3}) leaves.i.push_back(base + e);
    }
  }
}

M::Instance place(float x, float y, float z, float turn, float size, float r = 1, float g = 1, float b = 1) {
  const float c = std::cos(turn) * size, s = std::sin(turn) * size;
  return {{c, 0, s, x, 0, size, 0, y, -s, 0, c, z}, {r, g, b, 1}};
}

void boulder(Shape& rock) {
  const uint32_t rings = 7, segs = 10;
  for (uint32_t a = 0; a <= rings; a++)
    for (uint32_t b = 0; b <= segs; b++) {
      const float p = kPi * a / rings, t = 2 * kPi * (b % segs) / segs;
      const V3 n{std::sin(p) * std::cos(t), std::cos(p), std::sin(p) * std::sin(t)};
      const float r = 0.75F + 0.5F * noise2(n.x * 1.7F + 4 + n.y, n.z * 1.7F + 9);
      rock.vert({n.x * r, n.y * r * 0.7F, n.z * r}, n, 0, 0, kStone);
    }
  for (uint32_t a = 0; a < rings; a++)
    for (uint32_t b = 0; b < segs; b++) {
      const uint32_t k = a * (segs + 1) + b;
      for (uint32_t q : {k, k + 1, k + segs + 1, k + 1, k + segs + 2, k + segs + 1}) rock.i.push_back(q);
    }
}

// A far stand-in for a shape made of leaf cards: every n-th card, bigger, so
// the crown keeps its shape.
Shape fewerCards(const Shape& leaves, size_t keep, float grow) {
  Shape o;
  for (size_t q = 0; q + 3 < leaves.v.size(); q += 4 * keep) {
    float mid[3] = {0, 0, 0};
    for (int e = 0; e < 4; e++)
      for (int a = 0; a < 3; a++) mid[a] += leaves.v[q + e].pos[a] / 4;
    const auto base = static_cast<uint32_t>(o.v.size());
    for (int e = 0; e < 4; e++) {
      M::Vertex v = leaves.v[q + e];
      for (int a = 0; a < 3; a++) v.pos[a] = mid[a] + (v.pos[a] - mid[a]) * grow;
      o.v.push_back(v);
    }
    for (uint32_t e : {0u, 1u, 2u, 0u, 2u, 3u}) o.i.push_back(base + e);
  }
  return o;
}

}  // namespace
