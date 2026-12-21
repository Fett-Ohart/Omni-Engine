/*
# TyraX Omni - PS2 hard-drive install (engine/inc/platform/install.hpp,
# docs/hdd-install.md).
# Licensed under Apache License 2.0
#
# Built only with TYRA_PS2_HDD_INSTALL (engine and game): without it this
# file is empty and disc_map.cpp is unchanged, so the default PS2 build's
# machine code does not move.
*/

#if defined(TYRA_PS2_HDD_INSTALL) && !defined(TYRA_PC)

// A disc boot with a formatted PS2 hard disk (fat PS2 + network adapter, or
// a slim with an internal mod) copies every file of the disc map to
// pfs0:/TYRAX/<volume id>/ in the __common partition, then reads from there:
// disc_map.cpp's open/stat hook sends a translated cdrom0: path here, and
// room packs are skipped (each file on the hard disk is one quick open).
//
// The copy is used only when its marker, written after the last file, names
// this disc: its ISO creation date (the editor stamps each export) and its
// file count and byte total. No hard disk, no __common, a half copy or an
// older disc: the game reads the disc as always.

#include <fcntl.h>
#include <kernel.h>
#include <libcdvd.h>
#include <loadfile.h>
#include <malloc.h>
#include <sifrpc.h>
// fileXio straight, as uLaunchELF and OPL do: mount and devctl have no POSIX
// form, and this file keeps its own descriptors (never mixed with libc's).
// Open flags are iomanX's FIO_O_* (newlib's O_WRONLY is 1, iomanX's
// read-only).
#define NEWLIB_PORT_AWARE
#include <fileXio_rpc.h>
#include <hdd-ioctl.h>
#include <io_common.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "platform/install.hpp"
#include "thread/threading.hpp"

extern void* _gp;

#define EXTERN_IRX(_irx) \
  extern u8 _irx[];      \
  extern int size_##_irx
EXTERN_IRX(poweroff_irx);
EXTERN_IRX(ps2dev9_irx);
EXTERN_IRX(ps2atad_irx);
EXTERN_IRX(ps2hdd_irx);
EXTERN_IRX(ps2fs_irx);

namespace Tyra {
// disc_map.cpp: every (bin/ key, disc path) pair of TYRAFS.MAP.
void discMapForEach(void (*fn)(const char* key, const char* disc, void* u),
                    void* u);
}  // namespace Tyra

