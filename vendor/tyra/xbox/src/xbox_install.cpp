/*
# TyraX Omni - Xbox hard-drive install (engine/inc/platform/install.hpp,
# docs/hdd-install.md).
# Licensed under Apache License 2.0
*/

// Copies the disc (D:\) to E:\TDATA\54595258\<game title>\ and, once the copy
// is complete, sends every read-only open of a D:\ path there instead
// (xbox_open.cpp and xbox_system.cpp ask tyraXboxInstallRedirect). The copy
// counts as complete only when its marker file exists and names this build
// (the XBE's time stamp) and the disc's file count and size; the marker is
// written after the last file, so a copy cut short by a power-off is ignored.

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "platform/install.hpp"

namespace {

using Tyra::Install::State;

struct DiscFile {
  std::string rel;  // below D:\, with backslashes
  unsigned long long size;
};

std::once_flag once;
std::mutex listLock;
std::atomic<int> gState{static_cast<int>(State::None)};
std::atomic<unsigned long long> copied{0};
std::vector<DiscFile> discFiles;
std::vector<std::string> discDirs;
unsigned long long discBytes = 0;
bool listed = false;
std::string root;  // E:\TDATA\54595258\<title>\  (trailing backslash)

State get() { return static_cast<State>(gState.load()); }
void set(State s) { gState.store(static_cast<int>(s)); }

unsigned long buildId() { return CURRENT_XBE_HEADER->TimeDateStamp; }

std::string titleFolder() {
  std::string name;
  const WCHAR* t = CURRENT_XBE_HEADER->CertificateHeader->TitleName;
  for (int i = 0; i < 40 && t[i]; i++) {
    const WCHAR c = t[i];
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9');
    name += ok ? static_cast<char>(c) : '_';
  }
  if (name.empty()) name = "game";
  if (name.size() > 32) name.resize(32);  // FATX names stop at 42
  return name;
}

void listDir(const std::string& rel) {
  WIN32_FIND_DATAA fd;
  HANDLE h = FindFirstFileA(("D:\\" + rel + "*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    if (!std::strcmp(fd.cFileName, ".") || !std::strcmp(fd.cFileName, ".."))
      continue;
    const std::string r = rel + fd.cFileName;
    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      discDirs.push_back(r);
      listDir(r + "\\");
    } else {
      const unsigned long long size =
          (static_cast<unsigned long long>(fd.nFileSizeHigh) << 32) |
          fd.nFileSizeLow;
      discFiles.push_back({r, size});
      discBytes += size;
    }
  } while (FindNextFileA(h, &fd));
  FindClose(h);
}

void listDisc() {
  std::lock_guard<std::mutex> g(listLock);
  if (listed) return;
  listDir("");
  listed = true;
}

std::string markerPath() { return root + "tyrax-install.txt"; }

std::string markerText() {
  char buf[96];
  std::snprintf(buf, sizeof(buf), "build %lu files %u bytes %llu\n", buildId(),
                static_cast<unsigned>(discFiles.size()), discBytes);
  return buf;
}

bool markerMatches() {
  HANDLE h = CreateFileA(markerPath().c_str(), GENERIC_READ, FILE_SHARE_READ,
                         nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  char buf[96] = {};
  DWORD got = 0;
  ReadFile(h, buf, sizeof(buf) - 1, &got, nullptr);
  CloseHandle(h);
  listDisc();
  return markerText() == buf;
}

void init() {
  std::call_once(once, [] {
    root = std::string("E:\\TDATA\\54595258\\") + titleFolder() + "\\";
    // The cheap test first: no marker means no install, and no disc walk.
    if (GetFileAttributesA(markerPath().c_str()) == INVALID_FILE_ATTRIBUTES)
      return;
    if (markerMatches()) set(State::Installed);
  });
}

void makeDirs(const std::string& path) {  // path ends with a backslash
  for (size_t i = 3; i < path.size(); i++)
    if (path[i] == '\\') CreateDirectoryA(path.substr(0, i).c_str(), nullptr);
}

void deleteTree(const std::string& dir) {  // dir ends with a backslash
  WIN32_FIND_DATAA fd;
  HANDLE h = FindFirstFileA((dir + "*").c_str(), &fd);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      if (!std::strcmp(fd.cFileName, ".") || !std::strcmp(fd.cFileName, ".."))
        continue;
      const std::string p = dir + fd.cFileName;
      if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        deleteTree(p + "\\");
      else
        DeleteFileA(p.c_str());
    } while (FindNextFileA(h, &fd));
    FindClose(h);
  }
  RemoveDirectoryA(dir.substr(0, dir.size() - 1).c_str());
}

