/*
# TyraX PS3 target - what a draw brings along: its joints, whether it throws a
# shadow, and whether it reaches into a dark place. Only ps3_modern.cpp includes
# this.
# Licensed under Apache License 2.0
*/
#pragma once

// --- joints
// Where this picture's orders for a body are, by the first joint; 0 = none yet.
std::vector<u32> jointOrdersAt;
void giveSkin(const VertexSide& v, int first) {
  gcmContextData* g = gpu();
  if (first >= kCrowdFirst) return giveCrowd(v, first);
  const size_t have = joints.size() / 12, at = static_cast<size_t>(first);
  if (at >= have) return;
  const u32 many = static_cast<u32>(std::min<size_t>(have - at, kJointsMost));
#ifdef TYRA_XBOX360  // its chip takes them out of the orders as they come
  v.set(v.joint, &joints[at * 12], many * 3);
#else
  jointOrdersAt.resize(have, 0);
  if (!jointOrdersAt[at]) {
    u32 offset = 0;
    if (void* to = TyraPs3::stream(Ps3Orders::jointBytes(many), &offset)) Ps3Orders::jointOrders(to, reinterpret_cast<const float(*)[4]>(&joints[at * 12]), many), jointOrdersAt[at] = offset;
  }
  if (jointOrdersAt[at]) rsxSetCallCommand(g, jointOrdersAt[at]);
  else v.set(v.joint, &joints[at * 12], many * 3);
#endif
}

bool castsShadow(const Draw& d) {
  return d.shadow && d.material != Material::Water && d.material != Material::Haze && d.material != Material::Fur && !sheer(d.material) && d.material != Material::Mirror;
}

// Where daylight doesn't come (Scene::dark), nearest first, and which draws
// reach into one: only those pay for asking at every dot, and only there do
// lamps shine by day.
struct Shut {
  V3 at;
  float reach, how;
};
std::vector<Shut> shut;
float lampDusk = 0;  // how far lamps shine outside the dark, 0..1
// Water in a tub or a pool, see Surface::basin.
bool inTub(int surface) { return surface >= 0 && surfaces[static_cast<size_t>(surface)].basin != Surface::Basin::None; }
bool reachesDark(const Draw& d) {
  if (shut.empty() || d.mesh < 0 || d.instances < 0 || d.material == Material::Haze || (d.material == Material::Water && !inTub(d.surface)) || d.material == Material::Stream) return false;
  const Mesh& m = meshes[d.mesh];
  const Group& g = groups[d.instances];
  const float grow = d.skin >= 0 ? 1.6F : 1.0F;
  const auto touches = [](V3 c, float radius) {
    for (const Shut& s : shut) {
      const V3 to = sub(s.at, c);
      if (const float far = s.reach + radius; dot(to, to) < far * far) return true;
    }
    return false;
  };
  if (g.radius >= 0 && !touches(g.centre, g.radius + (m.radius + std::sqrt(dot(m.centre, m.centre))) * g.biggest * grow)) return false;
  const float reach = (m.radius + std::sqrt(dot(m.centre, m.centre))) * grow;
  for (size_t n = 0; n < g.list.size(); n++) {
    if (n % kFlock == 0 && !g.flocks.empty() && !touches(g.flocks[n / kFlock].centre, g.flocks[n / kFlock].radius + reach * g.flocks[n / kFlock].biggest)) {
      n += kFlock - 1;
      continue;
    }
    if (const Instance& at = g.list[n]; touches(placed(at, m.centre), m.radius * sizeOf(at) * grow)) return true;
  }
  return false;
}
// Asked of a draw the first time it matters: most of them no view shows.
class InTheDark {
  mutable std::vector<u8> known;  // 0: no, 1: yes, 2: not asked yet

 public:
  void begin(size_t many) { known.assign(many, shut.empty() ? 0 : 2); }
  bool operator[](size_t n) const {
    if (known[n] == 2) known[n] = reachesDark(draws[n]);
    return known[n];
  }
  // For whoever changes the list of draws after this: what is known goes along.
  void move(size_t to, size_t from) { known[to] = known[from]; }
  void resize(size_t many) { known.resize(many); }
  void add(bool dark) { known.push_back(dark); }
};
InTheDark inTheDark;  // for each draw
void markDark(const Scene& sc, V3 eye) {
  shut.clear();
  std::vector<std::pair<float, size_t>> near;
  for (size_t k = 0; k + 4 < sc.dark.size(); k += 5) {
    const V3 to = sub({sc.dark[k], sc.dark[k + 1], sc.dark[k + 2]}, eye);
    if (const float far = std::sqrt(dot(to, to)) - sc.dark[k + 3]; far < 150 && sc.dark[k + 4] > 0) near.push_back({far, k});
  }
  std::sort(near.begin(), near.end());
  for (size_t k = 0; k < near.size() && k < 8; k++) {
    const float* d = &sc.dark[near[k].second];
    shut.push_back({{d[0], d[1], d[2]}, std::max(d[3], 0.01F), std::min(d[4], 1.0F)});
  }
  inTheDark.begin(draws.size());
}
bool lampsReach(size_t draw);  // whether this draw asks for the lamps around it
