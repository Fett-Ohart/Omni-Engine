/*
 * The sea (Scene::sea): one sheet of water that goes with the eye, fine near
 * it and coarse far off, and reaches to the horizon. shaders/modern_sea.glsl
 * lifts it; seaHeight() has the same sums, so that boats and swimmers go up
 * and down with what one sees.
 */
#pragma once

namespace Tyra {
namespace Platform {
namespace Modern {
namespace {

int seaMesh[2] = {-1, -1}, seaPlace = -1;  // for whoever is on the shore, and from far inland

float seaPast(const Scene::Sea& s, float x, float z) { return (x - s.x) * s.out[0] + (z - s.z) * s.out[1]; }
void seaWays(const Scene::Sea& s, float way[2]) {
  way[0] = s.run[0], way[1] = s.run[1];
  if (way[0] == 0 && way[1] == 0) way[0] = -s.out[0], way[1] = -s.out[1];
  const float len = std::max(std::hypot(way[0], way[1]), 1e-6F);
  way[0] /= len, way[1] /= len;
}
// Rings round the middle, the outermost first: nothing in the water writes its
// depth, so what is nearer has to come later.
int makeSea(int around, float first, float grows) {
  std::vector<float> rings = {0};
  for (float step = first; rings.back() < 5000; step *= grows) rings.push_back(rings.back() + step);
  rings.push_back(9000), rings.push_back(20000);
  std::vector<Vertex> v;
  std::vector<uint32_t> i;
  for (float r : rings)
    for (int k = 0; k <= around; k++) {
      const float a = 6.2831853F * static_cast<float>(k) / static_cast<float>(around);
      Vertex p{};
      p.pos[0] = r * std::cos(a), p.pos[2] = r * std::sin(a), p.normal[1] = 1;
      p.color[0] = 255, p.color[2] = p.color[3] = 255;  // blue tells it from a river
      v.push_back(p);
    }
  for (size_t r = rings.size() - 1; r-- > 0;)
    for (int k = 0; k < around; k++) {
      const auto a = static_cast<uint32_t>(r * static_cast<size_t>(around + 1) + static_cast<size_t>(k)), b = a + static_cast<uint32_t>(around) + 1;
      if (r) for (uint32_t e : {a, a + 1, b}) i.push_back(e);
      for (uint32_t e : {a + 1, b + 1, b}) i.push_back(e);
    }
  return makeMesh(v, i);
}
// Puts it into this picture, unless there is none to be seen.
void addSea(const Scene& sc) {
  const Scene::Sea& s = sc.sea;
  if (s.high <= 0) return;
  const float past = seaPast(s, sc.eye[0], sc.eye[2]), dx = sc.look[0] - sc.eye[0], dy = sc.look[1] - sc.eye[1], dz = sc.look[2] - sc.eye[2];
  const float ahead = (dx * s.out[0] + dz * s.out[1]) / std::max(std::sqrt(dx * dx + dy * dy + dz * dz), 1e-6F);
  if (past < -5000 || (past < -30 && ahead < -0.85F)) return;
  if (seaPlace < 0) seaMesh[0] = makeSea(320, 0.35F, 1.028F), seaMesh[1] = makeSea(128, 40, 1.12F), seaPlace = makeInstances({});
  Instance at{};
  at.rows[0] = at.rows[5] = at.rows[10] = 1, at.rows[3] = sc.eye[0], at.rows[7] = sc.water, at.rows[11] = sc.eye[2];
  for (float& c : at.tint) c = 1;
  setInstances(seaPlace, {at});
  Draw d;
  d.mesh = seaMesh[past < -300], d.instances = seaPlace, d.material = Material::Water, d.shadow = false;
  draws.insert(draws.begin(), d);
}

}  // namespace

float seaHeight(const Scene& sc, float x, float z, float deep, float steep) {
  const Scene::Sea& s = sc.sea;
  const auto step = [](float a, float b, float v) {
    const float q = std::clamp((v - a) / (b - a), 0.0F, 1.0F);
    return q * q * (3 - 2 * q);
  };
  const float open = s.high > 0 ? step(0, 60, seaPast(s, x, z)) : 0, t = sc.time;
  if (open <= 0) return 0;
  float a[2];
  seaWays(s, a);
  const float side[2] = {-a[1], a[0]}, along = x * a[0] + z * a[1], across = x * side[0] + z * side[1];
  const auto wave = [&](float turn, float len, float shift) {
    const float k = 6.2831853F / len, n = std::sqrt(1 + turn * turn);
    return std::exp(1.4F * (std::sin((along + turn * across) / n * k - std::sqrt(9.81F * k) * t + shift) - 1)) - 0.42F;
  };
  const float sets = 0.75F + 0.25F * std::sin(across * 0.019F + along * 0.023F - t * 0.11F);
  float up = 0.62F * wave(0, 34, 0) * step(1, 6, deep) + 0.36F * wave(0.55F, 19, 1.7F) * step(0.7F, 3.5F, deep) +
             0.20F * wave(-0.42F, 11.3F, 4.1F) * step(0.4F, 2.2F, deep) + 0.11F * wave(1.3F, 6.7F, 2.9F) * step(0.3F, 1.5F, deep);
  up *= sets;
  const float phase = 15 * std::sqrt(std::max(deep, 0.0F) + 0.1F) + 0.9F * t + 1.1F * std::sin(across * 0.031F) + 0.8F * std::sin(across * 0.083F + 2);
  const float tall = std::min(0.16F + 0.62F * std::max(deep, 0.0F), 0.62F) * (1 - step(1.6F, 4, deep)) * (1 - step(0.09F, 0.22F, steep));
  up += tall * (std::pow(0.5F + 0.5F * std::sin(phase + 0.7F * std::sin(phase)), 3.0F) - 0.3F);
  return up * s.high * open;
}

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
