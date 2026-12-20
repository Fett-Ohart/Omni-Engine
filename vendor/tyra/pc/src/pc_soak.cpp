/*
# TyraX Omni PC target - soak runs (docs/soak-runs.md).
# Licensed under Apache License 2.0
#
# TYRAX_SOAK=<seed> (or "random") turns a PC game into an unattended soak
# run before main() starts:
#   - everything the game prints (TYRA_LOG, so the PROFILE line too) also
#     goes to the soak log, TYRAX_SOAK_LOG or ./soak.log;
#   - once a minute: "SOAK min N mem X worst Y frames F";
#   - a crash writes "SOAK CRASH ..." and a backtrace there;
#   - a watchdog writes "SOAK HANG ..." when no frame ends for 5 s
#     (TYRAX_SOAK_HANG=<seconds> to change), "SOAK RESUMED ..." after;
#   - TYRAX_SOAK_SELFTEST=hang|crash checks those two lines on purpose.
# Memory is reported as the PS2 would count it: see memUsedMB below.
#
# Not compiled into the Xbox build (vendor/tyra/xbox/CMakeLists.txt).
*/

#include "platform/soak.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <string>
#include <thread>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#include <psapi.h>
#define soak_write _write
#define soak_dup _dup
#define soak_dup2 _dup2
#define soak_read _read
#else
#include <dirent.h>
#include <execinfo.h>
#include <fcntl.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <malloc/malloc.h>
#else
#include <malloc.h>
#endif
#define soak_write write
#define soak_dup dup
#define soak_dup2 dup2
#define soak_read read
#endif

#include "pc_internal.hpp"

namespace Tyra {
namespace Soak {

namespace {

using Clock = std::chrono::steady_clock;

bool on = false;
unsigned int runSeed = 0;
int logFd = -1;       // the soak log
int consoleFd = -1;   // the original stdout, where the tee copies to
std::atomic<long long> lastTickMs{0};
std::atomic<unsigned long> frames{0};
std::atomic<bool> crashed{false};
double hangSeconds = 5.0;
size_t heapAtStart = 0;  // before main()
size_t heapGlBegin = 0;  // around glfwInit + the GL context: driver memory
size_t heapGl = 0;
float ps2ImageMB = 0.0F;

long long nowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             Clock::now().time_since_epoch())
      .count();
}

// Signal-safe: one write per call, no allocation.
void rawLine(const char* s) {
  const size_t n = std::strlen(s);
  if (logFd >= 0) (void)!soak_write(logFd, s, static_cast<unsigned>(n));
  if (consoleFd >= 0) (void)!soak_write(consoleFd, s, static_cast<unsigned>(n));
}

// ---- memory, the PS2's way -------------------------------------------------
// The PS2's MEM figure is 32 MB minus Info::getFreeRAMBytes: the kernel's
// first MB, the ELF image (code, data, bss), the heap in use and the 128 KB
// stack. The PC counts the same parts: the PS2 ELF's own image size (read
// from the .elf the PC game runs next to), plus what the heap grew by since
// before main(), minus what opening the window and the OpenGL context took
// (GLFW's and the driver's own memory, soakMarkGl*), plus the stack.

size_t heapInUse() {
#if defined(_WIN32)
  PROCESS_MEMORY_COUNTERS_EX pmc{};
  GetProcessMemoryInfo(GetCurrentProcess(),
                       reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc));
  return static_cast<size_t>(pmc.PrivateUsage);
#elif defined(__APPLE__)
  malloc_statistics_t st{};
  malloc_zone_statistics(nullptr, &st);
  return st.size_in_use;
#elif defined(__GLIBC__) && (__GLIBC__ > 2 || __GLIBC_MINOR__ >= 33)
  const struct mallinfo2 mi = mallinfo2();
  return mi.uordblks + mi.hblkhd;
#else
  const struct mallinfo mi = mallinfo();
  return static_cast<size_t>(static_cast<unsigned>(mi.uordblks)) +
         static_cast<size_t>(static_cast<unsigned>(mi.hblkhd));
#endif
}

