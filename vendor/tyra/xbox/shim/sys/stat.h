// Xbox shim of <sys/stat.h>: mkdir() for pc_memcard.cpp and stat() for the
// engine's "is this file there yet" checks (xbox/src/xbox_system.cpp).
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
struct stat {
  unsigned long st_mode;
  long st_size;
};
#define S_IFDIR 0040000
#define S_IFREG 0100000
int stat(const char* path, struct stat* out);
int mkdir(const char* path, int mode);
#ifdef __cplusplus
}
#endif
