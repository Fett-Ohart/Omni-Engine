// TyraX Xbox 360 target: what every engine and game source needs first.
#pragma once
#include <stddef.h>
#include <sys/types.h>
#ifdef __cplusplus
#include <cmath>
#include <cstdlib>
extern "C" void* aligned_alloc(size_t alignment, size_t size);
namespace std {
using ::aligned_alloc;
}
#endif
