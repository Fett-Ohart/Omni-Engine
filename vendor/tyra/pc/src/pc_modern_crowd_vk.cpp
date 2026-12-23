/*
# TyraX PC target - many bodies moving at once (pc_modern_crowd.hpp), Vulkan
# build.
# Licensed under Apache License 2.0
*/
#include "pc_modern_crowd.hpp"

#include "pc_modern.hpp"

namespace Tyra {
namespace Platform {
namespace Modern {
namespace Crowd {

int add(const Bones& bones, const Move& one, const Move& two, Doing* bodies, int many, float dt, float faster) {
  int first = -1;
  float rows[kJoints][12], whole[kJoints][16];
  for (int b = 0; b < many; b++) {
    live(bodies[b], dt, faster);
    pose(bones, one, two, bodies[b], rows);
    for (int j = 0; j < kJoints; j++)
      for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 3; r++) whole[j][c * 4 + r] = rows[j][r * 4 + c];
        whole[j][c * 4 + 3] = c == 3 ? 1.0F : 0.0F;
      }
    const int at = addSkin(&whole[0][0], kJoints);
    if (first < 0) first = at;
  }
  return first;
}

}  // namespace Crowd
}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