// The highest address the PS2 ELF loads to (its PT_LOAD segments in EE main
// RAM), which on the PS2 is where the heap starts: kernel + image.
float readPs2ImageMB() {
  std::string path;
  if (const char* e = std::getenv("TYRAX_PS2_ELF")) path = e;
#ifndef _WIN32
  if (path.empty()) {
    if (DIR* d = opendir(".")) {
      while (dirent* ent = readdir(d)) {
        const std::string n = ent->d_name;
        if (n.size() > 4 && n.compare(n.size() - 4, 4, ".elf") == 0) {
          path = n;
          break;
        }
      }
      closedir(d);
    }
  }
#endif
  if (path.empty()) return 0.0F;
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return 0.0F;
  unsigned char h[52];
  unsigned long top = 0;
  if (std::fread(h, 1, sizeof(h), f) == sizeof(h) && h[0] == 0x7F && h[1] == 'E' &&
      h[4] == 1 /* 32-bit */ && h[5] == 1 /* little-endian */) {
    auto u32 = [](const unsigned char* p) {
      return static_cast<unsigned long>(p[0]) | (static_cast<unsigned long>(p[1]) << 8) |
             (static_cast<unsigned long>(p[2]) << 16) | (static_cast<unsigned long>(p[3]) << 24);
    };
    const unsigned long phoff = u32(h + 28);
    const unsigned phentsize = h[42] | (h[43] << 8);
    const unsigned phnum = h[44] | (h[45] << 8);
    for (unsigned i = 0; i < phnum; i++) {
      unsigned char ph[32];
      if (std::fseek(f, static_cast<long>(phoff + i * phentsize), SEEK_SET) != 0 ||
          std::fread(ph, 1, sizeof(ph), f) != sizeof(ph))
        break;
      const unsigned long type = u32(ph), vaddr = u32(ph + 8), memsz = u32(ph + 20);
      // PT_LOAD in main RAM only (the scratchpad's .spad sits at 0x70000000).
      if (type == 1 && vaddr < 0x02000000UL && vaddr + memsz > top) top = vaddr + memsz;
    }
  }
  std::fclose(f);
  return static_cast<float>(top) / (1024.0F * 1024.0F);
}

// ---- the tee ---------------------------------------------------------------
// stdout and stderr go into a pipe; a thread copies the pipe to the console
// and to the log, so the game's own lines (PROFILE) land in the log in order.

void startTee() {
  int fds[2];
#ifdef _WIN32
  if (_pipe(fds, 4096, _O_BINARY) != 0) return;
#else
  if (pipe(fds) != 0) return;
#endif
  std::fflush(stdout);
  std::fflush(stderr);
  consoleFd = soak_dup(1);
  soak_dup2(fds[1], 1);
  soak_dup2(fds[1], 2);
  setvbuf(stdout, nullptr, _IOLBF, 0);
  setvbuf(stderr, nullptr, _IONBF, 0);
  const int readFd = fds[0];
  std::thread([readFd] {
    char buf[4096];
    for (;;) {
      const int n = static_cast<int>(soak_read(readFd, buf, sizeof(buf)));
      if (n <= 0) break;
      if (consoleFd >= 0) (void)!soak_write(consoleFd, buf, static_cast<unsigned>(n));
      if (logFd >= 0) (void)!soak_write(logFd, buf, static_cast<unsigned>(n));
    }
  }).detach();
}

// ---- crashes ---------------------------------------------------------------

void crashReport(const char* what) {
  if (crashed.exchange(true)) return;
  char line[160];
  std::snprintf(line, sizeof(line), "SOAK CRASH %s frame %lu\n", what,
                frames.load());
  rawLine(line);
#ifndef _WIN32
  void* stack[64];
  const int n = backtrace(stack, 64);
  if (logFd >= 0) backtrace_symbols_fd(stack, n, logFd);
  if (consoleFd >= 0) backtrace_symbols_fd(stack, n, consoleFd);
#else
  void* stack[62];
  const USHORT n = CaptureStackBackTrace(0, 62, stack, nullptr);
  for (USHORT i = 0; i < n; i++) {
    std::snprintf(line, sizeof(line), "  #%u %p\n", i, stack[i]);
    rawLine(line);
  }
#endif
}

#ifdef _WIN32
LONG WINAPI onException(EXCEPTION_POINTERS* ep) {
  char what[48];
  std::snprintf(what, sizeof(what), "exception 0x%08lx",
                ep ? ep->ExceptionRecord->ExceptionCode : 0UL);
  crashReport(what);
  return EXCEPTION_CONTINUE_SEARCH;
}
#else
void onSignal(int sig) {
  const char* name = sig == SIGSEGV   ? "SIGSEGV"
                     : sig == SIGABRT ? "SIGABRT"
                     : sig == SIGFPE  ? "SIGFPE"
                     : sig == SIGILL  ? "SIGILL"
                     : sig == SIGBUS  ? "SIGBUS"
                                      : "signal";
  char what[48];
  std::snprintf(what, sizeof(what), "%s (%d)", name, sig);
  crashReport(what);
  std::signal(sig, SIG_DFL);
  std::raise(sig);
}
#endif

void installCrashHandlers() {
#ifdef _WIN32
  SetUnhandledExceptionFilter(onException);
#else
  for (int sig : {SIGSEGV, SIGABRT, SIGFPE, SIGILL, SIGBUS}) std::signal(sig, onSignal);
#endif
  std::set_terminate([] {
    crashReport("uncaught exception");
    std::abort();
  });
}

// ---- the watchdog ----------------------------------------------------------

