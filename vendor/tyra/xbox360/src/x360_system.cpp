/*
# TyraX Xbox 360 target - the console itself: the cycle counter and free
# memory (docs/xbox360-target.md). Files, folders and sleeping are xsdk's.
# Licensed under Apache License 2.0
*/

#include <malloc.h>

#include <cstdio>
#include <cstring>

#include "platform/cycles.hpp"
#include "xsdk/kernel.h"

// The PS2's hardware registers (the PS3 target's cmake/ps2_registers.cmake
// points ps2sdk's headers here, hence the name): plain
// memory nothing reads. DMA transfers "finish" at once because the engine's
// queues are answered above this layer.
extern "C" {
alignas(16) unsigned char tyraPs3Registers[4][0x10000];
}
int tyraPcHardwareShadow = 1;

namespace Tyra {
namespace Platform {

u32 cycles() {
  // The EE's COP0 Count runs at 294.912 MHz; the 360's time base is scaled to
  // it, in two parts to stay inside 64 bits.
  constexpr u64 hz = 49875000;
  static const u64 start = __builtin_ppc_get_timebase();
  const u64 t = __builtin_ppc_get_timebase() - start;
  return static_cast<u32>((t / hz) * 294912000ULL +
                          (t % hz) * 294912000ULL / hz);
}

}  // namespace Platform
}  // namespace Tyra

namespace {
bool pages(u32& total, u32& available) {
  MM_QUERY_STATISTICS_RESULT s;
  std::memset(&s, 0, sizeof(s));
  s.size = sizeof(s);
  if (!NT_SUCCESS(MmQueryStatistics(&s))) return false;
  total = s.total_physical_pages;
  available = s.title.available_pages;
  return true;
}
}  // namespace

extern "C" {

size_t tyraX360TotalRamBytes(void) {
  u32 total = 0, available = 0;
  return pages(total, available) ? static_cast<size_t>(total) * 4096 : 0;
}

size_t tyraX360FreeRamBytes(void) {
  u32 total = 0, available = 0;
  if (!pages(total, available)) return 0;
  const struct mallinfo mi = mallinfo();
  return static_cast<size_t>(available) * 4096 +
         static_cast<size_t>(mi.fordblks);
}

}  // extern "C"
