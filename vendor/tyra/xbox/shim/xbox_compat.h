// TyraX Xbox target: included ahead of every engine and game source
// (-include, see xbox/CMakeLists.txt). The few POSIX calls the engine makes
// that nxdk's libc (PDCLib + xboxrt) does not have, declared here and defined
// in xbox/src/xbox_system.cpp, so the engine sources compile unchanged.
#pragma once

// ps2sdk's kernel.h and nxdk's Win32 layer both have CreateThread,
// ExitThread and GetThreadId, as plain C symbols. Every engine and game file
// sees the PS2 ones (pc/src/pc_kernel.cpp) under other names; the one file
// that talks to Win32 (xbox_system.cpp) is compiled with TYRA_XBOX_WINAPI.
#if !defined(TYRA_XBOX_WINAPI)
#define CreateThread tyraPs2CreateThread
#define ExitThread tyraPs2ExitThread
#define GetThreadId tyraPs2GetThreadId
#define TerminateThread tyraPs2TerminateThread
#define SuspendThread tyraPs2SuspendThread
#define ResumeThread tyraPs2ResumeThread
#endif
#include <stddef.h>
#include <stdlib.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif
int nanosleep(const struct timespec* req, struct timespec* rem);
void* memalign(size_t alignment, size_t size);
char* getcwd(char* buffer, size_t size);
size_t strnlen(const char* s, size_t max);
// A small POSIX file-descriptor layer for pc_memcard.cpp.
int close(int fd);
long lseek(int fd, long offset, int origin);
long read(int fd, void* buffer, unsigned long size);
long write(int fd, const void* buffer, unsigned long size);
#ifdef __cplusplus
}
// Linux's libstdc++ pulls these in through other headers; libc++ does not.
#include <sstream>
namespace std {
using ::aligned_alloc;
}
#endif
