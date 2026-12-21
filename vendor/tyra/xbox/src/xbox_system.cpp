/*
# TyraX Xbox target - the console itself: the cycle counter, sleeping, the
# POSIX calls nxdk's libc lacks (declared in xbox/shim/xbox_compat.h), drive
# mounting and thread exit (docs/xbox-target.md).
# Licensed under Apache License 2.0
#
# This file includes <windows.h> (nxdk's Win32 subset) and nothing from the
# engine: ps2sdk's kernel.h declares CreateThread / ExitThread with PS2
# signatures, so the two cannot meet in one translation unit.
*/

#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>
#include <nxdk/mount.h>
#include <direct.h>
#include <sys/stat.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

#include <tamtypes.h>
#include "platform/cycles.hpp"

namespace Tyra {
namespace Platform {

u32 cycles() {
  // The EE's COP0 Count runs at 294.912 MHz; the Xbox's performance counter
  // is scaled to the same rate, so the engine's timers read the same numbers.
  static LARGE_INTEGER freq = {};
  static LARGE_INTEGER start = {};
  if (!freq.QuadPart) {
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
  }
  LARGE_INTEGER now;
  QueryPerformanceCounter(&now);
  const unsigned long long ticks =
      static_cast<unsigned long long>(now.QuadPart - start.QuadPart);
  const unsigned long long hz = static_cast<unsigned long long>(freq.QuadPart);
  // Split to stay inside 64 bits for hours of uptime.
  return static_cast<u32>((ticks / hz) * 294912000ULL +
                          (ticks % hz) * 294912000ULL / hz);
}

}  // namespace Platform
}  // namespace Tyra

// xbox_install.cpp: a read of a D:\ file goes to the hard-drive install.
bool tyraXboxInstallRedirect(const std::string& winPath, std::string& out);

namespace {

// E: (the hard disk's data partition) holds saves; D: (the disc, or the
// XBE's own folder) is mounted by nxdk's automount_d before main().
// The hard disk volume the log lives on, opened once for flushing.
HANDLE logVolume = nullptr;

void flushLog() {
  std::fflush(stdout);
  std::fflush(stderr);
  IO_STATUS_BLOCK io;
  if (logVolume) NtFlushBuffersFile(logVolume, &io);
}

DWORD WINAPI flushLoop(LPVOID) {
  for (;;) {
    Sleep(500);
    flushLog();
  }
}

struct MountDrives {
  MountDrives() {
    if (!nxIsDriveMounted('E'))
      nxMountDrive('E', "\\Device\\Harddisk0\\Partition1\\");
    // The engine's console output (TYRA_LOG, warnings, asserts) has nowhere
    // to go on an Xbox: send it to E:\tyrax-log.txt, line-buffered (PDCLib
    // writes unbuffered output byte by byte, far too slow).
    if (!std::freopen("E:\\tyrax-log.txt", "w", stdout)) return;
    std::setvbuf(stdout, nullptr, _IOLBF, 4096);
    if (std::freopen("E:\\tyrax-err.txt", "w", stderr))
      std::setvbuf(stderr, nullptr, _IOLBF, 4096);
    // The kernel keeps disk writes in RAM until the volume is flushed, and a
    // failed assert calls exit(), which reboots the console straight away:
    // without these flushes the last words never reach the disk. Flush
    // twice a second and once more on the way out.
    ANSI_STRING name;
    RtlInitAnsiString(&name, "\\Device\\Harddisk0\\Partition1");
    OBJECT_ATTRIBUTES attrs;
    InitializeObjectAttributes(&attrs, &name, OBJ_CASE_INSENSITIVE, nullptr,
                               nullptr);
    IO_STATUS_BLOCK io;
    if (!NT_SUCCESS(NtOpenFile(&logVolume,
                               GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE,
                               &attrs, &io, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               FILE_SYNCHRONOUS_IO_ALERT)))
      logVolume = nullptr;
    std::atexit(flushLog);
    CreateThread(nullptr, 0, flushLoop, nullptr, 0, nullptr);
    // 64 MB retail console or 128 MB upgrade: the XBE asks for all of it
    // (tools/xbox/xbe_flags.py), so say what the kernel gave.
    MM_STATISTICS mm = {};
    mm.Length = sizeof(mm);
    if (NT_SUCCESS(MmQueryStatistics(&mm)))
      printf("TyraX Xbox: %lu MB RAM, %lu MB free\n",
                  mm.TotalPhysicalPages / 256, mm.AvailablePages / 256);
  }
} mountDrives;

std::string winPath(const char* path) {
  std::string p = path;
  for (char& c : p)
    if (c == '/') c = '\\';
  return p;
}

// A path to read: the hard-drive install's copy when there is one.
std::string readPath(const char* path) {
  std::string p = winPath(path), installed;
  return tyraXboxInstallRedirect(p, installed) ? installed : p;
}

constexpr int kMaxFiles = 32;
HANDLE files[kMaxFiles] = {};

}  // namespace

