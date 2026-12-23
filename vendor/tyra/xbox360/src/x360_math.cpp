/*
# TyraX Xbox 360 target - a few functions of the C library again, for this
# processor. The kit's own are written for one without a square root and take
# numbers apart bit by bit, which means a trip through memory here: slow, and
# games call them thousands of times a picture. These stay in the number unit.
# Sines, powers and what is left over a division come from single numbers there,
# several for each step; a double, which costs the same here, does it in one, and
# the answers are as close: within 0.51 of the last place of a float.
# The linker takes these because it looks here first.
# Licensed under Apache License 2.0
*/

#include <cmath>
#include <cstdint>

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

constexpr double kRound = 6755399441055744.0;  // 1.5 x 2^52: what is added to it is rounded to whole

inline uint64_t bits(double d) {
  union { double d; uint64_t u; } both = {d};
  return both.u;
}
inline double fromBits(uint64_t u) {
  union { uint64_t u; double d; } both = {u};
  return both.d;
}

inline double sinPart(double x) {  // -pi/4 .. pi/4
  const double z = x * x, w = z * z;
  return (x + z * x * (-0.166666666416265235595 + z * 0.0083333293858894631756)) + z * x * w * (-0.000198393348360966317347 + z * 0.0000027183114939898219064);
}
inline double cosPart(double x) {
  const double z = x * x, w = z * z;
  return ((1.0 + z * -0.499999997251031003120) + w * 0.0416666233237390631894) + w * z * (-0.00138867637746099294692 + z * 0.0000243904487962774090654);
}

// The quarter turn that x lies in, and what is left of x there.
constexpr float kFar = 1e6F;
inline unsigned quarter(double x, double* left) {
  const double k = x * 0.63661977236758134308 + kRound;
  const double whole = k - kRound;
  *left = (x - whole * 1.57079631090164184570) - whole * 1.58932547735281966916e-08;
  return static_cast<unsigned>(bits(k)) & 3;
}

// Past kFar: slow and rare.
#ifdef TYRA_PS3
// There the library's sine of a double runs wild from about 1e9 on.
inline double farSin(float x) { return sinf(static_cast<float>(fmod(static_cast<double>(x), 6.28318530717958647693))); }
inline double farCos(float x) { return cosf(static_cast<float>(fmod(static_cast<double>(x), 6.28318530717958647693))); }
#else
inline double farSin(float x) { return sin(static_cast<double>(x)); }
inline double farCos(float x) { return cos(static_cast<double>(x)); }
#endif

inline double log2Of(double x) {  // x over 0
  uint64_t u = bits(x);
  const uint64_t at = u - 0x3fe6a09e00000000ULL;  // the middle: half of the root of two
  const int power = static_cast<int>(static_cast<int64_t>(at) >> 52);
  u -= static_cast<uint64_t>(static_cast<int64_t>(power)) << 52;
  const double m = fromBits(u), s = (m - 1) / (m + 1), z = s * s;
  return power + s * (2.8853900817779268147 + z * (0.96179669392597560491 + z * (0.57707801635558536295 + z * (0.41219858311113240211 +
                 z * (0.32059889797532520164 + z * (0.26230818925253880134 + z * 0.22195308321368667806))))));
}
inline float exp2Of(double x) {
  if (!(x < 128)) return x != x ? static_cast<float>(x) : HUGE_VALF;
  if (x < -151) return 0;
  const double k = x + kRound, r = (x - (k - kRound)) * 0.69314718055994530942;
  const double e = 1 + r * (1 + r * (0.5 + r * (1.0 / 6 + r * (1.0 / 24 + r * (1.0 / 120 + r * (1.0 / 720 + r * (1.0 / 5040 + r * (1.0 / 40320))))))));
  const int64_t n = static_cast<int32_t>(static_cast<uint32_t>(bits(k)));
  return static_cast<float>(e * fromBits(static_cast<uint64_t>(n + 1023) << 52));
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

float sinf(float x) {
  if (!(__builtin_fabsf(x) < kFar)) return static_cast<float>(farSin(x));
  if (__builtin_fabsf(x) < 1e-4F) return x;
  double r;
  const unsigned q = quarter(x, &r);
  const double v = q & 1 ? cosPart(r) : sinPart(r);
  return static_cast<float>(q & 2 ? -v : v);
}

float cosf(float x) {
  if (!(__builtin_fabsf(x) < kFar)) return static_cast<float>(farCos(x));
  double r;
  const unsigned q = quarter(x, &r) + 1;
  const double v = q & 1 ? cosPart(r) : sinPart(r);
  return static_cast<float>(q & 2 ? -v : v);
}

void sincosf(float x, float* s, float* c) {
  *s = sinf(x), *c = cosf(x);
}

float fmodf(float x, float y) {
  const double a = __builtin_fabs(static_cast<double>(x)), b = __builtin_fabs(static_cast<double>(y)), q = a / b;
  if (!(q < 268435456.0) || b == 0) return static_cast<float>(fmod(static_cast<double>(x), static_cast<double>(y)));
  // 24 bits times 28 fit into a double, so what is left over is exact.
  double left = a - ((q + kRound) - kRound) * b;
  if (left < 0) left += b;
  return __builtin_copysignf(static_cast<float>(left), x);
}

float remainderf(float x, float y) {
  const double b = __builtin_fabs(static_cast<double>(y)), q = static_cast<double>(x) / b;
  if (!(__builtin_fabs(q) < 268435456.0) || b == 0) return static_cast<float>(remainder(static_cast<double>(x), static_cast<double>(y)));
  const double left = static_cast<double>(x) - ((q + kRound) - kRound) * b;
  return left == 0 ? __builtin_copysignf(0.0F, x) : static_cast<float>(left);
}

float expf(float x) { return exp2Of(static_cast<double>(x) * 1.4426950408889634074); }

float powf(float x, float y) {
  if (y == 0 || x == 1) return 1;
  if (!(x > 0) || x == HUGE_VALF || !(__builtin_fabsf(y) < 1e9F)) {
    if (x == 0 && !__builtin_signbit(x) && y > 0) return 0;
    return static_cast<float>(pow(static_cast<double>(x), static_cast<double>(y)));
  }
  return exp2Of(static_cast<double>(y) * log2Of(x));
}

float logf(float x) {
  if (!(x > 0) || x == HUGE_VALF) return static_cast<float>(log(static_cast<double>(x)));
  return static_cast<float>(log2Of(x) * 0.69314718055994530942);
}

}