bool copyFile(const DiscFile& f, std::vector<char>& buf) {
  HANDLE in = CreateFileA(("D:\\" + f.rel).c_str(), GENERIC_READ,
                          FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                          FILE_ATTRIBUTE_NORMAL, nullptr);
  if (in == INVALID_HANDLE_VALUE) return false;
  HANDLE out = CreateFileA((root + f.rel).c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (out == INVALID_HANDLE_VALUE) {
    CloseHandle(in);
    return false;
  }
  unsigned long long done = 0;
  bool ok = true;
  for (;;) {
    DWORD got = 0;
    if (!ReadFile(in, buf.data(), static_cast<DWORD>(buf.size()), &got,
                  nullptr)) {
      ok = false;
      break;
    }
    if (got == 0) break;
    DWORD put = 0;
    if (!WriteFile(out, buf.data(), got, &put, nullptr) || put != got) {
      ok = false;
      break;
    }
    done += got;
    copied += got;
  }
  CloseHandle(in);
  CloseHandle(out);
  return ok && done == f.size;
}

void copyAll() {
  std::vector<char> buf(256 * 1024);
  for (const auto& d : discDirs) makeDirs(root + d + "\\");
  for (const auto& f : discFiles) {
    if (!copyFile(f, buf)) {
      printf("TyraX Xbox: install failed at %s\n", f.rel.c_str());
      set(State::Failed);
      return;
    }
  }
  const std::string text = markerText();
  HANDLE h = CreateFileA(markerPath().c_str(), GENERIC_WRITE, 0, nullptr,
                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  DWORD put = 0;
  const bool ok = h != INVALID_HANDLE_VALUE &&
                  WriteFile(h, text.data(), static_cast<DWORD>(text.size()),
                            &put, nullptr) &&
                  put == text.size();
  if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
  if (!ok) {
    set(State::Failed);
    return;
  }
  printf("TyraX Xbox: installed %u files, %llu KB, to %s\n",
         static_cast<unsigned>(discFiles.size()), discBytes / 1024,
         root.c_str());
  set(State::Installed);
}

}  // namespace

// For the open layers: a read of a D:\ file goes to the installed copy.
bool tyraXboxInstallRedirect(const std::string& winPath, std::string& out) {
  init();
  if (get() != State::Installed || winPath.size() < 3) return false;
  if ((winPath[0] != 'D' && winPath[0] != 'd') || winPath[1] != ':' ||
      winPath[2] != '\\')
    return false;
  out = root + winPath.substr(3);
  return true;
}

namespace Tyra {
namespace Install {

State state() {
  init();
  return get();
}

unsigned long long bytesNeeded() {
  init();
  listDisc();
  return discBytes;
}

unsigned long long bytesFree() {
  ULARGE_INTEGER avail = {}, total = {}, free = {};
  if (!GetDiskFreeSpaceExA("E:\\", &avail, &total, &free)) return 0;
  return avail.QuadPart;
}

bool start() {
  init();
  const State s = get();
  if (s == State::Copying || s == State::Installed) return false;
  listDisc();
  // An older or broken copy goes first; its space counts as free.
  deleteTree(root);
  const unsigned long long margin = 4ULL * 1024 * 1024;  // FATX clusters
  if (bytesFree() < discBytes + margin) {
    set(State::NoSpace);
    return false;
  }
  copied = 0;
  set(State::Copying);
  makeDirs(root);
  std::thread(copyAll).detach();
  return true;
}

float progress() {
  init();
  if (get() == State::Installed) return 1.0F;
  if (discBytes == 0) return 0.0F;
  return static_cast<float>(copied.load()) / static_cast<float>(discBytes);
}

void remove() {
  init();
  if (get() == State::Copying) return;
  set(State::None);  // reads go back to the disc before anything is deleted
  deleteTree(root);
}

}  // namespace Install
}  // namespace Tyra

#if defined(TYRA_XBOX_INSTALL_SELFTEST)
// cmake -DTYRA_XBOX_INSTALL_SELFTEST=ON: at start-up, log the state; with no
// copy, install and log the result; with one, prove that reads come from it.
namespace {
struct InstallSelfTest {
  InstallSelfTest() {
    std::thread([] {
      Sleep(3000);  // after E: is mounted and the log is open
      using namespace Tyra::Install;
      printf("INSTALL selftest: state %d, needs %llu KB, free %llu MB\n",
             static_cast<int>(state()), bytesNeeded() / 1024,
             bytesFree() / (1024 * 1024));
      if (state() == State::Installed) {
        std::string to;
        tyraXboxInstallRedirect("D:\\default.xbe", to);
        FILE* f = std::fopen("D:/default.xbe", "rb");
        printf("INSTALL selftest: reads go to %s (fopen %s)\n", to.c_str(),
               f ? "ok" : "FAILED");
        if (f) std::fclose(f);
        return;
      }
      if (!start()) {
        printf("INSTALL selftest: start refused, state %d\n",
               static_cast<int>(state()));
        return;
      }
      while (state() == State::Copying) Sleep(250);
      printf("INSTALL selftest: done, state %d, progress %d%%\n",
             static_cast<int>(state()), static_cast<int>(progress() * 100));
    }).detach();
  }
} installSelfTest;
}  // namespace
#endif
