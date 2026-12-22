/*
# TyraX PS3 target - the console itself: the cycle counter, where the game's
# files are, sleeping, free memory (docs/ps3-target.md).
# Licensed under Apache License 2.0
*/

#include <malloc.h>
#include <sys/process.h>
#include <sys/systime.h>
#include <time.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>

#include <ppu-lv2.h>
#include "platform/cycles.hpp"

// Priority and stack of the main thread. The PS2 gives a game what is left of
// its memory as stack; one megabyte is the most a PS3 program can ask for.
SYS_PROCESS_PARAM(1001, 0x100000);

// The PS2's hardware registers (cmake/ps2_registers.cmake points ps2sdk's
// headers here): plain memory nothing reads. DMA transfers "finish" at once
// because the engine's queues are answered above this layer.
extern "C" {
alignas(16) unsigned char tyraPs3Registers[4][0x10000];
}
int tyraPcHardwareShadow = 1;

extern "C" int tyraPs3EarlyLibrary;  // ps3_early.c: keeps it in the program
int* tyraPs3KeepEarly = &tyraPs3EarlyLibrary;

namespace Tyra {
namespace Platform {

u32 cycles() {
  // The EE's COP0 Count runs at 294.912 MHz; the PS3's time base (about
  // 79.8 MHz) is scaled to it, in two parts to stay inside 64 bits.
  static const u64 hz = sysGetTimebaseFrequency();
  static const u64 start = __builtin_ppc_get_timebase();
  const u64 t = __builtin_ppc_get_timebase() - start;
  return static_cast<u32>((t / hz) * 294912000ULL +
                          (t % hz) * 294912000ULL / hz);
}

}  // namespace Platform
}  // namespace Tyra

namespace {
// The folder the program was started from, with a slash at the end.
char folder[512] = "/app_home/";
}  // namespace

extern "C" {

// The PS3 has no current folder. The system passes the program's own path as
// the first argument; the linker's --wrap=main lets it be read here first.
int __real_main(int argc, char** argv);
int __wrap_main(int argc, char** argv) {
  if (argc > 0 && argv && argv[0]) {
    const char* slash = std::strrchr(argv[0], '/');
    const size_t n = slash ? static_cast<size_t>(slash - argv[0]) + 1 : 0;
    if (n > 1 && n < sizeof(folder)) {
      std::memcpy(folder, argv[0], n);
      folder[n] = 0;
    }
  }
  std::printf("TyraX PS3: files in %s\n", folder);
  return __real_main(argc, argv);
}

char* getcwd(char* buffer, size_t size) {
  if (!buffer || std::strlen(folder) >= size) return nullptr;
  return std::strcpy(buffer, folder);
}

void* aligned_alloc(size_t alignment, size_t size) {
  return memalign(alignment, size);
}

int nanosleep(const struct timespec* want, struct timespec* left) {
  if (left) left->tv_sec = left->tv_nsec = 0;
  if (!want) return -1;
  if (want->tv_sec > 0) sysSleep(static_cast<u32>(want->tv_sec));
  sysUsleep(static_cast<u32>((want->tv_nsec + 999) / 1000));
  return 0;
}

size_t tyraPs3TotalRamBytes(void) {
  struct {
    u32 total, available;
  } info = {0, 0};
  lv2syscall1(352, reinterpret_cast<u64>(&info));
  return info.total;
}

size_t tyraPs3FreeRamBytes(void) {
  struct {
    u32 total, available;
  } info = {0, 0};
  lv2syscall1(352, reinterpret_cast<u64>(&info));  // sys_memory_get_user_...
  const struct mallinfo mi = mallinfo();
  return static_cast<size_t>(info.available) +
         static_cast<size_t>(mi.fordblks);
}

}  // extern "C"
