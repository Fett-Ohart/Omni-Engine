/*
# TyraX PC target - simpler shapes for things far away, for the modern draw
# path. Licensed under Apache License 2.0
#
# The work is done by meshoptimizer (MIT, vendor/meshoptimizer). A corner that
# is left keeps its own normal, picture spot, colour and joints.
#
# A PS3 has little time and memory for that, so a PC does it beforehand: run the
# game there with TYRA_PC_SIMPLER=<folder>, and what is worked out is also
# written into that folder, a small file for each shape. A PS3 game that has
# them in simpler/ beside it reads them instead (docs/ps3-target.md).
*/
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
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

// The file for one shape: what its corners are joined to, how simple it is to
// get, and a few of its places to the next eighth of a metre. The odd number: a PS3 works
// places out a hair differently, and round ones must not lie on the edge of two.
// Now and then one does all the same: each file is there a second time under a
// name without the places, and that one is tried next. The PS3 and the 360 read
// them from `simpler/` beside the program.
inline std::string simplerFile(const std::vector<Vertex>& v, const std::vector<uint32_t>& i, float part, float most, bool across, bool places = true) {
  uint32_t h = 2166136261U;
  const auto add = [&h](uint32_t k) { h = (h ^ k) * 16777619U, h ^= h >> 15; };
  add(static_cast<uint32_t>(v.size())), add(static_cast<uint32_t>(part * 10000 + 0.5F)), add(static_cast<uint32_t>(most * 10000 + 0.5F));
  if (across) add(1);
  for (const uint32_t k : i) add(k);
  for (size_t k = 0; k < 8 && places && !v.empty(); k++)
    for (const float at : v[k * (v.size() - 1) / 7].pos) add(static_cast<uint32_t>(static_cast<int>(at * 8 + 4000.4137F)));
  char name[24];
  std::snprintf(name, sizeof(name), places ? "/%08x.few" : "/%08x.any", static_cast<unsigned>(h));
  return name;
}
// The file: how many corners are left, then which, the high byte first.
inline void keepSimpler(const std::string& file, const std::vector<uint32_t>& left) {
  FILE* f = std::fopen(file.c_str(), "wb");
  if (!f) return;
  const auto put = [f](uint32_t k) {
    for (int by = 24; by >= 0; by -= 8) std::fputc(static_cast<int>(k >> by & 255), f);
  };
  put(static_cast<uint32_t>(left.size()));
  for (const uint32_t k : left) put(k);
  std::fclose(f);
}
inline bool readSimpler(const std::string& file, size_t corners, size_t most, std::vector<uint32_t>& left) {
  FILE* f = std::fopen(file.c_str(), "rb");
  if (!f) return false;
  unsigned char four[4] = {};
  const auto number = [&four] { return static_cast<uint32_t>(four[0]) << 24 | static_cast<uint32_t>(four[1]) << 16 | static_cast<uint32_t>(four[2]) << 8 | four[3]; };
  bool fine = std::fread(four, 1, 4, f) == 4 && number() <= most;
  left.resize(fine ? number() : 0);
  for (uint32_t& k : left) fine = fine && std::fread(four, 1, 4, f) == 4 && number() < corners, k = fine ? number() : 0;
  std::fclose(f);
  return fine;
}

// False when it would save less than a quarter. `which`: which of v's corners are left.
inline bool simpler(const std::vector<Vertex>& v, const std::vector<uint32_t>& i, float part, float most,
                    std::vector<Vertex>& outV, std::vector<uint32_t>& outI, std::vector<uint32_t>* which = nullptr, bool across = false) {
#ifdef TYRA_PC_SIMPLER
  if (i.size() < 192) return false;
#if defined(TYRA_PS3) || defined(TYRA_XBOX360)
  if (!readSimpler("simpler" + simplerFile(v, i, part, most, across), v.size(), i.size(), outI) && !readSimpler("simpler" + simplerFile(v, i, part, most, across, false), v.size(), i.size(), outI))
#endif
  {
#if defined(TYRA_PS3) || defined(TYRA_XBOX360)
    std::printf("TyraX console: no simpler%s: working out a shape of %d triangles here\n", simplerFile(v, i, part, most, across).c_str(), static_cast<int>(i.size() / 3));
#endif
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
    const unsigned how = meshopt_SimplifyPrune | (across || part < 0.15F ? static_cast<unsigned>(meshopt_SimplifyPermissive) : 0U);
    outI.resize(i.size());
    outI.resize(meshopt_simplifyWithAttributes(outI.data(), i.data(), i.size(), v[0].pos, v.size(), sizeof(Vertex), more.data(), kMore * 4, matters, kMore,
                                               nullptr, want, most, how, nullptr));
#if !defined(TYRA_PS3) && !defined(TYRA_XBOX360)
    static const char* const folder = std::getenv("TYRA_PC_SIMPLER");
    if (folder) keepSimpler(folder + simplerFile(v, i, part, most, across), outI), keepSimpler(folder + simplerFile(v, i, part, most, across, false), outI);
#endif
  }
  if (outI.empty() || outI.size() * 4 > i.size() * 3) return false;
  std::vector<uint32_t> at(v.size(), ~0U);
  uint32_t many = 0;
  for (const uint32_t k : outI)
    if (at[k] == ~0U) at[k] = many++;
  outV.resize(many);  // at once: a list that grows needs three times its room
  if (which) {
    which->resize(many);
    for (const uint32_t k : outI) (*which)[at[k]] = k;
  }
  for (uint32_t& k : outI) outV[at[k]] = v[k], k = at[k];
  return true;
#else
  (void)v, (void)i, (void)part, (void)most, (void)outV, (void)outI, (void)which;
  return false;
#endif
}

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
