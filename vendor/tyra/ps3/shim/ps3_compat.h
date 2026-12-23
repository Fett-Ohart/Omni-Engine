/* TyraX PS3 target: what the homebrew kit's newlib (1.20) lacks, for every
 * engine and game source (answered in src/ps3_system.cpp). */
#pragma once
#ifdef __cplusplus
/* Threads (shim/bits/gthr-default.h): before any of libstdc++'s headers. */
#define _GLIBCXX_HAS_GTHREADS 1
#define _GLIBCXX_HAVE_TLS 1
#define _GLIBCXX_USE_SCHED_YIELD 1
#define _GLIBCXX_USE_NANOSLEEP 1
#endif
#include <alloca.h>
#include <limits.h>
#include <stddef.h>
#include <sys/types.h>
#include <time.h>
#ifndef LLONG_MAX
#define LLONG_MAX __LONG_LONG_MAX__
#define LLONG_MIN (-LLONG_MAX - 1LL)
#define ULLONG_MAX (LLONG_MAX * 2ULL + 1)
#endif
#ifdef __cplusplus
extern "C" {
#endif
void* aligned_alloc(size_t alignment, size_t size);
int posix_memalign(void** at, size_t alignment, size_t size);
char* getcwd(char* buffer, size_t size);
int gethostname(char* name, size_t size); /* always "" */
int nanosleep(const struct timespec* want, struct timespec* left);
#ifndef CLOCK_THREAD_CPUTIME_ID
#define CLOCK_THREAD_CPUTIME_ID 3 /* the time since the start, without the waits for the GPU */
int clock_gettime(int clock, struct timespec* now);
#endif
#ifdef __cplusplus
}
#include <cmath>
#include <cstdlib>
#if !defined(_GLIBCXX_USE_C99_MATH_TR1)
// In the kit's <math.h>, but its libstdc++ was built without passing them on.
namespace std {
using ::cbrt;
using ::cbrtf;
using ::fmax;
using ::fmaxf;
using ::fmin;
using ::fminf;
using ::hypot;
using ::hypotf;
using ::lround;
using ::lroundf;
using ::llround;
using ::llroundf;
using ::remainder;
using ::round;
using ::roundf;
using ::trunc;
using ::truncf;
using ::acosh;
using ::acoshf;
using ::asinh;
using ::asinhf;
using ::atanh;
using ::atanhf;
using ::erf;
using ::erff;
using ::exp2;
using ::exp2f;
using ::expm1;
using ::expm1f;
using ::lgamma;
using ::lgammaf;
using ::log1p;
using ::log1pf;
using ::logb;
using ::logbf;
using ::nearbyint;
using ::nearbyintf;
using ::rint;
using ::rintf;
using ::tgamma;
using ::tgammaf;
using ::copysign;
using ::copysignf;
using ::fdim;
using ::fdimf;
using ::nextafter;
using ::nextafterf;
using ::fma;
using ::fmaf;
using ::lrint;
using ::lrintf;
inline float fmax(float a, float b) { return ::fmaxf(a, b); }
inline float fmin(float a, float b) { return ::fminf(a, b); }
inline float round(float v) { return ::roundf(v); }
inline float trunc(float v) { return ::truncf(v); }
inline float cbrt(float v) { return ::cbrtf(v); }
inline float hypot(float a, float b) { return ::hypotf(a, b); }
inline float remainder(float a, float b) { return ::remainderf(a, b); }
inline float acosh(float v) { return ::acoshf(v); }
inline float asinh(float v) { return ::asinhf(v); }
inline float atanh(float v) { return ::atanhf(v); }
inline float erf(float v) { return ::erff(v); }
inline float exp2(float v) { return ::exp2f(v); }
inline float expm1(float v) { return ::expm1f(v); }
inline float lgamma(float v) { return ::lgammaf(v); }
inline float log1p(float v) { return ::log1pf(v); }
inline float logb(float v) { return ::logbf(v); }
inline float nearbyint(float v) { return ::nearbyintf(v); }
inline float rint(float v) { return ::rintf(v); }
inline float tgamma(float v) { return ::tgammaf(v); }
inline float copysign(float a, float b) { return ::copysignf(a, b); }
inline float fdim(float a, float b) { return ::fdimf(a, b); }
inline float nextafter(float a, float b) { return ::nextafterf(a, b); }
inline float fma(float a, float b, float c) { return ::fmaf(a, b, c); }
inline long lrint(float v) { return ::lrintf(v); }
// Macros in the kit's <math.h>.
#undef log2
#undef log2f
using ::log2;
using ::log2f;
inline float log2(float v) { return ::log2f(v); }
inline double log2(int v) { return ::log2(static_cast<double>(v)); }
inline long lround(float v) { return ::lroundf(v); }
inline long long llround(float v) { return ::llroundf(v); }
}  // namespace std
#endif
namespace std {
using ::aligned_alloc;
}
#endif