extern "C" {

void tyraXboxExitThread(void) { ExitThread(0); }

int nanosleep(const struct timespec* req, struct timespec* rem) {
  if (rem) rem->tv_sec = rem->tv_nsec = 0;
  if (!req) return -1;
  const DWORD ms = static_cast<DWORD>(req->tv_sec * 1000 +
                                      (req->tv_nsec + 999999) / 1000000);
  if (ms == 0)
    SwitchToThread();
  else
    Sleep(ms);
  return 0;
}

void* memalign(size_t alignment, size_t size) {
  // aligned_alloc wants the size to be a multiple of the alignment.
  return aligned_alloc(alignment, (size + alignment - 1) / alignment * alignment);
}

char* getcwd(char* buffer, size_t size) {
  // A game's files sit next to default.xbe, on D:.
  if (!buffer || size < 4) return nullptr;
  std::strcpy(buffer, "D:\\");
  return buffer;
}

size_t strnlen(const char* s, size_t max) {
  size_t n = 0;
  while (n < max && s[n]) n++;
  return n;
}

size_t tyraXboxFreeRamBytes(void) {
  MM_STATISTICS st;
  st.Length = sizeof(st);
  MmQueryStatistics(&st);
  return static_cast<size_t>(st.AvailablePages) * 4096u;
}

int stat(const char* path, struct stat* out) {
  const DWORD a = GetFileAttributesA(readPath(path).c_str());
  if (a == INVALID_FILE_ATTRIBUTES) return -1;
  if (out) {
    out->st_mode = (a & FILE_ATTRIBUTE_DIRECTORY) ? S_IFDIR : S_IFREG;
    out->st_size = 0;
  }
  return 0;
}

int mkdir(const char* path, int) {
  return CreateDirectoryA(winPath(path).c_str(), nullptr) ? 0 : -1;
}

int open(const char* path, int flags, ...) {
  int fd = 0;
  while (fd < kMaxFiles && files[fd]) fd++;
  if (fd == kMaxFiles) return -1;
  const int access = flags & 3;
  const DWORD rw = access == 0   ? GENERIC_READ
                   : access == 1 ? GENERIC_WRITE
                                 : GENERIC_READ | GENERIC_WRITE;
  const bool create = flags & 0x0100, trunc = flags & 0x0200;
  const DWORD how = create ? (trunc ? CREATE_ALWAYS : OPEN_ALWAYS)
                           : (trunc ? TRUNCATE_EXISTING : OPEN_EXISTING);
  const std::string p = rw == GENERIC_READ ? readPath(path) : winPath(path);
  HANDLE h = CreateFileA(p.c_str(), rw, FILE_SHARE_READ, nullptr,
                         how, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return -1;
  files[fd] = h;
  return fd + 3;  // keep clear of 0/1/2
}

int close(int fd) {
  fd -= 3;
  if (fd < 0 || fd >= kMaxFiles || !files[fd]) return -1;
  CloseHandle(files[fd]);
  files[fd] = nullptr;
  return 0;
}

long lseek(int fd, long offset, int origin) {
  fd -= 3;
  if (fd < 0 || fd >= kMaxFiles || !files[fd]) return -1;
  const DWORD r = SetFilePointer(files[fd], offset, nullptr, origin);
  return r == INVALID_SET_FILE_POINTER ? -1 : static_cast<long>(r);
}

long read(int fd, void* buffer, unsigned long size) {
  fd -= 3;
  if (fd < 0 || fd >= kMaxFiles || !files[fd]) return -1;
  DWORD n = 0;
  return ReadFile(files[fd], buffer, size, &n, nullptr) ? static_cast<long>(n)
                                                        : -1;
}

long write(int fd, const void* buffer, unsigned long size) {
  fd -= 3;
  if (fd < 0 || fd >= kMaxFiles || !files[fd]) return -1;
  DWORD n = 0;
  return WriteFile(files[fd], buffer, size, &n, nullptr) ? static_cast<long>(n)
                                                         : -1;
}

}  // extern "C"