void startWatchdog() {
  std::thread([] {
    bool hung = false;
    long long hungAt = 0;
    for (;;) {
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
      const long long last = lastTickMs.load();
      if (last == 0 || crashed.load()) continue;  // not started / already dead
      const long long now = nowMs();
      const double quiet = (now - last) / 1000.0;
      char line[128];
      if (!hung && quiet >= hangSeconds) {
        hung = true;
        hungAt = last;
        std::snprintf(line, sizeof(line),
                      "SOAK HANG frame %lu: no frame for %.1f s\n", frames.load(), quiet);
        rawLine(line);
      } else if (hung && last != hungAt) {
        hung = false;
        std::snprintf(line, sizeof(line), "SOAK RESUMED frame %lu after %.1f s\n",
                      frames.load(), (last - hungAt) / 1000.0);
        rawLine(line);
      }
    }
  }).detach();
}

void begin(unsigned int s, const char* how) {
  on = true;
  runSeed = s;
  const char* path = std::getenv("TYRAX_SOAK_LOG");
  if (!path || !*path) path = "soak.log";
#ifdef _WIN32
  logFd = _open(path, _O_WRONLY | _O_CREAT | _O_APPEND | _O_BINARY, 0644);
#else
  logFd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
#endif
  if (const char* h = std::getenv("TYRAX_SOAK_HANG")) {
    const double v = std::atof(h);
    if (v > 0.0) hangSeconds = v;
  }
  ps2ImageMB = readPs2ImageMB();
  startTee();
  installCrashHandlers();
  startWatchdog();
  char line[160];
  const std::time_t t = std::time(nullptr);
  char when[32];
  std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", std::localtime(&t));
  std::snprintf(line, sizeof(line), "SOAK START seed %u (%s) at %s, PS2 image %.2f MB\n",
                s, how, when, static_cast<double>(ps2ImageMB));
  rawLine(line);
}

// Before main(): the environment starts the run, so a crash in the game's
// own start-up is caught too. Linked in because endFrame calls soakFrame.
struct EnvStart {
  EnvStart() {
    heapAtStart = heapInUse();
    const char* v = std::getenv("TYRAX_SOAK");
    if (!v || !*v) return;
    if (std::strcmp(v, "random") == 0) {
      const unsigned int s = static_cast<unsigned int>(
          std::chrono::system_clock::now().time_since_epoch().count() & 0x7FFFFFFF);
      begin(s, "random");
    } else {
      begin(static_cast<unsigned int>(std::strtoul(v, nullptr, 10)), "TYRAX_SOAK");
    }
  }
} envStart;

}  // namespace

bool active() { return on; }
unsigned int seed() { return runSeed; }

void start(unsigned int s) {
  if (on) return;  // TYRAX_SOAK already started one: the environment wins
  begin(s, "game");
}

void log(const char* line) {
  std::string s = line;
  s += '\n';
  if (on) {
    rawLine(s.c_str());
  } else {
    std::fputs(s.c_str(), stdout);
  }
}

float memUsedMB() {
  const size_t heap = heapInUse();
  const size_t base = heapAtStart + heapGl;
  const size_t grown = heap > base ? heap - base : 0;
  // 0.125 = the PS2 crt0's 128 KB stack at the top of RAM.
  return ps2ImageMB + static_cast<float>(grown) / (1024.0F * 1024.0F) + 0.125F;
}

}  // namespace Soak

namespace Platform {
namespace Pc {

void soakMarkGlBegin() { Soak::heapGlBegin = Soak::heapInUse(); }
void soakMarkGlEnd() {
  const size_t now = Soak::heapInUse();
  Soak::heapGl = now > Soak::heapGlBegin ? now - Soak::heapGlBegin : 0;
}

void soakFrame() {
  using namespace Soak;
  static Clock::time_point minuteStart{}, last{};
  static double worstMs = 0.0;
  static unsigned long minuteFrames = 0, minute = 0;
  const auto now = Clock::now();
  frames.fetch_add(1);
  lastTickMs.store(nowMs());
  if (!on) return;
  // TYRAX_SOAK_SELFTEST=hang|crash: proves the log's HANG / CRASH lines on
  // this machine (frame 120 stalls for twice the hang limit, or faults).
  static const char* selfTest = std::getenv("TYRAX_SOAK_SELFTEST");
  if (selfTest && frames.load() == 120) {
    if (std::strcmp(selfTest, "hang") == 0)
      std::this_thread::sleep_for(std::chrono::duration<double>(hangSeconds * 2.0));
    else if (std::strcmp(selfTest, "crash") == 0)
      std::raise(SIGSEGV);
  }
  if (last.time_since_epoch().count() == 0) {
    minuteStart = last = now;
    return;
  }
  const double ms = std::chrono::duration<double, std::milli>(now - last).count();
  last = now;
  if (ms > worstMs) worstMs = ms;
  minuteFrames++;
  if (now - minuteStart >= std::chrono::seconds(60)) {
    char line[128];
    std::snprintf(line, sizeof(line), "SOAK min %lu mem %.1f worst %.2f frames %lu\n",
                  ++minute, static_cast<double>(memUsedMB()), worstMs, minuteFrames);
    rawLine(line);
    minuteStart = now;
    worstMs = 0.0;
    minuteFrames = 0;
  }
}

}  // namespace Pc
}  // namespace Platform
}  // namespace Tyra
