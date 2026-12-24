/*
# _____        ____   ___
#   |     \/   ____| |___|
#   |     |   |   \  |   |
#-----------------------------------------------------------------------
# Copyright 2022, tyra - https://github.com/h4570/tyra
# Licensed under Apache License 2.0
*/

// The disc map: how a game booted from an exported ISO finds bin/ files that
// are not stored under their bin/ names.
//
// The console's CD driver (cdvdman, in every BIOS) reads ONE sector of a
// directory and keeps names in a 16-byte field, so the editor's ISO export
// cannot put bin/'s tree on the disc as it is - an asset folder with a
// hundred files would be invisible past its first sector. It stores every
// file as "_NN\FNNNN.BIN" instead and writes TYRAFS.MAP at the disc root,
// one "<BIN PATH>\t<DISC PATH>" line per file (src/isoexport.cpp in the
// editor). Lines without a tab are comments.
//
// Translation happens at libcglue's path ops - the layer every fopen(),
// ifstream and stat() on the EE goes through - so it covers code that builds
// cdrom0: paths on its own (tinyobj opening an .mtl beside its .obj) and not
// only FileUtils::fromCwd. A cdrom0: path that is not in the map (or a disc
// without a map) still gets the ISO9660 spelling: upper case, '\' and ";1".
//
// LOADING happens on the main thread before any other thread exists: the
// first cdrom0: open reads it (in practice the engine's early PS2LINK.RUN
// probe, before the IOP reboot - PCSX2 log, 2026-12-06), and at the latest
// Engine::initAll's prepareDiscMap() does, right after the IOP modules are up
// (it also re-installs the hook over the table fileXio brought). So the audio
// and streaming threads never see a half-built map, and there is no lock. A
// map that cannot be read is retried a few times and then reported on the EE
// console ("TyraX disc map: ..."); it is never silently empty.
//
// THE HOOK uses ps2sdk's own _libcglue_fdman_path_ops_t from ps2sdkapi.h
// (no hand-copied layout: a field ps2sdk adds or moves is a compile error
// here, not a jump through garbage). An SDK whose ps2sdkapi.h predates fdman
// gets no hook; fromCwd then translates its own result, which covers every
// generated game (LeanObjLoader derives sibling paths from bin/ names) but
// not tinyobj's .mtl lookup - that combination is reported once at load.

#include <sys/stat.h>
#include <sys/types.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#if __has_include(<ps2sdkapi.h>)
#include <ps2sdkapi.h>
#endif

#include "file/file_utils.hpp"

#if defined(TYRA_PS2_HDD_INSTALL) && !defined(TYRA_PC)
// Modified by TyraX Omni: the optional hard-disk install (ps2_install.cpp,
// docs/hdd-install.md). Without the define nothing below changes.
#include "platform/install.hpp"
void tyraPs2InstallBoot();
bool tyraPs2InstallRedirect(const std::string& discPath, std::string& out);
#define TYRA_HDD_INSTALL 1
#else
#define TYRA_HDD_INSTALL 0
#endif

// The fdman-era ps2sdkapi.h (PS2DEV v2.0.0 and later) is recognised by a
// macro it introduced alongside the path ops; an older header that merely
// shares the file name defines none of this.
#if defined(LIBCGLUE_SUPPORT_NAMCO_SYSTEM_2x6)
#define TYRA_DISC_MAP_HOOK 1
#else
#define TYRA_DISC_MAP_HOOK 0
#endif

#if TYRA_DISC_MAP_HOOK
#include <fcntl.h>
#include <kernel.h>
#include <libcdvd.h>
#include <malloc.h>
#include "platform/cycles.hpp"
#include "thread/threading.hpp"
extern void* _gp;
#endif

