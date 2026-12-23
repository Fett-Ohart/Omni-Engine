/*
# TyraX PS3 target - a game on a disc and the hard drive (docs/hdd-install.md):
# the copy a player can ask for, and what the game writes, since a disc can't
# be written. Licensed under Apache License 2.0
#
#   /dev_hdd0/game/<title id>INSTALL/USRDIR/   the copy
#   /dev_hdd0/game/<title id>SAVES/USRDIR/     what the game has written
#
# Both are "game data" to the console: they have a PARAM.SFO and show up in its
# Game Data Utility, where the player can delete them. Only the console itself
# may make or delete such a folder (sysGame...); what is inside is ours. A program that doesn't
# run from a disc has none of this: its files are beside it already.
*/
#include <sys/dirent.h>
#include <sys/stat.h>
#include <sys/systime.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <ppu-lv2.h>
#include <sysmodule/sysmodule.h>
#include <sysutil/game.h>

#include "platform/install.hpp"

namespace {

using Tyra::Install::State;

const char kDisc[] = "/dev_bdvd/PS3_GAME/", kUser[] = "/dev_bdvd/PS3_GAME/USRDIR/";
const char kPlain[] = "disc:";  // tyraPs3Elsewhere(): on the disc itself, whatever is elsewhere
constexpr size_t kUserLong = sizeof(kUser) - 1;
constexpr unsigned long long kSpare = 4ULL * 1024 * 1024;  // for folders and half-used blocks

struct File {
  std::string name;  // from USRDIR on
  unsigned long long size;
};
std::vector<File> files;
std::vector<std::string> folders;
unsigned long long bytes = 0;
bool listed = false;
std::mutex listing;

std::string copyRoot, saveRoot;  // with a slash at the end; empty: not on a disc
std::atomic<int> now{static_cast<int>(State::Unsupported)};
std::atomic<unsigned long long> copied{0};
std::atomic<bool> written{false};  // there are files in saveRoot
bool told = false;

State get() { return static_cast<State>(now.load()); }
void set(State s) { now.store(static_cast<int>(s)); }

bool sizeOf(const std::string& path, unsigned long long* size) {
  struct stat s;
  if (stat(path.c_str(), &s) || S_ISDIR(s.st_mode)) return false;
  *size = static_cast<unsigned long long>(s.st_size);
  return true;
}
bool isThere(const std::string& path) {
  struct stat s;
  return stat(path.c_str(), &s) == 0;
}

std::vector<char> whole(const std::string& path) {
  std::vector<char> to;
  if (FILE* f = std::fopen(path.c_str(), "rb")) {
    char some[1024];
    for (size_t n; (n = std::fread(some, 1, sizeof(some), f)) > 0;) to.insert(to.end(), some, some + n);
    std::fclose(f);
  }
  return to;
}
bool keep(const std::string& path, const void* from, size_t size) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool fine = std::fwrite(from, 1, size, f) == size;
  return std::fclose(f) == 0 && fine;
}

// One text of a PARAM.SFO: a table of names and values, the low byte first.
char* entry(std::vector<char>& sfo, const char* name) {
  const auto number = [&](size_t at, int wide) {
    size_t v = 0;
    for (int k = wide; k-- > 0;) v = v << 8 | (at + static_cast<size_t>(k) < sfo.size() ? static_cast<unsigned char>(sfo[at + static_cast<size_t>(k)]) : 0);
    return v;
  };
  if (sfo.size() < 20 || std::memcmp(sfo.data(), "\0PSF", 4)) return nullptr;
  const size_t names = number(8, 4), values = number(12, 4), many = number(16, 4);
  for (size_t k = 0; k < many && 20 + k * 16 + 16 <= sfo.size(); k++) {
    const size_t at = names + number(20 + k * 16, 2), value = values + number(20 + k * 16 + 12, 4);
    if (at + std::strlen(name) < sfo.size() && value + 2 < sfo.size() && !std::strncmp(&sfo[at], name, sfo.size() - at)) return &sfo[value];
  }
  return nullptr;
}

