/*
 * The gusts of the modern look, worked out on the processor: the same sums as
 * gust() in shaders/modern_common.glsl, so that a cape or a flag flies when the
 * gust one sees in the grass gets there.
 */
#pragma once

#include <cmath>

namespace Tyra::Platform::Modern {

/** hash() of the shaders for whole places, which repeat every 256. */
inline float hashAt(int i, int j) {
  const auto part = [](float v) { return v - std::floor(v); };
  const auto place = [](int k) { return static_cast<float>(((k + 128) & 255) - 128); };
  float x = part(place(i) * 0.1031F), y = part(place(j) * 0.1031F), z = x;
  const float more = x * (y + 33.33F) + y * (z + 33.33F) + z * (x + 33.33F);
  x += more, y += more, z += more;
  return part((x + y) * z);
}

/** How hard it blows at this spot of the world just now: 0 = still, 1 = the
 * middle of a gust. `blown` = Scene::blown. */
inline float gust(float x, float z, const float blown[2]) {
  const auto noise = [](float u, float v) {
    const float i = std::floor(u), j = std::floor(v);
    float f = u - i, g = v - j;
    f = f * f * (3 - 2 * f), g = g * g * (3 - 2 * g);
    const int a = static_cast<int>(i), b = static_cast<int>(j);
    const float low = hashAt(a, b) * (1 - f) + hashAt(a + 1, b) * f, high = hashAt(a, b + 1) * (1 - f) + hashAt(a + 1, b + 1) * f;
    return low * (1 - g) + high * g;
  };
  const float u = x - blown[0], v = z - blown[1];
  float t = (noise(u * 0.045F, v * 0.045F) * 0.65F + noise(u * 0.16F, v * 0.13F) * 0.35F - 0.35F) / 0.5F;
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  return t * t * (3 - 2 * t);
}

}  // namespace Tyra::Platform::Modern