namespace {

using Tyra::Install::State;

struct DiscFile {
  std::string disc;  // "_05\F0214.BIN"
  u32 lsn = 0, size = 0;
};

volatile int gState = static_cast<int>(State::Unsupported);
volatile u32 gCopied = 0;
std::vector<DiscFile> gFiles;
u32 gBytes = 0;
bool gListed = false;
std::string gRoot;   // "pfs0:/TYRAX/<volume id>/"
char gStamp[18] = {};  // the ISO's creation date (PVD offset 813)

State get() { return static_cast<State>(gState); }
void set(State s) { gState = static_cast<int>(s); }

bool readSector(u32 lsn, void* buf) {
  sceCdRMode mode;
  mode.trycount = 0;
  mode.spindlctrl = SCECdSpinNom;
  mode.datapattern = SCECdSecS2048;
  mode.pad = 0;
  for (int tries = 0; tries < 20; ++tries) {
    if (!::sceCdRead(lsn, 1, buf, &mode)) {
      Tyra::Threading::sleep(2);
      continue;
    }
    while (::sceCdSync(1)) Tyra::Threading::sleep(1);
    if (::sceCdGetError() == SCECdErNO) return true;
  }
  return false;
}

// Disc file list with sizes: one directory lookup per file, done once (on
// the first bytesNeeded or start, never at boot).
void listDisc() {
  if (gListed) return;
  gListed = true;
  Tyra::discMapForEach(
      [](const char* key, const char* disc, void*) {
        if (std::strncmp(key, "PACKS\\", 6) == 0) return;  // not needed here
        DiscFile f;
        f.disc = disc;
        sceCdlFILE cd;
        std::memset(&cd, 0, sizeof(cd));
        const std::string name = "\\" + f.disc + ";1";
        int found = 0;
        for (int i = 0; i < 3 && !found; ++i)
          found = ::sceCdSearchFile(&cd, name.c_str());
        if (!found) {
          std::printf("TyraX HDD install: not on the disc: %s\n", name.c_str());
          return;
        }
        f.lsn = cd.lsn;
        f.size = cd.size;
        gBytes += f.size;
        gFiles.push_back(std::move(f));
      },
      nullptr);
}

std::string markerPath() { return gRoot + "INSTALL.TXT"; }

std::string markerText() {
  char buf[96];
  std::snprintf(buf, sizeof(buf), "disc %s files %u bytes %u\n", gStamp,
                static_cast<unsigned>(gFiles.size()), gBytes);
  return buf;
}

bool markerMatches() {
  const int fd = fileXioOpen(markerPath().c_str(), FIO_O_RDONLY);
  if (fd < 0) return false;
  char buf[96] = {};
  fileXioRead(fd, buf, sizeof(buf) - 1);
  fileXioClose(fd);
  // The stamp alone decides at boot (no directory walk): the count and size
  // were written from this same disc, which the stamp names.
  char want[40];
  std::snprintf(want, sizeof(want), "disc %s ", gStamp);
  return std::strncmp(buf, want, std::strlen(want)) == 0;
}

std::string toPfs(const std::string& disc) {  // "_05\F0214.BIN" -> pfs path
  std::string p = gRoot + disc;
  for (char& c : p)
    if (c == '\\') c = '/';
  return p;
}

void makeDirs(const std::string& path) {  // ends with '/'
  for (size_t i = 6; i < path.size(); ++i)  // after "pfs0:/"
    if (path[i] == '/') fileXioMkdir(path.substr(0, i).c_str(), 0777);
}

void deleteTree(const std::string& dir) {  // ends with '/'
  const int d = fileXioDopen(dir.c_str());
  if (d >= 0) {
    iox_dirent_t e;
    while (fileXioDread(d, &e) > 0) {
      if (!std::strcmp(e.name, ".") || !std::strcmp(e.name, "..")) continue;
      const std::string p = dir + e.name;
      if (FIO_S_ISDIR(e.stat.mode))
        deleteTree(p + "/");
      else
        fileXioRemove(p.c_str());
    }
    fileXioDclose(d);
  }
  fileXioRmdir(dir.substr(0, dir.size() - 1).c_str());
}

void copyThread(void*) {
  constexpr u32 kChunk = 64;  // sectors: 128 KB per drive command
  unsigned char* buf = (unsigned char*)memalign(64, kChunk * 2048u);
  bool ok = buf != nullptr;
  sceCdRMode mode;
  mode.trycount = 0;
  mode.spindlctrl = SCECdSpinNom;
  mode.datapattern = SCECdSecS2048;
  mode.pad = 0;
  for (size_t i = 0; ok && i < gFiles.size(); ++i) {
    const DiscFile& f = gFiles[i];
    const std::string out = toPfs(f.disc);
    makeDirs(out.substr(0, out.rfind('/') + 1));
    const int fd =
        fileXioOpen(out.c_str(), FIO_O_WRONLY | FIO_O_CREAT | FIO_O_TRUNC, 0666);
    if (fd < 0) {
      std::printf("TyraX HDD install: cannot write %s (%d)\n", out.c_str(), fd);
      ok = false;
      break;
    }
    const u32 sectors = (f.size + 2047u) / 2048u;
    u32 done = 0;
    int busy = 0, errors = 0;
    while (ok && done < sectors) {
      const u32 n = sectors - done < kChunk ? sectors - done : kChunk;
      SyncDCache(buf, buf + n * 2048u);
      // 0 = the drive is serving the game's own reads: wait for it (the
      // game keeps loading from the disc while the copy runs).
      if (!::sceCdRead(f.lsn + done, n, buf, &mode)) {
        if (++busy > 15000) {  // ~30 s without the drive
          std::printf("TyraX HDD install: drive busy too long\n");
          ok = false;
        }
        Tyra::Threading::sleep(2);
        continue;
      }
      busy = 0;
      while (::sceCdSync(1)) Tyra::Threading::sleep(1);
      if (::sceCdGetError() != SCECdErNO) {
        if (++errors > 20) {
          std::printf("TyraX HDD install: disc read error %d\n",
                      ::sceCdGetError());
          ok = false;
        }
        continue;
      }
      const u32 first = done * 2048u;
      const u32 bytes = f.size - first < n * 2048u ? f.size - first : n * 2048u;
      const int put = fileXioWrite(fd, buf, (int)bytes);
      if (put != (int)bytes) {
        std::printf("TyraX HDD install: write %d of %u\n", put, bytes);
        ok = false;
      }
      gCopied += bytes;
      done += n;
    }
    fileXioClose(fd);
    if (!ok) std::printf("TyraX HDD install: failed at %s\n", f.disc.c_str());
  }
  std::free(buf);
  if (ok) {
    const std::string text = markerText();
    const int fd =
        fileXioOpen(markerPath().c_str(), FIO_O_WRONLY | FIO_O_CREAT | FIO_O_TRUNC, 0666);
    ok = fd >= 0 &&
         fileXioWrite(fd, text.data(), (int)text.size()) == (int)text.size();
    if (fd >= 0) fileXioClose(fd);
  }
  if (ok)
    std::printf("TyraX HDD install: %u files, %u KB, to %s\n",
                static_cast<unsigned>(gFiles.size()), gBytes / 1024,
                gRoot.c_str());
  set(ok ? State::Installed : State::Failed);
  ExitDeleteThread();
}

}  // namespace