void makeFolders(const std::string& path) {  // all of them up to its last slash
  for (size_t at = std::strlen("/dev_hdd0/game/"); (at = path.find('/', at)) != std::string::npos; at++) mkdir(path.substr(0, at).c_str(), 0777);
}
std::string nameOf(const std::string& root) {  // of the folder that holds USRDIR
  const size_t from = std::strlen("/dev_hdd0/game/");
  return root.substr(from, root.size() - from - std::strlen("/USRDIR/"));
}
// One at a time.
std::mutex asking;
void loadCalls() {
  // An emulator without the console's own files says no here and answers the calls all the same.
  static const s32 loaded = sysModuleLoad(SYSMODULE_SYSUTIL_GAME);
  (void)loaded;
}
// What the console shows of the folder: the game's own title and picture.
void makeGameData(const std::string& root) {
  const std::string above = root.substr(0, root.size() - std::strlen("USRDIR/"));
  if (isThere(above + "PARAM.SFO")) return;
  std::vector<char> sfo = whole(std::string(kDisc) + "PARAM.SFO");
  {
    const std::lock_guard<std::mutex> one(asking);
    constexpr u32 kGameData = 3;
    char info[128] = "", inside[128] = "";
    sysGameContentSize size;
    sysGameSetInitParams is;
    std::memset(&is, 0, sizeof(is));
    const auto say = [&sfo](char* to, const char* name, size_t room) {
      if (const char* from = entry(sfo, name)) std::strncat(to, from, room - 1);
    };
    say(is.title, "TITLE", sizeof(is.title)), say(is.titleId, "TITLE_ID", sizeof(is.titleId)), say(is.version, "VERSION", sizeof(is.version));
    loadCalls();
    s32 told = sysGameDataCheck(kGameData, nameOf(root).c_str(), &size);
    if (told > 0) told = sysGameCreateGameData(&is, info, inside);  // above 0: there is none yet
    if (told >= 0) told = sysGameContentPermit(info, inside);
    if (told < 0) std::printf("TyraX PS3: the console made no folder %s (%08x)\n", nameOf(root).c_str(), static_cast<unsigned>(told));
  }
  makeFolders(root);
  if (!isThere(above + "PARAM.SFO") && !sfo.empty()) {
    if (char* kind = entry(sfo, "CATEGORY")) std::memcpy(kind, "GD", 2);
    keep(above + "PARAM.SFO", sfo.data(), sfo.size());
  }
  const std::vector<char> icon = whole(std::string(kDisc) + "ICON0.PNG");
  if (!icon.empty()) keep(above + "ICON0.PNG", icon.data(), icon.size());
}

void deleteAll(const std::string& folder) {  // with a slash at the end
  std::vector<std::string> inside;
  if (DIR* d = opendir(folder.c_str())) {
    while (const dirent* e = readdir(d))
      if (std::strcmp(e->d_name, ".") && std::strcmp(e->d_name, "..")) inside.push_back(folder + e->d_name);
    closedir(d);
  }
  for (const std::string& path : inside) {
    struct stat s;
    if (stat(path.c_str(), &s) == 0 && S_ISDIR(s.st_mode)) deleteAll(path + "/");
    else unlink(path.c_str());
  }
  rmdir(folder.substr(0, folder.size() - 1).c_str());
}

void deleteGameData(const std::string& root) {
  const std::string above = root.substr(0, root.size() - std::strlen("USRDIR/"));
  if (!isThere(above.substr(0, above.size() - 1))) return;
  {
    const std::lock_guard<std::mutex> one(asking);
    loadCalls();
    if (sysGameDeleteGameData(nameOf(root).c_str()) >= 0) return;
  }
  deleteAll(above);
}

void list(const std::string& inside) {
  std::vector<std::string> names;
  if (DIR* d = opendir((kPlain + inside).c_str())) {
    while (const dirent* e = readdir(d))
      if (std::strcmp(e->d_name, ".") && std::strcmp(e->d_name, "..")) names.push_back(inside + e->d_name);
    closedir(d);
  }
  for (const std::string& name : names) {
    unsigned long long size = 0;
    if (sizeOf(kPlain + name, &size)) {
      if (name == "EBOOT.BIN") continue;  // starts from the disc
      files.push_back({name, size}), bytes += size;
    } else {
      folders.push_back(name), list(name + "/");
    }
  }
}
void listDisc() {
  const std::lock_guard<std::mutex> one(listing);
  if (!listed) list(""), listed = true;
}

std::string marker() { return copyRoot + "tyrax-install.txt"; }
// Which build of the game this is, and all that belongs to it.
std::string markerText() {
  struct stat s;
  if (stat((std::string(kUser) + "EBOOT.BIN").c_str(), &s)) s.st_size = 0, s.st_mtime = 0;
  char words[128];
  std::snprintf(words, sizeof(words), "build %llu %llu files %u bytes %llu\n", static_cast<unsigned long long>(s.st_size), static_cast<unsigned long long>(s.st_mtime),
                static_cast<unsigned>(files.size()), bytes);
  return words;
}

bool copyFile(const File& f, std::vector<char>& room) {
  FILE* in = std::fopen((kPlain + f.name).c_str(), "rb");
  if (!in) return false;
  FILE* out = std::fopen((copyRoot + f.name).c_str(), "wb");
  unsigned long long done = 0;
  bool fine = out != nullptr;
  std::setvbuf(in, nullptr, _IONBF, 0);
  if (out) std::setvbuf(out, nullptr, _IONBF, 0);
  while (fine) {
    const size_t n = std::fread(room.data(), 1, room.size(), in);
    if (!n) break;
    fine = std::fwrite(room.data(), 1, n, out) == n;
    done += n, copied += n;
    usleep(1000);  // the game's own reads get their turn
  }
  std::fclose(in);
  if (out) fine = std::fclose(out) == 0 && fine;
  return fine && done == f.size;
}
void copyAll() {
  std::vector<char> room(256 * 1024);
  for (const std::string& f : folders) makeFolders(copyRoot + f + "/");
  for (const File& f : files)
    if (!copyFile(f, room)) {
      std::printf("TyraX PS3: the install stopped at %s\n", f.name.c_str());
      return set(State::Failed);
    }
  const std::string text = markerText();
  if (!keep(marker(), text.data(), text.size())) return set(State::Failed);
  std::printf("TyraX PS3: installed %u files, %llu KB, to %s\n", static_cast<unsigned>(files.size()), bytes / 1024, copyRoot.c_str());
  set(State::Installed);
}

