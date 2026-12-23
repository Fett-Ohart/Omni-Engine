/*
# TyraX Xbox 360 target - where saved games go (docs/xbox360-target.md): a
# package on the hard disk, as the console keeps every game's saves, mounted as
# the drive save:. The game's own folder can be a disc, and Xenia opens it for
# reading only. pc_memcard.cpp puts the memory card's files in it.
# Licensed under Apache License 2.0
*/

#include <cstdio>

#include "xsdk/kernel.h"
#include "xsdk/xam.h"

namespace {

XsdkSave package;
XAM_OVERLAPPED flush;
// Nobody's in particular: the same saves with and without a profile signed in.
constexpr uint32_t kNobody = 0xFE;
bool tried = false, mounted = false, flushing = false;

void finishFlush() {
  if (!flushing) return;
  flushing = false;
  const uint32_t r = xsdk_xam_wait(&flush, 10000, nullptr);
  if (r != ERROR_SUCCESS)
    std::printf("TyraX 360: the save was not kept (0x%08X)\n",
                static_cast<unsigned>(r));
}

}  // namespace

extern "C" {

const char* tyraX360SaveFolder(void) {
  finishFlush();
  if (!tried) {
    tried = true;
    static const uint16_t shown[] = {'S', 'a', 'v', 'e', 'd', ' ',
                                     'g', 'a', 'm', 'e', 's', 0};
    uint32_t r = xsdk_save_mount(&package, kNobody, "save", "saves", shown);
    if (r == ERROR_IO_PENDING) r = xsdk_save_wait(&package, 10000);
    mounted = r == ERROR_SUCCESS;
    if (!mounted)
      std::printf("TyraX 360: no place for saved games (0x%08X)\n",
                  static_cast<unsigned>(r));
  }
  return "save:";
}

// A file in it was written and closed: have the console keep it now, without
// holding the game up. The package stays open until the game ends.
void tyraX360SaveWritten(void) {
  if (!mounted) return;
  finishFlush();
  xsdk_xam_prepare(&flush);
  flushing = xsdk_xam_returned(&flush, XamContentFlush("save", &flush)) ==
             ERROR_IO_PENDING;
}

}  // extern "C"
