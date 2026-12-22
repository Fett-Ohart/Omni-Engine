/*
# TyraX PC target - the house materials of the modern look (docs/pc-style.md).
# Licensed under Apache License 2.0
*/
#pragma once

#include <string>
#include <vector>

#include "pc_modern.hpp"

namespace Tyra {
namespace Platform {
namespace Modern {
namespace {

struct Kind {
  const char* name;
  float roughness, metal, sheen, through, bumps, brush, moss;
};
// One line for each thing a prop can be made of. Rough and soft on purpose:
// only metal, water, glass, gems and wet things may shine.
constexpr Kind kKinds[] = {
    // name       rough  metal  sheen  through bumps brush moss
    {"painted",   1.00F, 0.00F, 0.00F, 0.00F, 0.0F, 1.0F, 1.0F},  // no pictures: the village's look
    {"wood",      0.82F, 0.00F, 0.00F, 0.00F, 1.0F, 0.6F, 0.6F},
    {"polished",  0.45F, 0.00F, 0.00F, 0.00F, 0.6F, 0.4F, 0.0F},  // furniture, lacquer
    {"stone",     0.92F, 0.00F, 0.00F, 0.00F, 1.0F, 0.8F, 1.0F},
    {"plaster",   0.95F, 0.00F, 0.00F, 0.00F, 0.7F, 0.8F, 0.6F},
    {"thatch",    0.95F, 0.00F, 0.10F, 0.10F, 1.0F, 0.8F, 0.3F},
    {"iron",      0.55F, 0.90F, 0.00F, 0.00F, 1.0F, 0.5F, 0.0F},
    {"steel",     0.30F, 1.00F, 0.00F, 0.00F, 0.8F, 0.2F, 0.0F},
    {"gold",      0.28F, 1.00F, 0.00F, 0.00F, 0.8F, 0.2F, 0.0F},
    {"cloth",     0.95F, 0.00F, 0.22F, 0.12F, 1.0F, 0.3F, 0.0F},
    {"leather",   0.62F, 0.00F, 0.05F, 0.00F, 1.0F, 0.3F, 0.0F},
    {"fur",       0.96F, 0.00F, 0.45F, 0.15F, 0.8F, 0.3F, 0.0F},
    {"feathers",  0.75F, 0.00F, 0.30F, 0.20F, 0.8F, 0.3F, 0.0F},
    {"skin",      0.70F, 0.00F, 0.12F, 0.25F, 0.6F, 0.0F, 0.0F},  // noses, paws, ears
    {"horn",      0.50F, 0.00F, 0.00F, 0.08F, 0.8F, 0.2F, 0.0F},  // claws, beaks, bone
    {"eye",       0.12F, 0.00F, 0.00F, 0.00F, 0.3F, 0.0F, 0.0F},
    {"gem",       0.08F, 0.00F, 0.00F, 0.70F, 0.5F, 0.0F, 0.0F},
    {"glazed",    0.25F, 0.00F, 0.00F, 0.00F, 0.6F, 0.2F, 0.0F},  // pottery, tiles
    {"glass",     0.05F, 0.00F, 0.00F, 0.92F, 0.5F, 0.0F, 0.0F},  // with Material::Clear
    {"food",      0.60F, 0.00F, 0.05F, 0.20F, 0.8F, 0.2F, 0.0F},
    {"wet",       0.20F, 0.00F, 0.00F, 0.10F, 1.0F, 0.0F, 0.0F},
};

}  // namespace

Surface surfaceType(const std::string& name) {
  const Kind* k = &kKinds[0];
  for (const Kind& q : kKinds)
    if (name == q.name) k = &q;
  Surface s;
  s.roughness = k->roughness, s.metal = k->metal, s.sheen = k->sheen, s.through = k->through;
  s.bumps = k->bumps, s.brush = k->brush, s.moss = k->moss;
  return s;
}

const std::vector<std::string>& surfaceTypes() {
  static const std::vector<std::string> names = [] {
    std::vector<std::string> v;
    for (const Kind& k : kKinds) v.push_back(k.name);
    return v;
  }();
  return names;
}

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
