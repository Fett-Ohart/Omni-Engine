/*
# TyraX PS3 target - a project's own jobs (iop/user_jobs.c, docs/iop-compute.md)
# on an SPU. A PS2 runs them on its IOP; the file is the same. And a project's
# kernels for the PS2's VU0 (docs/vu-authoring.md, "On other systems").
# Licensed under Apache License 2.0
*/
#include "kit.h"
#include "platform/vu0_elsewhere.hpp"

extern "C" {
using OwnJob = int (*)(const int* in, int inCount, int* out, int outMax);
// Only there when the game that is built has such a file.
extern OwnJob txiopJobs[] __attribute__((weak));
extern int txiopJobCount __attribute__((weak));
extern const Tyra::Vu0::Body vu0Bodies[] __attribute__((weak));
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

namespace {
/** A batch after the other. While one is worked on the next one comes in, and the
 * one before goes out. */
void vu0(const Job& job) {
  using Tyra::Vu0::Reg;
  static Vu0Ask ask __attribute__((aligned(128)));
  static Reg memory[2][Tyra::Vu0::kQuads] __attribute__((aligned(128)));
  get(&ask, job.a[0], sizeof(ask), 2), settle(2);
  const uint32_t all = job.a[4], most = ask.most, bytes = ask.wide * 16;
  const auto many = [&](uint32_t from) { return from >= all ? 0 : all - from < most ? all - from : most; };
  const auto fetch = [&](int m, uint32_t from) {
    for (int k = 0; k < 4; k++) memory[m][ask.paramsAt][k] = ask.params[k], memory[m][ask.paramsAt + 1][k] = ask.time[k];
    if (const uint32_t n = many(from)) get(memory[m] + ask.in, job.a[2] + from * bytes, n * bytes, 2 + static_cast<uint32_t>(m));
  };
  fetch(0, 0);
  int m = 0;
  for (uint32_t k = 0; k < all; k += most, m ^= 1) {
    settle(3U - static_cast<uint32_t>(m)), fetch(m ^ 1, k + most), settle(2U + static_cast<uint32_t>(m));
    memory[m][ask.control] = reinterpret_cast<Reg>(Tyra::Vu0::Bits{static_cast<int32_t>(many(k)), 0, 0, 0});
    vu0Bodies[ask.kernel](memory[m]);
    put(memory[m] + ask.out, job.a[3] + k * bytes, many(k) * bytes, 2 + static_cast<uint32_t>(m));
  }
  settle(2), settle(3);
}
}  // namespace

/** a[0] where the OwnPacket is. */
void own(Job& job) {
  if (job.a[1]) return vu0(job);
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