// disc_map.cpp, from prepareDiscMap (disc boots only, before other threads):
// the hard-disk modules, __common, and whether this disc's copy is there.
void tyraPs2InstallBoot() {
  int ret = 0;
  SifExecModuleBuffer(&poweroff_irx, size_poweroff_irx, 0, nullptr, &ret);
  SifExecModuleBuffer(&ps2dev9_irx, size_ps2dev9_irx, 0, nullptr, &ret);
  if (ret < 0) return;  // no expansion bay / network adapter
  SifExecModuleBuffer(&ps2atad_irx, size_ps2atad_irx, 0, nullptr, &ret);
  if (ret < 0) return;
  static const char hddArgs[] = "-o\0" "4\0" "-n\0" "20";
  SifExecModuleBuffer(&ps2hdd_irx, size_ps2hdd_irx, sizeof(hddArgs), hddArgs,
                      &ret);
  if (ret < 0) return;
  static const char pfsArgs[] = "-m\0" "4\0" "-o\0" "10\0" "-n\0" "40";
  SifExecModuleBuffer(&ps2fs_irx, size_ps2fs_irx, sizeof(pfsArgs), pfsArgs,
                      &ret);
  if (ret < 0) return;
  fileXioInit();
  // 0 = present and formatted (1 unformatted, 2 unusable, 3 none).
  if (fileXioDevctl("hdd0:", HDIOC_STATUS, nullptr, 0, nullptr, 0) != 0) return;
  if (fileXioMount("pfs0:", "hdd0:__common", FIO_MT_RDWR) < 0) return;

  // The Primary Volume Descriptor: volume id (offset 40) and creation date.
  static unsigned char pvd[2048] __attribute__((aligned(64)));
  if (!readSector(16, pvd)) return;
  std::memcpy(gStamp, pvd + 813, 16);
  std::string id;
  for (int i = 40; i < 72; ++i) {
    const char c = static_cast<char>(pvd[i]);
    if (c == ' ' || c == 0) break;
    const bool keep = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                      (c >= '0' && c <= '9') || c == '_';
    id += keep ? c : '_';
  }
  if (id.empty()) id = "GAME";
  gRoot = "pfs0:/TYRAX/" + id + "/";
  set(markerMatches() ? State::Installed : State::None);
  std::printf("TyraX HDD install: hard disk ready, %s\n",
              get() == State::Installed ? "reading from the copy"
                                        : "no copy of this disc");
#if defined(TYRA_PS2_HDD_INSTALL_SELFTEST)
  // -DTYRA_PS2_HDD_INSTALL_SELFTEST: no copy yet -> install now, while the
  // game boots on from the disc (docs/hdd-install.md, Testing).
  if (get() == State::None) {
    std::printf("INSTALL selftest: needs %llu KB, free %llu MB\n",
                Tyra::Install::bytesNeeded() / 1024,
                Tyra::Install::bytesFree() / (1024 * 1024));
    std::printf("INSTALL selftest: start %s\n",
                Tyra::Install::start() ? "ok" : "refused");
  }
#endif
}

