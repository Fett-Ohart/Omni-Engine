/*
# TyraX - numbers read out of files on a big-endian console.
# Licensed under Apache License 2.0
#
# Every baked file (.tmdl, .tskl, .tanm, .md2, .wav ...) is little-endian,
# like the PS2, the PC and the Xbox, so the loaders copy numbers straight into
# memory. A PS3 (docs/ps3-target.md) keeps the big end first: there these turn
# the bytes round after the copy. Everywhere else they are empty.
*/

#pragma once

#include <tamtypes.h>
#include <string.h>

namespace Tyra {
namespace Platform {

/** `count` 4-byte numbers (int, u32, float), just copied from a file. */
inline void fromFile4(void* data, size_t count) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
  u8* p = static_cast<u8*>(data);
  for (size_t i = 0; i < count; i++, p += 4) {
    u32 v;
    memcpy(&v, p, 4);
    v = __builtin_bswap32(v);
    memcpy(p, &v, 4);
  }
#else
  (void)data;
  (void)count;
#endif
}

/** `count` 2-byte numbers, just copied from a file. */
inline void fromFile2(void* data, size_t count) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
  u8* p = static_cast<u8*>(data);
  for (size_t i = 0; i < count; i++, p += 2) {
    const u8 low = p[0];
    p[0] = p[1];
    p[1] = low;
  }
#else
  (void)data;
  (void)count;
#endif
}

}  // namespace Platform
}  // namespace Tyra

// The same as macros, gone before the compiler sees them where they do
// nothing. In a long function even an empty inline call moves GCC's register
// choices, and the PS2's machine code must not change for another console.
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define TYRA_FROM_FILE4(data, count) Tyra::Platform::fromFile4(data, count)
#define TYRA_FROM_FILE2(data, count) Tyra::Platform::fromFile2(data, count)
#else
#define TYRA_FROM_FILE4(data, count) ((void)0)
#define TYRA_FROM_FILE2(data, count) ((void)0)
#endif