namespace Tyra {
namespace {

constexpr const char* kMapKey = "TYRAFS.MAP";
constexpr int kLoadAttempts = 3;

bool g_loaded = false;      // the map was read, or given up on
bool g_hookActive = false;  // libcglue's path ops route through us
// The map, two allocations however many files: every key and value lives in
// one NUL-separated blob, and g_entries holds (keyOffset, valueOffset) pairs
// sorted by key for a binary search. An unordered_map of std::string was two
// heap blocks per file (most keys outgrow the SSO), ~200 KB of fragmented
// heap for a full disc on a 32 MB machine.
std::string g_blob;
std::vector<std::pair<uint32_t, uint32_t>> g_entries;

bool isCdrom(const char* p) { return std::strncmp(p, "cdrom", 5) == 0; }

// "cdrom0:\aster/./x/../glow.mtl;1" -> prefix "cdrom0:", key
// "ASTER\GLOW.MTL": upper case, '\' separators, no version, and "." / ".."
// segments resolved the way the editor's map keys are written (bin-relative,
// never with either).
void split(const char* path, std::string& prefix, std::string& key) {
  const char* colon = std::strchr(path, ':');
  const char* rest = colon ? colon + 1 : path;
  prefix.assign(path, rest - path);
  key.clear();
  std::string seg;
  auto flush = [&]() {
    if (seg.empty() || seg == ".") {
    } else if (seg == "..") {
      const size_t cut = key.find_last_of('\\');
      key.resize(cut == std::string::npos ? 0 : cut);
    } else {
      if (!key.empty()) key += '\\';
      key += seg;
    }
    seg.clear();
  };
  for (; *rest && *rest != ';'; rest++) {
    const char c = *rest;
    if (c == '/' || c == '\\')
      flush();
    else
      seg += (char)std::toupper((unsigned char)c);
  }
  flush();
}

const char* lookup(const std::string& key) {
  const char* blob = g_blob.c_str();
  auto it = std::lower_bound(
      g_entries.begin(), g_entries.end(), key,
      [blob](const std::pair<uint32_t, uint32_t>& e, const std::string& k) {
        return std::strcmp(blob + e.first, k.c_str()) < 0;
      });
  if (it == g_entries.end() || key != blob + it->first) return nullptr;
  return blob + it->second;
}

bool readMap() {
  // Opened by its own disc name; translate() passes this one key through
  // without loading, so the hook cannot recurse into here.
  FILE* f = std::fopen("cdrom0:\\TYRAFS.MAP;1", "rb");
  if (!f) return false;
  g_blob.clear();
  g_entries.clear();
  if (std::fseek(f, 0, SEEK_END) == 0) {
    const long size = std::ftell(f);
    if (size > 0) {
      g_blob.reserve((size_t)size + 1);
      g_entries.reserve((size_t)size / 24);
    }
    std::fseek(f, 0, SEEK_SET);
  }
  char line[512];
  bool skipping = false;  // inside an over-long line
  while (std::fgets(line, sizeof(line), f)) {
    const size_t len = std::strlen(line);
    const bool newline = len > 0 && line[len - 1] == '\n';
    if (skipping) {  // the tail of an over-long line
      skipping = !newline;
      continue;
    }
    if (!newline && !std::feof(f)) {  // a final line without '\n' is whole
      std::printf("TyraX disc map: skipped a line over %d bytes\n",
                  (int)sizeof(line) - 1);
      skipping = true;
      continue;
    }
    char* tab = std::strchr(line, '\t');
    if (!tab) continue;  // comments carry no tab
    *tab = '\0';
    char* value = tab + 1;
    value[std::strcspn(value, "\r\n")] = '\0';
    if (!*line || !*value) continue;
    const uint32_t k = (uint32_t)g_blob.size();
    g_blob.append(line).push_back('\0');
    const uint32_t v = (uint32_t)g_blob.size();
    g_blob.append(value).push_back('\0');
    g_entries.emplace_back(k, v);
  }
  std::fclose(f);
  const char* blob = g_blob.c_str();
  std::sort(g_entries.begin(), g_entries.end(),
            [blob](const std::pair<uint32_t, uint32_t>& a,
                   const std::pair<uint32_t, uint32_t>& b) {
              return std::strcmp(blob + a.first, blob + b.first) < 0;
            });
  return true;
}

void loadMap() {
  if (g_loaded) return;
  bool ok = false;
  for (int i = 0; i < kLoadAttempts && !ok; ++i) ok = readMap();
  g_loaded = true;
  if (!ok) {
    // An ISO exported before the map existed (or a hand-made disc) keeps the
    // bin/ tree and needs none. On a disc that HAS one, this line is the only
    // trace of why every asset fails to open.
    std::printf(
        "TyraX disc map: cannot read cdrom0:\\TYRAFS.MAP;1 - paths keep their "
        "bin/ names (fine for a disc exported before the map existed)\n");
    return;
  }
  std::printf("TyraX disc map: %d files%s\n", (int)g_entries.size(),
              g_hookActive ? "" : " (no libcglue path hook in this ps2sdk: "
                                  "tinyobj .mtl lookups will not resolve)");
}

// true = `out` holds the path to open instead of `in`
bool translate(const char* in, std::string& out) {
  if (!in || !isCdrom(in)) return false;
  std::string prefix, key;
  split(in, prefix, key);
  if (key.empty()) return false;
  if (key != kMapKey) {
    loadMap();
    if (const char* disc = lookup(key)) key = disc;
  }
  out = prefix + "\\" + key + ";1";
  return true;
}

// ---------------------------------------------------------------------------
// Room packs (docs/disc-image.md "Room packs"). The ISO export writes one
// PACKS\S<scene>_L<layer>.PAK per streaming layer: every file the layer's
// objects open (models, materials, textures), back to back. Opening each of
// those files on its own costs a directory read plus a seek apiece - in PCSX2
// with real disc timing a 30 KB texture took ~450 ms and the estate library
// 27 s. A pack is ONE open and one sequential sweep (~1 s for a room), read
// by a background thread so the game keeps drawing, and then served from RAM:
// the open hook below hands out memory-backed descriptors for the pack's
// files, so every loader (libpng, tinyobj, TmdlStream) works unchanged.
//
// Pack layout, little-endian: "TXPK", u32 version (1), u32 count, then count
// entries {u32 offset, u32 size, u16 keyLen, key bytes (map-key spelling)},
// then the data. Offsets are from the start of the pack.
constexpr int kMaxPacks = 4;
constexpr int kPackFree = 0, kPackQueued = 1, kPackRead = 2, kPackReady = 3,
              kPackReading = 4, kPackFailed = -1;

struct PackSlot {
  volatile int state = kPackFree;
  std::string discFile;  // translated cdrom0: path of the .PAK
  unsigned char* data = nullptr;
  uint32_t size = 0;
  // (key, offset, size) sorted by key, once kPackReady
  std::vector<std::pair<std::string, std::pair<uint32_t, uint32_t>>> files;
  int openFds = 0;
  bool releaseWanted = false;
};
PackSlot g_packs[kMaxPacks];

[[maybe_unused]] void freePack(PackSlot& p) {
  std::free(p.data);
  p.data = nullptr;
  p.size = 0;
  p.files.clear();
  p.files.shrink_to_fit();
  p.openFds = 0;
  p.releaseWanted = false;
  p.state = kPackFree;
}

// Main thread: kPackRead -> parse the index. A malformed pack fails whole.
[[maybe_unused]] bool parsePack(PackSlot& p) {
  const unsigned char* d = p.data;
  auto rd32 = [d](uint32_t o) {
    return (uint32_t)d[o] | ((uint32_t)d[o + 1] << 8) |
           ((uint32_t)d[o + 2] << 16) | ((uint32_t)d[o + 3] << 24);
  };
  if (p.size < 12 || std::memcmp(d, "TXPK", 4) != 0 || rd32(4) != 1)
    return false;
  const uint32_t count = rd32(8);
  uint32_t o = 12;
  if (count > (p.size - 12) / 10) return false;  // more than would fit
  p.files.reserve(count);
  for (uint32_t i = 0; i < count; ++i) {
    if (o + 10 > p.size) return false;
    const uint32_t off = rd32(o), sz = rd32(o + 4);
    const uint32_t kl = (uint32_t)d[o + 8] | ((uint32_t)d[o + 9] << 8);
    o += 10;
    if (o + kl > p.size || off > p.size || sz > p.size - off) return false;
    p.files.emplace_back(std::string((const char*)d + o, kl),
                         std::make_pair(off, sz));
    o += kl;
  }
  std::sort(p.files.begin(), p.files.end(),
            [](const auto& a, const auto& b) { return a.first < b.first; });
  return true;
}

// Any thread (open/stat hooks): a ready pack's copy of `key`.
[[maybe_unused]] bool findPacked(const std::string& key, int* slot, uint32_t* off,
                uint32_t* size) {
  for (int s = 0; s < kMaxPacks; ++s) {
    PackSlot& p = g_packs[s];
    if (p.state != kPackReady) continue;
    auto it = std::lower_bound(
        p.files.begin(), p.files.end(), key,
        [](const auto& e, const std::string& k) { return e.first < k; });
    if (it == p.files.end() || it->first != key) continue;
    *slot = s;
    *off = it->second.first;
    *size = it->second.second;
    return true;
  }
  return false;
}

#if TYRA_DISC_MAP_HOOK
_libcglue_fdman_path_ops_t g_orig;
_libcglue_fdman_path_ops_t g_hooked;

// A descriptor over one packed file: plain memory reads.
struct MemFd {
  int slot;
  const unsigned char* data;
  uint32_t size, pos;
  char name[1];  // the path it was opened by (fstat -> stat goes by name)
};

int memRead(void* u, void* buf, int n) {
  MemFd* f = (MemFd*)u;
  if (n <= 0) return 0;
  uint32_t left = f->size - f->pos;
  if ((uint32_t)n > left) n = (int)left;
  std::memcpy(buf, f->data + f->pos, (size_t)n);
  f->pos += (uint32_t)n;
  return n;
}
int64_t memSeek64(void* u, int64_t off, int whence) {
  MemFd* f = (MemFd*)u;
  int64_t base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? f->pos : f->size;
  int64_t np = base + off;
  if (np < 0) return -22;  // -EINVAL
  if (np > (int64_t)f->size) np = f->size;
  f->pos = (uint32_t)np;
  return np;
}
int memSeek(void* u, int off, int whence) {
  return (int)memSeek64(u, off, whence);
}
int memClose(void* u) {
  MemFd* f = (MemFd*)u;
  PackSlot& p = g_packs[f->slot];
  if (--p.openFds <= 0 && p.releaseWanted) freePack(p);
  std::free(f);
  return 0;
}
char* memName(void* u) { return ((MemFd*)u)->name; }
int memGetFd(void*) { return -1; }

_libcglue_fdman_fd_ops_t g_memOps;  // zero = unsupported; filled at install

int hookedOpen(_libcglue_fdman_fd_info_t* info, const char* path, int flags,
               mode_t mode) {
  if (path && isCdrom(path) && (flags & 3) == O_RDONLY) {
    std::string prefix, key;
    split(path, prefix, key);
    int slot;
    uint32_t off, size;
    if (findPacked(key, &slot, &off, &size)) {
      const size_t len = std::strlen(path);
      MemFd* f = (MemFd*)std::malloc(sizeof(MemFd) + len);
      if (!f) return -12;  // -ENOMEM
      f->slot = slot;
      f->data = g_packs[slot].data + off;
      f->size = size;
      f->pos = 0;
      std::memcpy(f->name, path, len + 1);
      g_packs[slot].openFds++;
      info->userdata = f;
      info->ops = &g_memOps;
      return 0;
    }
  }
  std::string t;
  if (translate(path, t)) {
#if TYRA_HDD_INSTALL
    std::string h;
    if ((flags & 3) == O_RDONLY && tyraPs2InstallRedirect(t, h))
      return g_orig.open(info, h.c_str(), flags, mode);
#endif
    return g_orig.open(info, t.c_str(), flags, mode);
  }
  return g_orig.open(info, path, flags, mode);
}

int hookedStat(const char* path, struct stat* buf) {
  if (path && isCdrom(path)) {
    std::string prefix, key;
    split(path, prefix, key);
    int slot;
    uint32_t off, size;
    if (findPacked(key, &slot, &off, &size)) {
      std::memset(buf, 0, sizeof(*buf));
      buf->st_mode = S_IFREG | 0444;
      buf->st_size = size;
      return 0;
    }
  }
  std::string t;
  if (translate(path, t)) {
#if TYRA_HDD_INSTALL
    std::string h;
    if (tyraPs2InstallRedirect(t, h)) return g_orig.stat(h.c_str(), buf);
#endif
    return g_orig.stat(t.c_str(), buf);
  }
  return g_orig.stat(path, buf);
}

// The reader: one thread for all packs. It finds the pack's sectors with
// sceCdSearchFile and pulls them with sceCdRead - one drive command per
// 512 KB, DMA'd straight into the buffer. (fread through cdfs was ~17 KB/s
// from this thread in PCSX2 with real disc timing: the file layer splits
// reads into small IOP round trips.) It waits with sceCdSync(1) + sleep, so
// at priority 0x7 it never spins over the game (main thread: 0x40).
void packThread(void*) {
  constexpr u32 kChunkSectors = 256;  // 512 KB per drive command
  while (true) {
    int s = 0;
    for (; s < kMaxPacks; ++s)
      if (g_packs[s].state == kPackQueued) break;
    if (s == kMaxPacks) {
      Threading::sleep(4);
      continue;
    }
    PackSlot& p = g_packs[s];
    p.state = kPackReading;
    uint64_t elapsed = 0;  // cycles, summed per step (Count wraps at 14.6 s)
    u32 t0 = Platform::cycles();
    auto lap = [&]() {
      const u32 t1 = Platform::cycles();
      elapsed += (u32)(t1 - t0);
      t0 = t1;
    };
    bool ok = false;
    // "cdrom0:\_05\F0214.BIN;1" -> "\_05\F0214.BIN;1"
    const size_t colon = p.discFile.find(':');
    const std::string name =
        colon == std::string::npos ? p.discFile : p.discFile.substr(colon + 1);
    sceCdlFILE file;
    std::memset(&file, 0, sizeof(file));
    int found = 0;
    for (int tries = 0; tries < 3 && !found; ++tries)
      found = ::sceCdSearchFile(&file, name.c_str());
    lap();
    if (found && file.size > 0) {
      const u32 sectors = (file.size + 2047u) / 2048u;
      p.data = (unsigned char*)memalign(64, (size_t)sectors * 2048u);
      if (p.data) {
        p.size = file.size;
        sceCdRMode mode;
        mode.trycount = 0;
        mode.spindlctrl = SCECdSpinNom;
        mode.datapattern = SCECdSecS2048;
        mode.pad = 0;
        // no dirty cache line may later land on top of the DMA'd data
        SyncDCache(p.data, p.data + sectors * 2048u);
        u32 done = 0;
        int errors = 0;
        while (done < sectors && errors < 50) {
          const u32 n = sectors - done < kChunkSectors ? sectors - done
                                                         : kChunkSectors;
          // 0 = the drive is busy (a cdfs read from another thread): retry
          if (!::sceCdRead(file.lsn + done, n, p.data + done * 2048u, &mode)) {
            ++errors;
            Threading::sleep(2);
            continue;
          }
          while (::sceCdSync(1)) Threading::sleep(1);
          if (::sceCdGetError() != SCECdErNO) {
            ++errors;
            continue;
          }
          done += n;
        }
        ok = done == sectors;
      }
    }
    lap();
    std::printf("TyraX room pack: %s %u KB in %u ms%s\n", p.discFile.c_str(),
                (unsigned)(p.size >> 10), (unsigned)(elapsed / 294912u),
                ok ? "" : " - FAILED, loading file by file");
    if (!ok) {
      std::free(p.data);
      p.data = nullptr;
    }
    if (p.releaseWanted) {
      freePack(p);  // released while still on the disc
      continue;
    }
    p.state = ok ? kPackRead : kPackFailed;
  }
}

int g_packThreadId = -1;
bool startPackThread() {
  if (g_packThreadId >= 0) return true;
  static unsigned char stack[16 * 1024] __attribute__((aligned(16)));
  ee_thread_t th;
  std::memset(&th, 0, sizeof(th));
  th.gp_reg = &_gp;
  th.func = reinterpret_cast<void*>(packThread);
  th.stack = stack;
  th.stack_size = sizeof(stack);
  th.initial_priority = 0x7;
  g_packThreadId = CreateThread(&th);
  if (g_packThreadId < 0) return false;
  StartThread(g_packThreadId, nullptr);
  return true;
}
#endif

}  // namespace

#if TYRA_HDD_INSTALL
void discMapForEach(void (*fn)(const char* key, const char* disc, void* u),
                    void* u) {
  loadMap();
  const char* blob = g_blob.c_str();
  for (const auto& e : g_entries) fn(blob + e.first, blob + e.second, u);
}
#endif

bool FileUtils::installDiscMap() {
#if TYRA_DISC_MAP_HOOK
  _libcglue_fdman_path_ops_t* cur = _libcglue_fdman_path_ops;
  if (cur == nullptr || cur->open == nullptr) return false;
  if (cur == &g_hooked) return true;
  // First install, or someone (fileXioInit) replaced the table since. A
  // table whose open is already ours is a copy of g_hooked - wrapping it
  // again would make hookedOpen call itself.
  if (cur->open == hookedOpen) {
    _libcglue_fdman_path_ops = &g_hooked;
    return g_hookActive = true;
  }
  g_orig = *cur;
  g_hooked = *cur;
  g_hooked.open = hookedOpen;
  g_memOps.read = memRead;
  g_memOps.lseek = memSeek;
  g_memOps.lseek64 = memSeek64;
  g_memOps.close = memClose;
  g_memOps.getfilename = memName;
  g_memOps.getfd = memGetFd;
  if (g_orig.stat) g_hooked.stat = hookedStat;
  _libcglue_fdman_path_ops = &g_hooked;
  return g_hookActive = true;
#else
  return false;
#endif
}

void FileUtils::prepareDiscMap() {
  if (getCwd().rfind("cdrom", 0) != 0) return;  // host:, mass:, ps2link
  installDiscMap();
  loadMap();
#if TYRA_DISC_MAP_HOOK
  // Bind libcdvd's RPC now, at boot: the room-pack reader needs it, and
  // binding it later from that (high priority) thread spins for ~100 ms
  // over a gameplay frame.
  ::sceCdInit(SCECdINoD);
#if TYRA_HDD_INSTALL
  tyraPs2InstallBoot();  // may bring fileXio's path ops: hook them again
  installDiscMap();
#endif
#endif
}

std::string FileUtils::discPath(const std::string& path) {
  std::string t;
  return translate(path.c_str(), t) ? t : path;
}


int FileUtils::discPackOpen(const std::string& binRelPath) {
#if TYRA_DISC_MAP_HOOK
  if (!g_hookActive || getCwd().rfind("cdrom", 0) != 0) return -1;
#if TYRA_HDD_INSTALL
  // Installed: every file is one quick hard-disk open; no pack needed.
  if (Install::state() == Install::State::Installed) return -1;
#endif
  std::string disc;
  if (!translate(fromCwd(binRelPath).c_str(), disc)) return -1;
  // Only packs the map lists: a disc without them falls back to plain opens.
  {
    std::string prefix, key;
    split(fromCwd(binRelPath).c_str(), prefix, key);
    if (!lookup(key)) return -1;
  }
  if (!startPackThread()) return -1;
  for (int s = 0; s < kMaxPacks; ++s) {
    if (g_packs[s].state != kPackFree) continue;
    g_packs[s].discFile = disc;
    g_packs[s].releaseWanted = false;
    g_packs[s].openFds = 0;
    g_packs[s].state = kPackQueued;  // last: the reader polls this
    return s;
  }
#else
  (void)binRelPath;
#endif
  return -1;
}

int FileUtils::discPackPoll(int id) {
  if (id < 0 || id >= kMaxPacks) return -1;
  PackSlot& p = g_packs[id];
  if (p.state == kPackRead) {
    if (parsePack(p)) {
      p.state = kPackReady;
    } else {
      std::printf("TyraX room pack: bad index in %s\n", p.discFile.c_str());
      std::free(p.data);
      p.data = nullptr;
      p.files.clear();
      p.state = kPackFailed;
    }
  }
  if (p.state == kPackReady) return 1;
  if (p.state == kPackFailed) return -1;
  return 0;
}

void FileUtils::discPackRelease(int id) {
  if (id < 0 || id >= kMaxPacks) return;
  PackSlot& p = g_packs[id];
  if (p.state == kPackFree) return;
  if (p.state == kPackQueued) {  // the reader has not picked it up yet
    p.state = kPackFree;
    return;
  }
  if (p.state == kPackReading) {  // the reader frees it when it finishes
    p.releaseWanted = true;
    return;
  }
  if (p.state == kPackRead || p.state == kPackFailed) {
    freePack(p);
    return;
  }
  // kPackReady: stop serving new opens now; free once the last one closes.
  p.state = kPackFailed;  // findPacked skips it
  p.releaseWanted = true;
  if (p.openFds <= 0) freePack(p);
}

}  // namespace Tyra
