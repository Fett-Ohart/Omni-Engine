/*
# TyraX PS3 target - the orders that load a body's joints. They are written once
# a picture and called by every pass that draws the body: the graphics chip can be
# sent somewhere else in the middle of its orders and come back.
# Licensed under Apache License 2.0
*/
#pragma once

#include <stdint.h>

namespace Ps3Orders {

// The places in shaders/ps3_modern_vertex.cgh that never move.
constexpr uint32_t kRowAt = 252, kJointAt = 256;
constexpr uint32_t kReturn = 0x00020000, kCall = 0x00000002;
/** `many` numbers of four into the vertex program's memory, from `at` on. */
constexpr uint32_t loadOrder(uint32_t many) { return (many * 4 + 1) << 18 | 0x1EFC; }

// Orders of nothing in front keep the numbers on steps of 16 bytes.
struct JointOrder {
  uint32_t nothing[2], order, at;
  float row[8][4];
};
/** A body's joints: eight rows an order (what is left of the last one is zeros,
 * orders of nothing), then back to where the call came from. */
constexpr uint32_t jointBytes(uint32_t joints) { return (joints * 3 + 7) / 8 * sizeof(JointOrder) + 16; }
inline void jointOrders(void* to, const float (*rows)[4], uint32_t joints) {
  auto* o = static_cast<JointOrder*>(to);
  for (uint32_t r = 0; r < joints * 3; o++) {
    const uint32_t many = joints * 3 - r < 8 ? joints * 3 - r : 8;
    *o = {{0, 0}, loadOrder(many), kJointAt + r, {}};
    __builtin_memcpy(o->row, rows + r, many * 16);
    r += many;
  }
  *reinterpret_cast<uint32_t*>(o) = kReturn;
}

// --- changing slowly from one shape to the next (Scene::fade): over the last
// stretch the simpler shape takes more and more of the dots, the other one the
// rest. The chip leaves out dots by a pattern of its own, so that no program has
// to. Way 0 is all of the dots, 1 to 15 all but so many of 16, and 16 more than
// that just those.
constexpr uint32_t kWays = 32;
struct WayOrder {
  uint32_t order, pattern[32], back;
};
constexpr uint32_t kPattern = 32 << 18 | 0x1480, kPatternOn = 1 << 18 | 0x147C;  // NV30_3D_POLYGON_STIPPLE in nouveau's papers
inline bool dotOf(uint32_t way, uint32_t x, uint32_t y) {
  constexpr uint8_t kPlace[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  const uint32_t place = kPlace[y & 3][x & 3];
  return way > 16 ? place < way - 16 : place >= way;
}
inline void wayOrders(WayOrder (&to)[kWays]) {
  for (uint32_t w = 0; w < kWays; w++) {
    to[w].order = kPattern, to[w].back = kReturn;
    for (uint32_t y = 0; y < 32; y++) {
      uint32_t row = 0;
      for (uint32_t x = 0; x < 32; x++) row |= static_cast<uint32_t>(dotOf(w, x, y)) << x;
      to[w].pattern[y] = row;
    }
  }
}
/** What to draw of something: how far the next shape has come (0..1; none: below
 * 0) and how much of it there is at all. `mine` or `next` below 0: not that one. */
struct Ways {
  int mine, next;
};
inline Ways waysOf(float next, float shown) {
  const int part = next > 0 ? static_cast<int>(next * 16 + 0.5F) : 0, gone = shown < 1 ? 16 - static_cast<int>((shown > 0 ? shown : 0) * 16 + 0.5F) : 0;
  if (part > 15) return {-1, 0};
  if (part > 0) return {part, 16 + part};
  return {gone > 15 ? -1 : gone, -1};
}

}  // namespace Ps3Orders
