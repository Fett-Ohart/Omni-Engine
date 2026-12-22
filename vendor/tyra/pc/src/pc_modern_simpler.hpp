/*
# TyraX PC target - simpler shapes for things far away, for the modern draw
# path. Licensed under Apache License 2.0
#
# The work is done by meshoptimizer (MIT, vendor/meshoptimizer). A corner that
# is left keeps its own normal, picture spot, colour and joints.
*/
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "pc_modern.hpp"
#if __has_include("meshoptimizer.h")
#include "meshoptimizer.h"
#define TYRA_PC_SIMPLER 1
#else
#pragma message("pc_modern_simpler.hpp: meshoptimizer.h isn't on the include path (vendor/meshoptimizer/src), so no shape gets simpler")
#endif

namespace Tyra {
namespace Platform {
namespace Modern {

// False when it would save less than a quarter.
inline bool simpler(const std::vector<Vertex>& v, const std::vector<uint32_t>& i, float part, float most,
                    std::vector<Vertex>& outV, std::vector<uint32_t>& outI) {
#ifdef TYRA_PC_SIMPLER
  if (i.size() < 192) return false;
  // What else has to stay in place besides the corners, and how much it matters.
  constexpr size_t kMore = 8;
  std::vector<float> more;
  more.reserve(v.size() * kMore);
  for (const Vertex& q : v) {
    more.insert(more.end(), {q.normal[0], q.normal[1], q.normal[2], q.uv[0], q.uv[1]});
    for (int c = 0; c < 3; c++) more.push_back(static_cast<float>(q.color[c]) / 255.0F);
  }
  const float matters[kMore] = {0.5F, 0.5F, 0.5F, 1, 1, 0.5F, 0.5F, 0.5F};
  const size_t want = std::max<size_t>(static_cast<size_t>(static_cast<float>(i.size() / 3) * part), 32) * 3;
  // Loose bits may vanish; far away, seams of a picture may be crossed.
  const unsigned how = meshopt_SimplifyPrune | (part < 0.15F ? static_cast<unsigned>(meshopt_SimplifyPermissive) : 0U);
  outI.resize(i.size());
  outI.resize(meshopt_simplifyWithAttributes(outI.data(), i.data(), i.size(), v[0].pos, v.size(), sizeof(Vertex), more.data(), kMore * 4, matters, kMore,
                                             nullptr, want, most, how, nullptr));
  if (outI.empty() || outI.size() * 4 > i.size() * 3) return false;
  std::vector<uint32_t> at(v.size(), ~0U);
  outV.clear();
  for (uint32_t& k : outI) {
    if (at[k] == ~0U) at[k] = static_cast<uint32_t>(outV.size()), outV.push_back(v[k]);
    k = at[k];
  }
  return true;
#else
  (void)v, (void)i, (void)part, (void)most, (void)outV, (void)outI;
  return false;
#endif
}

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
