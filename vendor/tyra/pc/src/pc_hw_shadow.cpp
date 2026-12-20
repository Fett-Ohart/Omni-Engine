/*
# TyraX PC target - a writable shadow of the PS2's fixed hardware addresses
# (docs/pc-target.md).
# Licensed under Apache License 2.0
#
# Engine code that still runs on PC pokes PS2 registers by address
# (*GS_REG_PMODE = ..., DMA and VIF control, the scratchpad). Before main,
# this maps plain memory at those addresses so the writes land somewhere
# harmless. It is the prototype's shortcut: phase 2 of the plan moves those
# register writes behind the platform seam so the PC never makes them.
*/

#if defined(_WIN32)
#include <windows.h>
#else
#include <sys/mman.h>
#endif

#include <cstdint>
#include <cstdio>

// Referenced from pc_platform.cpp so a static link keeps this file (and its
// constructor) in every PC game.
int tyraPcHardwareShadow = 1;

namespace {

struct Region {
  uintptr_t address;
  size_t size;
  const char* what;
};

const Region kRegions[] = {
    {0x10000000u, 0x10000u, "EE registers (timers, DMA, VIF, INTC)"},
    {0x11000000u, 0x10000u, "VU0/VU1 memory"},
    {0x12000000u, 0x2000u, "GS privileged registers"},
    {0x70000000u, 0x4000u, "scratchpad"},
};

__attribute__((constructor(101))) void mapHardwareShadow() {
  for (const auto& r : kRegions) {
#if defined(_WIN32)
    void* p = VirtualAlloc(reinterpret_cast<void*>(r.address), r.size,
                           MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    const bool ok = p == reinterpret_cast<void*>(r.address);
#else
    void* p = mmap(reinterpret_cast<void*>(r.address), r.size,
                   PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    const bool ok = p == reinterpret_cast<void*>(r.address);
#endif
    if (!ok)
      std::fprintf(stderr, "TyraX PC: could not shadow %s at 0x%08lx\n",
                   r.what, static_cast<unsigned long>(r.address));
  }
}

}  // namespace
