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

}  // namespace Ps3Orders
