/*
# TyraX - the EE cycle counter, on any platform (docs/pc-target.md).
# Licensed under Apache License 2.0
*/

#pragma once

#include <tamtypes.h>

namespace Tyra {
namespace Platform {

#if defined(_EE)
/** COP0 Count: 294.912 MHz, wraps every ~14.6 s (u32 subtraction is safe). */
inline u32 cycles() {
  u32 v;
  asm volatile("mfc0 %0, $9" : "=r"(v));
  return v;
}
/** The same read, with a memory clobber: nothing is reordered across it. */
inline u32 cyclesFenced() {
  u32 v;
  asm volatile("mfc0 %0, $9" : "=r"(v)::"memory");
  return v;
}
#else
/** PC target: the same 294.912 MHz count, from the host's steady clock. */
u32 cycles();
inline u32 cyclesFenced() { return cycles(); }
#endif

}  // namespace Platform
}  // namespace Tyra
