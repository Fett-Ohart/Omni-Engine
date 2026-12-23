/*
# TyraX Xbox 360 target - checks src/x360_math.cpp against the C library's
# double functions: no answer may be further off than 0.51 of a float's last
# place. Says so in the log (cache:/default.log in an emulator) and ends.
# Licensed under Apache License 2.0
*/
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
uint32_t state = 1;
uint32_t dice() {
  state ^= state << 13, state ^= state >> 17, state ^= state << 5;
  return state;
}
float any() {
  const uint32_t u = dice();
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
float to(float most) { return (static_cast<float>(dice() >> 8) / 8388608.0F - 1) * most; }

double off(float is, double exact) {
  const auto wanted = static_cast<float>(exact);
  if (std::isnan(is) && std::isnan(exact)) return 0;
  if (is == wanted) return 0;
  if (!std::isfinite(is) || !std::isfinite(wanted)) return 1e9;
  const float a = std::fabs(wanted);
  return std::fabs(is - exact) / (static_cast<double>(std::nextafterf(a, HUGE_VALF)) - a);
}

int failed = 0;
template <class F>
void check(const char* name, F one) {
  double most = 0;
  for (int k = 0; k < 200000; k++) most = std::max(most, one());
  const bool fine = most < 0.51;
  failed += !fine;
  std::printf("%s %s: %.4f\n", fine ? "ok  " : "FAIL", name, most);
}
}  // namespace

int main() {
  check("sinf, a world's numbers", [] { const float x = to(5000); return off(sinf(x), sin(double(x))); });
  check("sinf, any", [] { const float x = any(); return off(sinf(x), sin(double(x))); });
  check("cosf, a world's numbers", [] { const float x = to(5000); return off(cosf(x), cos(double(x))); });
  check("cosf, any", [] { const float x = any(); return off(cosf(x), cos(double(x))); });
  check("sincosf", [] { const float x = to(5000); float s, c; sincosf(x, &s, &c); return std::max(off(s, sin(double(x))), off(c, cos(double(x)))); });
  check("expf", [] { const float x = to(90); return off(expf(x), exp(double(x))); });
  check("expf, any", [] { const float x = any(); return off(expf(x), exp(double(x))); });
  check("logf", [] { const float x = any(); return off(logf(x), log(double(x))); });
  check("powf", [] { const float x = std::fabs(to(2)), y = to(30); return off(powf(x, y), pow(double(x), double(y))); });
  check("powf, any", [] { const float x = any(), y = any(); return off(powf(x, y), pow(double(x), double(y))); });
  check("fmodf", [] { const float x = to(5000), y = to(7); return off(fmodf(x, y), fmod(double(x), double(y))); });
  check("remainderf", [] { const float x = to(5000), y = to(7); return off(remainderf(x, y), remainder(double(x), double(y))); });
  check("floorf", [] { const float x = to(5000); return off(floorf(x), std::floor(double(x))); });
  std::printf("%d of 13 checks failed\n", failed);
  std::fflush(stdout);
  std::exit(failed != 0);
}
