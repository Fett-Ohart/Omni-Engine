/*
 * What the engine's code takes for granted and Windows (MinGW-w64) lacks.
 * CMakeLists.txt puts it in front of every file there. Consoles want memory
 * at round addresses for their DMA; a PC doesn't, and the blocks have to go
 * back with free(), so plain malloc (16 byte steps) is right here.
 */
#pragma once
#ifdef _WIN32
#include <limits.h>
#include <malloc.h>
#include <stdlib.h>
#ifndef NAME_MAX
#define NAME_MAX 255
#endif
#ifdef __cplusplus
#include <cstdlib>
static inline void* memalign(size_t, size_t size) { return malloc(size); }
namespace std {
static inline void* aligned_alloc(size_t, size_t size) { return ::malloc(size); }
}
#endif
#endif
