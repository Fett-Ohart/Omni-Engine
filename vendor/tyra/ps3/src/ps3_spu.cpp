/*
# TyraX PS3 target - work for the SPUs, the main processor's side (ps3_spu.hpp).
# Licensed under Apache License 2.0
*/
#include "ps3_spu.hpp"

#include <lv2/spu.h>
#include <malloc.h>
#include <sys/spu.h>
#include <sys/systime.h>
#include <sys/thread.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../spu/line.h"

#ifdef TYRA_PS3_HAS_SPU
extern "C" const u8 omni_spu_elf[];
#endif

namespace TyraPs3 {
namespace Spu {
namespace {

using namespace OmniSpu;

Line* line = nullptr;
Job* jobs = nullptr;  // [kSlots]
Diary* diaries = nullptr;
int spus = -1;
bool over = false;  // the SPUs have been told to stop: nobody waits for them
Job sheet __attribute__((aligned(128)));
u64 heldFor = 0;  // microseconds in wait()
constexpr double kTicks = 79800000.0;

u32 read(const u32& v) { return __atomic_load_n(&v, __ATOMIC_ACQUIRE); }

template <class T>
T* room(int many) {
  T* const p = static_cast<T*>(memalign(128, sizeof(T) * static_cast<size_t>(many)));
  if (p) std::memset(static_cast<void*>(p), 0, sizeof(T) * static_cast<size_t>(many));
  return p;
}

#ifdef TYRA_PS3_HAS_SPU
// Before the program's memory goes: an SPU that still looks at the line then
// reads what isn't there any more. Whatever it is at comes to its end.
sys_spu_group_t running = 0;
void stopAll() {
  __atomic_store_n(&line->stop, 1, __ATOMIC_SEQ_CST);
  u32 cause = 0, status = 0;
  sysSpuThreadGroupJoin(running, &cause, &status);
  spus = 0, over = true;
}
#endif

void start() {
  spus = 0;
  const char* wish = std::getenv("TYRA_PS3_SPUS");
  const int want = wish ? std::clamp(std::atoi(wish), 0, kMostSpus) : kMostSpus;
#ifdef TYRA_PS3_HAS_SPU
  if (!want) return;
  line = room<Line>(1), jobs = room<Job>(kSlots), diaries = room<Diary>(kMostSpus);
  if (!line || !jobs || !diaries) return;
  sysSpuInitialize(kMostSpus, 0);
  static sysSpuImage image;
  if (sysSpuImageImport(&image, omni_spu_elf, 0) != 0) return;
  // As many as there are: something else may hold one.
  static const char groupName[] = "Omni", threadName[] = "Omni SPU";
  sys_spu_group_t group = 0;
  int got = want;
  for (; got > 0; got--) {
    sysSpuThreadGroupAttribute how;
    std::memset(&how, 0, sizeof(how));
    how.nsize = sizeof(groupName), how.name = groupName;
    if (sysSpuThreadGroupCreate(&group, static_cast<u32>(got), 100, &how) == 0) break;
  }
  for (int k = 0; k < got; k++) {
    sysSpuThreadAttribute how;
    std::memset(&how, 0, sizeof(how));
    how.name = threadName, how.nsize = sizeof(threadName), how.option = SPU_THREAD_ATTR_NONE;
    sysSpuThreadArgument tell = {at(line), at(jobs), at(diaries + k), 0};
    sys_spu_thread_t thread = 0;
    if (sysSpuThreadInitialize(&thread, group, static_cast<u32>(k), &image, &how, &tell) != 0) return;
  }
  if (got && sysSpuThreadGroupStart(group) == 0) spus = got, running = group, std::atexit(stopAll);
#else
  (void)want;
#endif
  std::printf("TyraX PS3: %d SPUs\n", spus);
}

}  // namespace

int count() {
  if (spus < 0) start();
  return spus;
}
bool takes(Kind kind) { return kind <= kBodies && count() > 0; }

Batch::Batch() : line(room<Count>(1)) {}
Batch::~Batch() { wait(*this), std::free(line); }
bool Batch::done() const { return read(line->left) == 0; }

Job& blank() {
  std::memset(&sheet, 0, sizeof(sheet));
  return sheet;
}
void post(Kind kind, Work work, Batch& batch) {
  sheet.count = at(batch.line), sheet.work = work, sheet.kind = kind;
  const u32 n = line->put;
  while (n - read(line->taken) >= kWaiting) sysThreadYield();
  std::memcpy(&jobs[n % kSlots], &sheet, sizeof(sheet));
  __atomic_fetch_add(&batch.line->left, 1, __ATOMIC_SEQ_CST);
  __atomic_store_n(&line->put, n + 1, __ATOMIC_SEQ_CST);
}
void wait(const Batch& batch) {
  if (over || batch.done()) return;
  const u64 from = sysGetSystemTime();
  // Short waits are watched, long ones leave the processor to other threads.
  for (int k = 0; !batch.done(); k++) {
    if (k > 2000) sysUsleep(30);
    if (k == 200000) std::printf("TyraX PS3: %u jobs for the SPUs don't end: %u in, %u taken\n", read(batch.line->left), line->put, read(line->taken));
  }
  heldFor += sysGetSystemTime() - from;
}

namespace {
Report since = {};  // tellReport()'s own sum
}
Report report() {
  static u32 busy[kMostSpus][kKinds], done[kMostSpus][kKinds];
  static u64 held = 0, last = sysGetSystemTime();
  Report r = {};
  const u64 now = sysGetSystemTime();
  double all = 0;
  for (int s = 0; s < spus; s++)
    for (int k = 0; k < kKinds; k++) {
      const u32 b = read(diaries[s].busy[k]), j = read(diaries[s].jobs[k]);
      const double seconds = (b - busy[s][k]) / kTicks;
      r.seconds[k] += seconds, r.jobs[k] += j - done[s][k], all += seconds;
      busy[s][k] = b, done[s][k] = j;
    }
  if (spus > 0 && now > last) r.busy = all / (static_cast<double>(now - last) / 1e6 * spus);
  last = now;
  r.held = static_cast<double>(heldFor - held) / 1e6, held = heldFor;
  for (int k = 0; k < kKinds; k++) since.seconds[k] += r.seconds[k], since.jobs[k] += r.jobs[k];
  since.held += r.held;
  return r;
}
void tellReport(unsigned pictures) {
  if (spus <= 0 || !pictures) return;
  report();
  static const char* const names[] = {"test", "grass", "bodies"};
  if (since.jobs[kGrass] + since.jobs[kBodies] > 0) {
    std::printf("TyraX PS3: SPUs, each picture:");
    for (int k = 0; k <= kBodies; k++)
      if (since.jobs[k]) std::printf(" %s %.2f ms in %.0f jobs;", names[k], since.seconds[k] * 1000 / pictures, static_cast<double>(since.jobs[k]) / pictures);
    std::printf(" the main processor waited %.2f ms\n", since.held * 1000 / pictures);
  }
  since = {};
}

}  // namespace Spu
}  // namespace TyraPs3
