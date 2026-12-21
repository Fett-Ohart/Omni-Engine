/*
# ______       ____   ___
#   |     \/   ____| |___|
#   |     |   |   \  |   |
#-----------------------------------------------------------------------
# Copyright 2026, tyra - https://github.com/h4570/tyrav2
# Licensed under Apache License 2.0
*/

// Skinning on the NV2A (platform/xbox_skin.hpp, docs/xbox-target.md
// "Skinning"). Per model part, once: the bind pose repacked into the
// vertex words xbox_skin.vp reads, the part's own joint list (its local
// joint numbers keep the constants small) and each joint's bind-pose box.
// Per frame and part: the joints' matrix rows and the skinned bounds - no
// per-vertex work on the CPU.

#include "platform/xbox_skin.hpp"

#include <cfloat>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace Tyra {
namespace Platform {
namespace XboxSkin {
namespace {

struct BindData {
  const Vec4* source = nullptr;  // the bind's positions, to spot a reused address
  bool ok = false;               // false: more than MaxJoints joints
  std::vector<uint32_t> words;   // count x 12
  std::vector<u8> joints;        // local -> palette index
  std::vector<float> boxes;      // local -> min xyz, max xyz
};

struct Entry {
  const SkelInstance::PartBind* bind = nullptr;
  u32 count = 0;
  uint32_t tag = 0;
  std::vector<float> rows;  // joints x 12
  DrawPart draw{};
};

std::unordered_map<const SkelInstance::PartBind*, BindData>& binds() {
  static std::unordered_map<const SkelInstance::PartBind*, BindData> map;
  return map;
}
std::unordered_map<const Vec4*, Entry>& entries() {
  static std::unordered_map<const Vec4*, Entry> map;
  return map;
}

// A registered output carries this in vertex 0's w: 1.0 with a counter in
// the low mantissa bits (1.0000001 and so on - harmless to anything that
// reads w). The CPU skin and the bind-pose fill write exactly 1.0, so an
// array someone else has since written no longer matches.
uint32_t nextTag() {
  static uint32_t counter = 0;
  counter = counter % 0x7FFFFEu + 1u;
  return 0x3F800000u + counter;
}

uint32_t bitsOf(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
float floatOf(uint32_t u) {
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}

const BindData& bindData(const SkelInstance::PartBind& bind, u32 count) {
  BindData& b = binds()[&bind];
  if (b.source == bind.bindPositions.data() && b.words.size() == count * 12u)
    return b;
  b = BindData{};
  b.source = bind.bindPositions.data();

  // the part's joints, in order of first use
  int local[256];
  for (int& l : local) l = -1;
  const size_t corners = bind.influences.size();
  for (size_t k = 0; k < corners; k++) {
    const u8 n = bind.influences[k];
    const u8 used = n >= 3 ? 4 : n;
    for (u8 i = 0; i < used; i++) {
      const u8 j = bind.sortedJoints[k * 4 + i];
      if (local[j] < 0) {
        local[j] = static_cast<int>(b.joints.size());
        b.joints.push_back(j);
      }
    }
  }
  b.ok = b.joints.size() <= MaxJoints;
  if (!b.ok) return b;
  b.boxes.assign(b.joints.size() * 6, 0.0F);
  for (size_t l = 0; l < b.joints.size(); l++) {
    for (int e = 0; e < 3; e++) {
      b.boxes[l * 6 + e] = FLT_MAX;
      b.boxes[l * 6 + 3 + e] = -FLT_MAX;
    }
  }

  // the vertex words, by the unique-corner packing (skinSource)
  b.words.resize(static_cast<size_t>(count) * 12);
  std::vector<u32> cornerOf(count);
  u32 c = 0;
  for (u32 v = 0; v < count; v++) {
    const u32 s = bind.skinSource[v];
    cornerOf[v] = s == v ? c++ : cornerOf[s];
    const u32 k = cornerOf[v];
    const Vec4& p = bind.bindPositions[k];
    const Vec4& nm = bind.bindNormals[k];
    const u8 n = bind.influences[k];
    const u8 used = n >= 3 ? 4 : n;
    float w[4] = {0.0F, 0.0F, 0.0F, 0.0F};
    int16_t slot[4] = {0, 0, 0, 0};
    for (u8 i = 0; i < used; i++) {
      w[i] = used == 1 ? 1.0F : bind.skinWeights[k].xyzw[i];
      const int l = local[bind.sortedJoints[k * 4 + i]];
      slot[i] = static_cast<int16_t>(l * 3);
      if (s == v && w[i] > 0.0F)
        for (int e = 0; e < 3; e++) {
          float& lo = b.boxes[l * 6 + e];
          float& hi = b.boxes[l * 6 + 3 + e];
          if (p.xyzw[e] < lo) lo = p.xyzw[e];
          if (p.xyzw[e] > hi) hi = p.xyzw[e];
        }
    }
    uint32_t* o = &b.words[static_cast<size_t>(v) * 12];
    std::memcpy(o, p.xyzw, 12);      // attribute 0: position
    std::memcpy(o + 3, w, 16);       // attribute 1: weights
    std::memcpy(o + 7, nm.xyzw, 12);  // attribute 2: normal
    std::memcpy(o + 10, slot, 8);    // attribute 4: joint slots (S32K)
  }
  return b;
}

}  // namespace

bool skinPart(Vec4* outV, Vec4* outN, const SkelInstance::PartBind& bind,
              u32 count, const M4x4* palette, size_t paletteSize,
              float* bmin, float* bmax) {
#if defined(TYRA_XBOX_CPU_LIGHTING)
  (void)outV; (void)outN; (void)bind; (void)count; (void)palette;
  (void)paletteSize; (void)bmin; (void)bmax;
  return false;
#else
  if (!outV || !outN || count == 0) return false;
  const BindData& b = bindData(bind, count);
  if (!b.ok) return false;
  for (u8 j : b.joints)
    if (j >= paletteSize) return false;

  Entry& e = entries()[outV];
  const bool holdsBind = e.bind == &bind && e.count == count &&
                         bitsOf(outV[0].w) == e.tag;
  if (!holdsBind) {
    // the bind pose, for whoever reads the arrays on the CPU
    for (u32 v = 0; v < count; v++) {
      const uint32_t* w = &b.words[static_cast<size_t>(v) * 12];
      std::memcpy(outV[v].xyzw, w, 12);
      outV[v].w = 1.0F;
      std::memcpy(outN[v].xyzw, w + 7, 12);
      outN[v].w = 1.0F;
    }
    e.bind = &bind;
    e.count = count;
    e.tag = nextTag();
    outV[0].w = floatOf(e.tag);
  }

  // the joints' rows 0..2 (column-major palette: row r = m[r], m[4+r], ...)
  const size_t joints = b.joints.size();
  e.rows.resize(joints * 12);
  for (size_t l = 0; l < joints; l++) {
    const float* m = palette[b.joints[l]].data;
    float* r = &e.rows[l * 12];
    for (int row = 0; row < 3; row++)
      for (int col = 0; col < 4; col++) r[row * 4 + col] = m[col * 4 + row];
    // the skinned bounds: this joint's bind box, moved by the joint
    const float* box = &b.boxes[l * 6];
    if (box[0] > box[3]) continue;  // no vertex leans on it
    for (int corner = 0; corner < 8; corner++) {
      const float x = box[(corner & 1) ? 3 : 0];
      const float y = box[(corner & 2) ? 4 : 1];
      const float z = box[(corner & 4) ? 5 : 2];
      for (int a = 0; a < 3; a++) {
        const float t = m[a] * x + m[4 + a] * y + m[8 + a] * z + m[12 + a];
        if (t < bmin[a]) bmin[a] = t;
        if (t > bmax[a]) bmax[a] = t;
      }
    }
  }
  e.draw.vertexWords = b.words.data();
  e.draw.jointRows = e.rows.data();
  e.draw.joints = static_cast<u32>(joints);
  return true;
#endif
}

const DrawPart* find(const Vec4* vertices, u32 count) {
  if (!vertices || count == 0) return nullptr;
  auto& map = entries();
  if (map.empty()) return nullptr;
  const auto it = map.find(vertices);
  if (it == map.end()) return nullptr;
  const Entry& e = it->second;
  if (e.count != count || bitsOf(vertices[0].w) != e.tag) return nullptr;
  return &e.draw;
}

void skinPositions(const DrawPart& part, u32 count, Vec4* out) {
  for (u32 v = 0; v < count; v++) {
    const uint32_t* wd = &part.vertexWords[static_cast<size_t>(v) * 12];
    float p[3], w[4];
    int16_t slot[4];
    std::memcpy(p, wd, 12);
    std::memcpy(w, wd + 3, 16);
    std::memcpy(slot, wd + 10, 8);
    float o[3] = {0.0F, 0.0F, 0.0F};
    for (int i = 0; i < 4; i++) {
      if (w[i] == 0.0F) continue;
      const float* r = &part.jointRows[(slot[i] / 3) * 12];
      for (int a = 0; a < 3; a++)
        o[a] += w[i] * (r[a * 4] * p[0] + r[a * 4 + 1] * p[1] +
                        r[a * 4 + 2] * p[2] + r[a * 4 + 3]);
    }
    out[v].set(o[0], o[1], o[2], 1.0F);
  }
}

}  // namespace XboxSkin
}  // namespace Platform
}  // namespace Tyra