void test() {
  using namespace Tyra::Install;
  sleep(3);
  std::printf("INSTALL test: state %d, needs %llu KB, free %llu MB\n", static_cast<int>(state()), bytesNeeded() / 1024, bytesFree() >> 20);
  if (state() != State::Installed) {
    if (!start()) return void(std::printf("INSTALL test: start refused, state %d\n", static_cast<int>(state())));
    while (state() == State::Copying) usleep(100000);
  }
  std::printf("INSTALL test: done, state %d, progress %d%%\n", static_cast<int>(state()), static_cast<int>(progress() * 100));
  int times = 0;
  if (FILE* f = std::fopen("install-test/times.txt", "r")) times = std::fscanf(f, "%d", &times) == 1 ? times : -1, std::fclose(f);
  if (FILE* f = std::fopen("install-test/times.txt", "w")) std::fprintf(f, "%d\n", times + 1), std::fclose(f);
  else std::printf("INSTALL test: writing FAILED\n");
  std::printf("INSTALL test: written %d times before\n", times);
}

}  // namespace

extern "C" {

/** Where a file of the program's really is; called for every open
 * (ps3_early.c). `to` has room for 1024 letters. */
const char* tyraPs3Elsewhere(const char* path, int writes, char* to) {
  if (!std::strncmp(path, kPlain, sizeof(kPlain) - 1)) return std::strcat(std::strcpy(to, kUser), path + sizeof(kPlain) - 1);
  if (saveRoot.empty() || std::strncmp(path, kUser, kUserLong)) return path;
  const char* name = path + kUserLong;
  if (saveRoot.size() + std::strlen(name) >= 1024 || copyRoot.size() + std::strlen(name) >= 1024) return path;
  std::strcat(std::strcpy(to, saveRoot.c_str()), name);
  if (writes) {
    if (!written.exchange(true)) makeGameData(saveRoot);
    makeFolders(to);
    return to;
  }
  if (written && isThere(to)) return to;
  if (get() != State::Installed) return path;
  std::strcat(std::strcpy(to, copyRoot.c_str()), name);
  if (!told) told = true, std::printf("TyraX PS3: first read from the copy: %s\n", to);
  return to;
}

/** Once, before the game's main. */
void tyraPs3InstallBegin(const char* folder) {
  if (std::strcmp(folder, kUser)) return;
  std::vector<char> sfo = whole(std::string(kDisc) + "PARAM.SFO");
  const char* id = entry(sfo, "TITLE_ID");
  if (!id || !*id) return;
  const std::string game = "/dev_hdd0/game/" + std::string(id, strnlen(id, 9));
  const std::string saves = game + "SAVES/USRDIR/";
  copyRoot = game + "INSTALL/USRDIR/";
  written = isThere(saves.substr(0, saves.size() - 1));
  set(State::None);
  // No marker, no copy: the disc needn't be walked.
  const std::vector<char> is = whole(marker());
  if (!is.empty()) {
    listDisc();
    if (markerText() == std::string(is.begin(), is.end())) set(State::Installed);
  }
  saveRoot = saves;  // from here on every open asks
  std::printf("TyraX PS3: on a disc, %s\n", get() == State::Installed ? "reading from the copy on the hard drive" : "no copy on the hard drive");
}
void tyraPs3InstallTest() {
  if (std::getenv("TYRA_PS3_INSTALL_TEST")) std::thread(test).detach();
}

}  // extern "C"

namespace Tyra {
namespace Install {

State state() { return get(); }

unsigned long long bytesNeeded() {
  if (get() == State::Unsupported) return 0;
  listDisc();
  return bytes;
}
unsigned long long bytesFree() {
  if (get() == State::Unsupported) return 0;
  u64 all = 0, left = 0;
  lv2syscall3(840, reinterpret_cast<u64>("/dev_hdd0"), reinterpret_cast<u64>(&all), reinterpret_cast<u64>(&left));  // sys_fs_disk_free
  return left;
}

bool start() {
  const State s = get();
  if (s == State::Unsupported || s == State::Copying || s == State::Installed) return false;
  listDisc();
  // An older or broken copy goes first; its space counts as free.
  deleteGameData(copyRoot);
  if (bytesFree() < bytes + kSpare) {
    set(State::NoSpace);
    return false;
  }
  copied = 0;
  set(State::Copying);
  makeGameData(copyRoot);
  std::thread(copyAll).detach();
  return true;
}

float progress() {
  if (get() == State::Installed) return 1.0F;
  return bytes ? static_cast<float>(static_cast<double>(copied.load()) / static_cast<double>(bytes)) : 0.0F;
}

void remove() {
  if (get() == State::Copying || get() == State::Unsupported) return;
  set(State::None);  // reads go back to the disc before anything is deleted
  deleteGameData(copyRoot);
}

}  // namespace Install
}  // namespace Tyra
