/*
# TyraX PS3 target - the C library's calls, before the C library is ready
# (docs/ps3-target.md).
# Licensed under Apache License 2.0
#
# GCC 13 starts std::cout and friends at priority 90; the kit fills in its C
# library's table of system calls at 104 and its locks at 105. The first lock
# taken in between finds an empty table and ends the program before main. Until
# then this table answers. Nothing else runs yet, so a lock is always free. The
# kit's own table replaces it. In C, because the kit's header is not C++.
*/

#include <sys/reent.h>
#include <sys/stat.h>
#include <sys/syscalls.h>

extern int __librt_sys_lwmutex_create_r(struct _reent*, sys_lwmutex_t*,
                                        const sys_lwmutex_attr_t*);
extern caddr_t __librt_sbrk_r(struct _reent*, ptrdiff_t);
extern void __librt_exit(int);
extern _ssize_t __librt_write_r(struct _reent*, int, const void*, size_t);
extern int __librt_fstat_r(struct _reent*, int, struct stat*);
extern int __librt_isatty_r(struct _reent*, int);

int tyraPs3EarlyLibrary = 1;

static int freeLock(struct _reent* r, sys_lwmutex_t* m) { return 0; }
static int takeLock(struct _reent* r, sys_lwmutex_t* m,
                    unsigned long long timeout) {
  return 0;
}

__attribute__((constructor(80))) static void earlyLibrary(void) {
  __syscalls.sbrk_r = __librt_sbrk_r;
  __syscalls.exit = __librt_exit;
  __syscalls.write_r = __librt_write_r;
  __syscalls.fstat_r = __librt_fstat_r;
  __syscalls.isatty_r = __librt_isatty_r;
  __syscalls.sys_lwmutex_create_r = __librt_sys_lwmutex_create_r;
  __syscalls.sys_lwmutex_lock_r = takeLock;
  __syscalls.sys_lwmutex_trylock_r = freeLock;
  __syscalls.sys_lwmutex_unlock_r = freeLock;
}
