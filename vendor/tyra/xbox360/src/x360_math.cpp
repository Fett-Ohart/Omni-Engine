/*
# TyraX Xbox 360 target - a few functions of the C library again, for this
# processor. The kit's own are written for one without a square root and take
# numbers apart bit by bit, which means a trip through memory here: slow, and
# games call them thousands of times a picture. These stay in the number unit.
# The linker takes these because it looks here first.
# Licensed under Apache License 2.0
*/

namespace {
// From here on a number has no room for a fraction: adding it rounds.
constexpr double kWhole = 4503599627370496.0;  // 2^52
inline double root(double x) {
  double r;
  __asm__("fsqrt %0,%1" : "=f"(r) : "f"(x));
  return r;
}
inline double nearest(double x) { return x >= 0 ? (x + kWhole) - kWhole : (x - kWhole) + kWhole; }
inline double down(double x) {
  if (!(x < kWhole && x > -kWhole)) return x;
  const double r = nearest(x);
  return r > x ? r - 1 : r;
}
inline double up(double x) {
  if (!(x < kWhole && x > -kWhole)) return x;
  const double r = nearest(x);
  return r < x ? r + 1 : r;
}
}  // namespace

extern "C" {
double sqrt(double x) { return root(x); }
float sqrtf(float x) { return static_cast<float>(root(x)); }
double floor(double x) { return down(x); }
float floorf(float x) { return static_cast<float>(down(x)); }
double ceil(double x) { return up(x); }
float ceilf(float x) { return static_cast<float>(up(x)); }
// Lengths of a world: far from where a square no longer fits.
double hypot(double x, double y) { return root(x * x + y * y); }
float hypotf(float x, float y) { return static_cast<float>(root(static_cast<double>(x) * x + static_cast<double>(y) * y)); }
}
