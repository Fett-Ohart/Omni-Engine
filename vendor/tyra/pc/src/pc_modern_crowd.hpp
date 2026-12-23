/*
# TyraX PC target - many bodies moving at once (docs/modern-view.md). Plain code
# without memory of its own: on PS3 the same lines run on the SPUs
# (vendor/tyra/ps3/spu).
# Licensed under Apache License 2.0
*/
#pragma once

#ifdef __SPU__
#define TYRA_CROWD_ROOT(v) __builtin_sqrtf(v)
#else
#include <cmath>
#define TYRA_CROWD_ROOT(v) std::sqrt(v)
#endif

namespace Tyra {
namespace Platform {
namespace Modern {
namespace Crowd {

constexpr int kJoints = 24, kKeys = 16;

struct Turn {
  float x, y, z, w;
};
/** A move: every joint's turn at every key. */
struct alignas(16) Move {
  Turn key[kKeys][kJoints];
};
struct alignas(16) Bones {
  int parent[kJoints];
  float at[kJoints][3];    // from the parent, metres
  float rest[kJoints][3];  // from the feet, standing
};
/** What one body is doing. */
struct alignas(16) Doing {
  float x, y, z;
  float turn[2];  // sine and cosine of where it faces
  float when[2];  // 0..1 through each of the two moves
  float second;   // how much of the second
};

inline Turn between(const Turn& a, const Turn& b, float t) {
  const float s = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0 ? -t : t, r = 1 - t;
  const Turn q = {a.x * r + b.x * s, a.y * r + b.y * s, a.z * r + b.z * s, a.w * r + b.w * s};
  const float n = 1 / TYRA_CROWD_ROOT(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  return {q.x * n, q.y * n, q.z * n, q.w * n};
}

/** Two moves mixed, down the joints, to the matrices the picture needs: three
 * rows of four each. */
inline void pose(const Bones& b, const Move& one, const Move& two, const Doing& d, float out[kJoints][12]) {
  float world[kJoints][12];  // three rows of four
  int key[2], after[2];
  float part[2];
  for (int m = 0; m < 2; m++) {
    const float at = d.when[m] * kKeys;
    key[m] = static_cast<int>(at) % kKeys, after[m] = (key[m] + 1) % kKeys, part[m] = at - static_cast<float>(static_cast<int>(at));
  }
  const float s = d.turn[0], c = d.turn[1];
  const float root[12] = {c, 0, s, d.x, 0, 1, 0, d.y, -s, 0, c, d.z};
  for (int j = 0; j < kJoints; j++) {
    const Turn q = between(between(one.key[key[0]][j], one.key[after[0]][j], part[0]),
                           between(two.key[key[1]][j], two.key[after[1]][j], part[1]), d.second);
    const float x2 = q.x * 2, y2 = q.y * 2, z2 = q.z * 2;
    const float xx = q.x * x2, yy = q.y * y2, zz = q.z * z2, xy = q.x * y2, xz = q.x * z2, yz = q.y * z2, wx = q.w * x2, wy = q.w * y2, wz = q.w * z2;
    const float own[12] = {1 - yy - zz, xy - wz, xz + wy, b.at[j][0], xy + wz, 1 - xx - zz, yz - wx, b.at[j][1], xz - wy, yz + wx, 1 - xx - yy, b.at[j][2]};
    const float* up = b.parent[j] < 0 ? root : world[b.parent[j]];
    for (int r = 0; r < 3; r++) {
      const float* u = up + r * 4;
      for (int k = 0; k < 4; k++) world[j][r * 4 + k] = u[0] * own[k] + u[1] * own[4 + k] + u[2] * own[8 + k] + (k == 3 ? u[3] : 0);
    }
    float* o = out[j];
    for (int r = 0; r < 3; r++) {
      const float* w = world[j] + r * 4;
      for (int k = 0; k < 3; k++) o[r * 4 + k] = w[k];
      o[r * 4 + 3] = w[3] - w[0] * b.rest[j][0] - w[1] * b.rest[j][1] - w[2] * b.rest[j][2];
    }
  }
}
/** A body's time goes on. */
inline void live(Doing& d, float dt, float faster) {
  for (int m = 0; m < 2; m++) {
    d.when[m] += dt * (m ? faster : 1.0F);
    d.when[m] -= static_cast<float>(static_cast<int>(d.when[m]));
  }
}

#ifndef __SPU__
/** Moves all of them on by `dt` moves' worth of time (one a second for the
 * first, `faster` times that for the second) and gives their joints to the next
 * picture: body k has the skin (first + k * kJoints). Don't touch `bodies` or the
 * moves until render() is back. */
int add(const Bones& bones, const Move& one, const Move& two, Doing* bodies, int many, float dt, float faster = 1);
#endif

}  // namespace Crowd
}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
