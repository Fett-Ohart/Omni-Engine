// PC shim of ps2sdk's tamtypes.h: the fixed-width integer names the engine
// uses everywhere. Types only - nothing here talks to hardware.
#pragma once
#include <stdint.h>
#include <stddef.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
#if defined(__SIZEOF_INT128__)
typedef unsigned __int128 u128;
#elif defined(TYRA_XBOX360)
// A 32-bit program made by GCC, which has neither: a class of two halves.
#include "x360_u128.hpp"
#else
// 32-bit hosts (the original Xbox) have no __int128: clang's 128-bit
// _BitInt is the same size, takes the same casts, and is aligned like the
// EE's quadwords.
typedef unsigned _BitInt(128) u128 __attribute__((aligned(16)));
#endif
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;
#if defined(__SIZEOF_INT128__)
typedef __int128 s128;
#elif defined(TYRA_XBOX360)
typedef u128 s128;
#else
typedef signed _BitInt(128) s128 __attribute__((aligned(16)));
#endif

typedef volatile u8 vu8;
typedef volatile u16 vu16;
typedef volatile u32 vu32;
typedef volatile u64 vu64;
typedef volatile u128 vu128;
typedef volatile s8 vs8;
typedef volatile s16 vs16;
typedef volatile s32 vs32;
typedef volatile s64 vs64;

typedef union {
  u128 qw;
  u8 b[16];
  u16 hw[8];
  u32 sw[4];
  u64 dw[2];
} __attribute__((aligned(16))) qword_t;

typedef union {
  u64 dw;
  u32 sw[2];
} lword_t;

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
