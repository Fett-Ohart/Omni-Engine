/* TyraX PS3 target: what the homebrew kit's newlib (1.20) lacks, for every
 * engine and game source (answered in src/ps3_system.cpp). */
#pragma once
#include <stddef.h>
#include <sys/types.h>
#include <time.h>
#ifdef __cplusplus
extern "C" {
#endif
void* aligned_alloc(size_t alignment, size_t size);
char* getcwd(char* buffer, size_t size);
int nanosleep(const struct timespec* want, struct timespec* left);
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
using ::lround;
using ::lroundf;
using ::remainder;
using ::round;
using ::roundf;
using ::trunc;
using ::truncf;
inline float fmax(float a, float b) { return ::fmaxf(a, b); }
inline float fmin(float a, float b) { return ::fminf(a, b); }
inline float round(float v) { return ::roundf(v); }
inline float trunc(float v) { return ::truncf(v); }
inline float cbrt(float v) { return ::cbrtf(v); }
inline long lround(float v) { return ::lroundf(v); }
}  // namespace std
#endif
namespace std {
using ::aligned_alloc;
}
#endif
