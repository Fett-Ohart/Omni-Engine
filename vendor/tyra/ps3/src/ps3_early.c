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

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/dirent.h>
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

/* The C library hands every path on as it is, and the system knows no "here":
 * a path without a slash in front means a file beside the program. */
static const char* here;
static struct __syscalls_t asIs;
typedef char Whole[1024];

/* A game on a disc: what it writes goes to the hard drive, and so does what it
 * reads when it is installed there (ps3_install.cpp). */
extern const char* tyraPs3Elsewhere(const char* path, int writes, char* to);

static const char* beside(Whole to, const char* path) {
  if (!path || path[0] == '/' || strchr(path, ':')) return path;
  while (path[0] == '.' && (path[1] == '/' || !path[1])) path += path[1] ? 2 : 1;
  const size_t n = strlen(here);
  if (n + strlen(path) >= sizeof(Whole)) return path;
  strcat(strcpy(to, here), path);
  if (!path[0] && n > 1) to[n - 1] = 0; /* "here" itself, without its slash */
  return to;
}

static const char* whole(Whole to, const char* path, int writes) {
  Whole at;
  const char* p = beside(at, path);
  const char* q = p ? tyraPs3Elsewhere(p, writes, to) : p;
  if (q != at) return q;
  return strcpy(to, at);
}

static int openHere(struct _reent* r, const char* path, int flags, int mode) {
  Whole w;
  return asIs.open_r(r, whole(w, path, (flags & O_ACCMODE) != O_RDONLY), flags, mode);
}
static int statHere(struct _reent* r, const char* path, struct stat* s) {
  Whole w;
  return asIs.stat_r(r, whole(w, path, 0), s);
}
static int stat64Here(struct _reent* r, const char* path, struct stat* s) {
  Whole w;
  return asIs.stat64_r(r, whole(w, path, 0), s);
}
static DIR* opendirHere(struct _reent* r, const char* path) {
  Whole w;
  return asIs.opendir_r(r, whole(w, path, 0));
}
static int mkdirHere(struct _reent* r, const char* path, mode_t mode) {
  Whole w;
  return asIs.mkdir_r(r, whole(w, path, 1), mode);
}
static int rmdirHere(struct _reent* r, const char* path) {
  Whole w;
  return asIs.rmdir_r(r, whole(w, path, 1));
}
/* C's remove() comes here with a folder too. */
static int unlinkHere(struct _reent* r, const char* path) {
  Whole w;
  const char* at = whole(w, path, 1);
  const int no = asIs.unlink_r(r, at);
  return no && r->_errno == EISDIR ? asIs.rmdir_r(r, at) : no;
}
static int renameHere(struct _reent* r, const char* from, const char* to) {
  Whole a, b;
  const char *at = whole(a, from, 1), *goal = whole(b, to, 1);
  if (!asIs.rename_r(r, at, goal)) return 0;
  /* The console refuses where a file is already; C's rename() takes its place. */
  const int why = r->_errno;
  struct stat s;
  if (!strcmp(at, goal) || asIs.stat_r(r, at, &s) || S_ISDIR(s.st_mode) || asIs.stat_r(r, goal, &s) || S_ISDIR(s.st_mode) || asIs.unlink_r(r, goal)) {
    r->_errno = why;
    return -1;
  }
  return asIs.rename_r(r, at, goal);
}

void tyraPs3OpenHere(const char* folder) {
  here = folder;
  if (asIs.open_r) return; /* in place already: only the folder is another */
  asIs = __syscalls;
  __syscalls.open_r = openHere;
  __syscalls.stat_r = statHere;
  __syscalls.stat64_r = stat64Here;
  __syscalls.opendir_r = opendirHere;
  __syscalls.mkdir_r = mkdirHere;
  __syscalls.rmdir_r = rmdirHere;
  __syscalls.unlink_r = unlinkHere;
  __syscalls.rename_r = renameHere;
}
