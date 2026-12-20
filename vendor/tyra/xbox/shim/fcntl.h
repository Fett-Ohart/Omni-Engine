// Xbox shim of <fcntl.h>: the open() flags pc_memcard.cpp uses. open() itself
// is xbox/src/xbox_system.cpp's, over the Xbox kernel's file calls.
#pragma once
#define O_RDONLY 0x0000
#define O_WRONLY 0x0001
#define O_RDWR 0x0002
#define O_CREAT 0x0100
#define O_TRUNC 0x0200
#ifdef __cplusplus
extern "C" {
#endif
int open(const char* path, int flags, ...);
#ifdef __cplusplus
}
#endif
