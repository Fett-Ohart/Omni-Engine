/*
# TyraX PS3 target - what runs on each SPU. It takes the job in front of the line
# (line.h) until it is told to stop, and sleeps when there is none.
# Licensed under Apache License 2.0
*/
#include "kit.h"
#include "line.h"

namespace OmniSpu {

uint8_t room[kRoom] __attribute__((aligned(128)));

namespace {

Line line __attribute__((aligned(128)));
Job job __attribute__((aligned(128)));
Diary diary __attribute__((aligned(128)));
Start start;

const Run kRuns[] = {add, grow, pose};
constexpr int kRunMany = sizeof(kRuns) / sizeof(*kRuns);

/** The next job, or none. Then the line stays watched: see sleep(). */
bool take() {
  for (;;) {
    mfc_getllar(&line, start.board, 0, 0);
    mfc_read_atomic_status();
    if (line.stop || line.put == line.taken) return false;
    // Read before the step counts, so that nobody can have written over it.
    get(&job, start.lines + line.taken % kSlots * sizeof(Job), sizeof(Job), 0), settle(0);
    line.taken++;
    mfc_putllc(&line, start.board, 0, 0);
    if (!(mfc_read_atomic_status() & MFC_PUTLLC_STATUS)) return true;
  }
}
// Whoever writes to the line wakes this SPU.
void sleep() {
  spu_writech(SPU_WrEventMask, MFC_LLR_LOST_EVENT);
  spu_readch(SPU_RdEventStat);
  spu_writech(SPU_WrEventAck, MFC_LLR_LOST_EVENT);
}
void signOff(uint32_t at) {
  static Count count __attribute__((aligned(128)));
  do {
    mfc_getllar(&count, at, 0, 0);
    mfc_read_atomic_status();
    count.left--;
    mfc_putllc(&count, at, 0, 0);
  } while (mfc_read_atomic_status() & MFC_PUTLLC_STATUS);
}

}  // namespace
}  // namespace OmniSpu

using namespace OmniSpu;

int main(uint64_t a, uint64_t b, uint64_t c) {
  start = {static_cast<uint32_t>(a), static_cast<uint32_t>(b), static_cast<uint32_t>(c), 0};
  spu_writech(SPU_WrDec, 0xFFFFFFFF);
  while (!line.stop) {
    if (!take()) {
      if (!line.stop) sleep();
      continue;
    }
    const uint32_t began = spu_readch(SPU_RdDec);
    if (job.work < kRunMany) kRuns[job.work](job);
    else if (job.work == kOwn) own(job);
    settle(~0U);
    mfc_sync(0);
    signOff(job.count);
    diary.busy[job.kind] += began - spu_readch(SPU_RdDec), diary.jobs[job.kind]++;
    put(&diary, start.diary, sizeof(diary), 1);
  }
  settle(~0U);
  spu_thread_exit(0);
  return 0;
}
