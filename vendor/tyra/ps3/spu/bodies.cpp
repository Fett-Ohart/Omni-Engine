/*
# TyraX PS3 target - moving the joints of a few bodies is one job for an SPU
# (pc_modern_crowd.hpp).
# Licensed under Apache License 2.0
*/
#include "../../pc/src/pc_modern_crowd.hpp"
#include "kit.h"

namespace OmniSpu {

namespace Crowd = Tyra::Platform::Modern::Crowd;

namespace {
struct Crew {
  Crowd::Bones bones;
  Crowd::Move moves[2];
  Crowd::Doing bodies[kBodiesAJob];
  float rows[2][Crowd::kJoints][12] __attribute__((aligned(16)));
};
}  // namespace

/** a[0] bones, a[1] and a[2] the moves, a[3] the bodies, a[4] where the joints
 * go, three rows each, a[5] how many (kBodiesAJob at most), f[6] time gone by,
 * f[7] faster. */
void pose(Job& job) {
  auto& [bones, moves, bodies, rows] = roomFor<Crew>();
  const uint32_t many = job.a[5];
  get(&bones, job.a[0], (sizeof(bones) + 15) & ~15U, 2);
  get(&moves[0], job.a[1], sizeof(Crowd::Move), 2), get(&moves[1], job.a[2], sizeof(Crowd::Move), 2);
  get(bodies, job.a[3], many * sizeof(Crowd::Doing), 2);
  settle(2);
  for (uint32_t b = 0; b < many; b++) {
    Crowd::live(bodies[b], job.f[6], job.f[7]);
    settle(4 + (b & 1));  // the last one but one is on its way
    Crowd::pose(bones, moves[0], moves[1], bodies[b], rows[b & 1]);
    put(rows[b & 1], job.a[4] + b * sizeof(rows[0]), sizeof(rows[0]), 4 + (b & 1));
  }
  put(bodies, job.a[3], many * sizeof(Crowd::Doing), 2);
}

}  // namespace OmniSpu
