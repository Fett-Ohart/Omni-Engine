/*
# TyraX PC target (docs/pc-target.md) - libmc, the PS2 memory card library,
# on a folder of the PC. A game's saves land as ordinary files:
#   $TYRA_PC_SAVE_DIR/port<N>/<the card path>   (default ./pc-memcard)
# Every call finishes at once; mcSync hands back the result of the last call,
# which is how the game's own code already reads libmc.
# Licensed under Apache License 2.0
*/

#include <libmc.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <string>

#if defined(_WIN32) && !defined(NXDK)
#include <direct.h>
#include <io.h>
#define TYRA_PC_MKDIR(p) _mkdir(p)
#ifndef O_BINARY
#define O_BINARY _O_BINARY
#endif
#else
#define TYRA_PC_MKDIR(p) mkdir(p, 0755)
#define O_BINARY 0
#endif

#if defined(TYRA_XBOX360)
extern "C" const char* tyraX360SaveFolder(void);  // xbox360/src/x360_save.cpp
extern "C" void tyraX360SaveWritten(void);
#endif

namespace {

// The card's own answers (sceMcRes*): 0 ok, -4 no such file or folder.
constexpr int kNoEntry = -4;
constexpr int kOpenFlagRead = 0x0001, kOpenFlagWrite = 0x0002,
              kOpenFlagCreate = 0x0200, kOpenFlagTrunc = 0x0400;

int lastResult = 0;

std::string root(int port) {
  const char* env = getenv("TYRA_PC_SAVE_DIR");
#if defined(NXDK)
  // The Xbox's disc is read-only: saves live on its hard disk, under the
  // title's folder in E:\UDATA (mounted by xbox_system.cpp).
  std::string r = env && *env ? env : "E:\\UDATA\\54595258";
#elif defined(TYRA_XBOX360)
  std::string r = tyraX360SaveFolder();
#elif defined(TYRA_PS3)
  // Next to the game's files (ps3/src/ps3_system.cpp): the hard disk for an
  // installed game. TODO: the system's own save folders, for a game on a disc.
  char here[1024] = "";
  getcwd(here, sizeof(here));
  std::string r = std::string(here) + "pc-memcard";
#else
  std::string r = env && *env ? env : "pc-memcard";
#endif
#if !defined(TYRA_XBOX360)  // a drive, there already
  TYRA_PC_MKDIR(r.c_str());
#endif
  r += "/port" + std::to_string(port);
  TYRA_PC_MKDIR(r.c_str());
  return r;
}

std::string hostPath(int port, const char* name) {
  while (*name == '/') ++name;
  return root(port) + "/" + name;
}

int finish(int result) {
  lastResult = result;
  return 0;
}

}  // namespace

extern "C" {

int mcInit(int) { return 0; }
int mcReset(void) { return 0; }
int mcChangeThreadPriority(int) { return 0; }

int mcSync(int, int* cmd, int* result) {
  if (cmd) *cmd = 0;
  if (result) *result = lastResult;
  return 1;  // MC_WAIT: the call has finished
}

int mcGetInfo(int, int, int* type, int* freeSpace, int* format) {
  if (type) *type = MC_TYPE_PS2;
  if (freeSpace) *freeSpace = 8000;  // an empty 8 MB card, in KB
  if (format) *format = 1;
  return finish(0);
}

int mcOpen(int port, int, const char* name, int mode) {
  int flags = O_BINARY;
  const bool rd = mode & kOpenFlagRead, wr = mode & kOpenFlagWrite;
  flags |= rd && wr ? O_RDWR : wr ? O_WRONLY : O_RDONLY;
  if (mode & kOpenFlagCreate) flags |= O_CREAT;
  if (mode & kOpenFlagTrunc) flags |= O_TRUNC;
  const int fd = open(hostPath(port, name).c_str(), flags, 0644);
  return finish(fd >= 0 ? fd : kNoEntry);
}

int mcClose(int fd) {
  const int r = close(fd);
#if defined(TYRA_XBOX360)
  tyraX360SaveWritten();
#endif
  return finish(r == 0 ? 0 : kNoEntry);
}

int mcSeek(int fd, int offset, int origin) {
  const long r = lseek(fd, offset, origin);
  return finish(r < 0 ? kNoEntry : (int)r);
}

int mcRead(int fd, void* buffer, int size) {
  const long r = read(fd, buffer, size);
  return finish(r < 0 ? kNoEntry : (int)r);
}

int mcWrite(int fd, const void* buffer, int size) {
  const long r = write(fd, buffer, size);
  return finish(r < 0 ? kNoEntry : (int)r);
}

int mcFlush(int) { return finish(0); }

int mcMkDir(int port, int, const char* name) {
  // The card answers -4 for a folder that is already there.
  return finish(TYRA_PC_MKDIR(hostPath(port, name).c_str()) == 0 ? 0 : kNoEntry);
}

int mcChdir(int, int, const char*, char* currentDir) {
  if (currentDir) currentDir[0] = 0;
  return finish(0);
}

int mcGetDir(int, int, const char*, unsigned, int, sceMcTblGetDir*) {
  return finish(0);  // no entries: nothing in TyraX lists a card folder yet
}

int mcSetFileInfo(int, int, const char*, const sceMcTblGetDir*, unsigned) {
  return finish(0);
}

int mcDelete(int port, int, const char* name) {
  const std::string p = hostPath(port, name);
  const int r = remove(p.c_str());
  return finish(r == 0 ? 0 : kNoEntry);
}

int mcFormat(int, int) { return finish(0); }
int mcUnformat(int, int) { return finish(0); }
int mcGetEntSpace(int, int, const char*) { return finish(0); }

int mcRename(int port, int, const char* oldName, const char* newName) {
  const int r = rename(hostPath(port, oldName).c_str(),
                       hostPath(port, newName).c_str());
  return finish(r == 0 ? 0 : kNoEntry);
}

int mcEraseBlock(int, int, int, int) { return finish(0); }
int mcReadPage(int, int, unsigned int, void*) { return finish(0); }
int mcWritePage(int, int, int, const void*) { return finish(0); }

}  // extern "C"
