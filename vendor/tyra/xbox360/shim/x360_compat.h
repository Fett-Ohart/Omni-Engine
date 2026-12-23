// TyraX Xbox 360 target: what every engine and game source needs first.
#pragma once
#include <stddef.h>
#include <sys/types.h>
#include <time.h>
#ifndef CLOCK_THREAD_CPUTIME_ID  // src/x360_system.cpp answers it
#define CLOCK_THREAD_CPUTIME_ID ((clockid_t)3)
#endif
#ifdef __cplusplus
#include <cmath>
#include <cstdlib>
extern "C" void* aligned_alloc(size_t alignment, size_t size);
namespace std {
using ::aligned_alloc;
}
#endif