// disc_map.cpp's open/stat hook: "cdrom0:\_05\F0214.BIN;1" -> the copy.
bool tyraPs2InstallRedirect(const std::string& discPath, std::string& out) {
  if (get() != State::Installed) return false;
  size_t from = discPath.find(':');
  if (from == std::string::npos) return false;
  from++;
  while (from < discPath.size() && discPath[from] == '\\') from++;
  std::string rel = discPath.substr(from);
  const size_t ver = rel.rfind(";1");
  if (ver != std::string::npos) rel.resize(ver);
  out = toPfs(rel);
  static bool told = false;
  if (!told) {
    told = true;
    std::printf("TyraX HDD install: first read from the copy: %s\n",
                out.c_str());
  }
  return true;
}

namespace Tyra {
namespace Install {

State state() { return get(); }

unsigned long long bytesNeeded() {
  if (get() == State::Unsupported) return 0;
  listDisc();
  return gBytes;
}

unsigned long long bytesFree() {
  if (get() == State::Unsupported) return 0;
  const int zone = fileXioDevctl("pfs0:", PDIOC_ZONESZ, nullptr, 0, nullptr, 0);
  const int zones =
      fileXioDevctl("pfs0:", PDIOC_ZONEFREE, nullptr, 0, nullptr, 0);
  if (zone <= 0 || zones < 0) return 0;
  return static_cast<unsigned long long>(zone) * static_cast<unsigned>(zones);
}

bool start() {
  const State s = get();
  if (s == State::Unsupported || s == State::Copying || s == State::Installed)
    return false;
  listDisc();
  deleteTree(gRoot);  // an older or broken copy; its space counts as free
  if (bytesFree() < static_cast<unsigned long long>(gBytes) + 4u * 1024 * 1024) {
    set(State::NoSpace);
    return false;
  }
  gCopied = 0;
  set(State::Copying);
  makeDirs(gRoot);
  static unsigned char stack[16 * 1024] __attribute__((aligned(16)));
  ee_thread_t th;
  std::memset(&th, 0, sizeof(th));
  th.gp_reg = &_gp;
  th.func = reinterpret_cast<void*>(copyThread);
  th.stack = stack;
  th.stack_size = sizeof(stack);
  th.initial_priority = 0x7;  // the room-pack reader's level: waits, never spins
  const int id = CreateThread(&th);
  if (id < 0) {
    set(State::Failed);
    return false;
  }
  StartThread(id, nullptr);
  return true;
}

float progress() {
  if (get() == State::Installed) return 1.0F;
  if (gBytes == 0) return 0.0F;
  return static_cast<float>(gCopied) / static_cast<float>(gBytes);
}

void remove() {
  const State s = get();
  if (s == State::Unsupported || s == State::Copying) return;
  set(State::None);  // reads go back to the disc before anything is deleted
  deleteTree(gRoot);
}

}  // namespace Install
}  // namespace Tyra

#endif  // TYRA_PS2_HDD_INSTALL && !TYRA_PC
