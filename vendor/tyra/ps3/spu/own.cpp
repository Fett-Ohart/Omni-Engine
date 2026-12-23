/*
# TyraX PS3 target - a project's own jobs (iop/user_jobs.c, docs/iop-compute.md)
# on an SPU. A PS2 runs them on its IOP; the file is the same.
# Licensed under Apache License 2.0
*/
#include "kit.h"

extern "C" {
using OwnJob = int (*)(const int* in, int inCount, int* out, int outMax);
// Only there when the game that is built has such a file.
extern OwnJob txiopJobs[] __attribute__((weak));
extern int txiopJobCount __attribute__((weak));
}

namespace OmniSpu {

namespace {
// The twin of calibrate() in src/ps3_own_jobs.cpp.in.
uint32_t calibrate(uint32_t rounds) {
  uint32_t h = 2166136261u;
  for (uint32_t i = 0; i < rounds; i++) h ^= i, h *= 16777619u, h += h << 3, h ^= h >> 11;
  return h;
}
}  // namespace

/** a[0] where the OwnPacket is. */
void own(Job& job) {
  static OwnPacket p __attribute__((aligned(128)));
  static int out[kOwnWords];
  get(&p, job.a[0], sizeof(p), 2), settle(2);
  const uint32_t began = spu_readch(SPU_RdDec);
  const uint32_t many = &txiopJobCount ? static_cast<uint32_t>(txiopJobCount) : 0;
  p.status = 0, p.outCount = 0;
  if (p.job == kOwnBench) {
    p.data[0] = static_cast<int>(calibrate(static_cast<uint32_t>(p.data[0]))), p.data[1] = static_cast<int>(many), p.outCount = 2;
  } else if (p.job >= many) {
    p.status = 1;
  } else if (p.inCount > kOwnWords) {
    p.status = 2;
  } else {
    const int n = txiopJobs[p.job](p.data, static_cast<int>(p.inCount), out, kOwnWords);
    p.outCount = n < 0 ? 0 : n > static_cast<int>(kOwnWords) ? kOwnWords : static_cast<uint32_t>(n);
    for (uint32_t k = 0; k < p.outCount; k++) p.data[k] = out[k];
  }
  p.ticks = began - spu_readch(SPU_RdDec);
  put(&p, job.a[0], sizeof(p), 2);
}

}  // namespace OmniSpu
