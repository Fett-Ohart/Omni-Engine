/*
# TyraX PS3 target - the console itself: the cycle counter, where the game's
# files are, sleeping, free memory (docs/ps3-target.md).
# Licensed under Apache License 2.0
*/

#include <errno.h>
#include <malloc.h>
#include <sys/process.h>
#include <sys/systime.h>
#include <time.h>
#include <unistd.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <ppu-lv2.h>
#include "platform/cycles.hpp"
#include "ps3_gpu.hpp"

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

extern "C" void tyraPs3OpenHere(const char* folder);  // ps3_early.c
extern "C" void tyraPs3InstallBegin(const char* folder);  // ps3_install.cpp
extern "C" void tyraPs3InstallTest();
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

// The PS3 has no environment either. A file environment.txt beside the
// program, one NAME=value a line, stands in for it (docs/ps3-target.md).
void readEnvironment() {
  char line[512];
  std::snprintf(line, sizeof(line), "%senvironment.txt", folder);
  FILE* f = std::fopen(line, "r");
  if (!f) return;
  while (std::fgets(line, sizeof(line), f)) {
    line[std::strcspn(line, "\r\n")] = 0;
    if (char* is = std::strchr(line, '=')) *is = 0, setenv(line, is + 1, 1);
  }
  std::fclose(f);
}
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
  tyraPs3OpenHere(folder);
  tyraPs3InstallBegin(folder);
  readEnvironment();
  tyraPs3InstallTest();
  return __real_main(argc, argv);
}

char* getcwd(char* buffer, size_t size) {
  if (!buffer || std::strlen(folder) >= size) return nullptr;
  return std::strcpy(buffer, folder);
}

// The kit's C library is built without C99's %zu, %td and %jd: it prints the
// letters and takes the wrong thing for the %s after them. All three are as
// wide as a long here, so that is what it is told. Every printf ends up in one
// of these (engine.cmake, --wrap).
static const char* knownWords(const char* words, char* own, size_t room) {
  size_t n = std::strlen(words);
  if (n >= room) return words;
  bool changed = false;
  for (size_t k = 0; k < n; k++) {
    if (words[k] != '%') continue;
    if (words[++k] == '%') continue;
    while (words[k] && std::strchr("-+ #0123456789.*'", words[k])) k++;
    if (words[k] != 'z' && words[k] != 't' && words[k] != 'j') continue;
    if (!changed) std::memcpy(own, words, n + 1);
    changed = true, own[k] = 'l';
  }
  return changed ? own : words;
}
#define TYRA_PS3_PRINTF(name)                                                    \
  int __real_##name(struct _reent*, FILE*, const char*, va_list);                \
  int __wrap_##name(struct _reent* r, FILE* f, const char* words, va_list rest) { \
    char own[1024];                                                              \
    return __real_##name(r, f, knownWords(words, own, sizeof(own)), rest);       \
  }
TYRA_PS3_PRINTF(_vfprintf_r)
TYRA_PS3_PRINTF(_svfprintf_r)
TYRA_PS3_PRINTF(_vfiprintf_r)
TYRA_PS3_PRINTF(_svfiprintf_r)
int __wrap_vfprintf(FILE* f, const char* words, va_list rest) {
  return __wrap__vfprintf_r(_REENT, f, words, rest);
}

ssize_t readlink(const char*, char*, size_t) {  // there are no links
  errno = EINVAL;
  return -1;
}

int chdir(const char* to) {
  char next[sizeof(folder)];
  const int n = std::snprintf(next, sizeof(next), "%s%s%s", *to == '/' ? "" : folder, to,
                              *to && to[std::strlen(to) - 1] == '/' ? "" : "/");
  if (n < 0 || n >= static_cast<int>(sizeof(next))) {
    errno = ENAMETOOLONG;
    return -1;
  }
  std::strcpy(folder, next);
  tyraPs3OpenHere(folder);
  return 0;
}

long pathconf(const char*, int) { return 512; }  // of a path, letters

void* aligned_alloc(size_t alignment, size_t size) {
  return memalign(alignment, size);
}

int posix_memalign(void** at, size_t alignment, size_t size) {
  *at = memalign(alignment, size);
  return *at ? 0 : ENOMEM;
}

int clock_gettime(int clock, struct timespec* now) {
  u64 us = sysGetSystemTime();
  // How long the program worked: all but its waits for the GPU and the TV.
  if (clock == CLOCK_THREAD_CPUTIME_ID)
    us -= static_cast<u64>(TyraPs3::waited() * 1e6);
  now->tv_sec = static_cast<time_t>(us / 1000000);
  now->tv_nsec = static_cast<long>(us % 1000000 * 1000);
  return 0;
}

int gethostname(char* name, size_t size) {
  if (size) *name = 0;
  return 0;
}
/* Files here have no owners and no links; std::filesystem asks all the same. */
int fchmod(int, mode_t) { return 0; }
int symlink(const char*, const char*) { return -1; }
int nanosleep(const struct timespec* want, struct timespec* left) {
  if (!want) return -1;
  const u64 us = static_cast<u64>(want->tv_sec) * 1000000 + static_cast<u64>(want->tv_nsec + 999) / 1000;
  // RPCS3 may end a sleep at once after a wait that ran out of time: again.
  for (u64 now = sysGetSystemTime(), end = now + us; now < end; now = sysGetSystemTime()) {
    const u64 rest = end - now;
    sysUsleep(static_cast<u32>(rest < 1000000000 ? rest : 1000000000));
  }
  if (left) left->tv_sec = left->tv_nsec = 0;  // last: it may be `want` itself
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
