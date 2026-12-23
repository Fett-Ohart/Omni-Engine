/*
# TyraX PS3 target - work for the SPUs, the main processor's side
# (docs/ps3-target.md, "The SPUs"). Work that can be cut into pieces is handed in
# as jobs; whichever SPU is free takes the next one. Without SPUs (a program
# built without their compiler, or TYRA_PS3_SPUS=0) the caller does the work
# itself, so everything still runs.
# Licensed under Apache License 2.0
*/
#pragma once

#include <ppu-types.h>

#include "../spu/omni_spu.h"

namespace TyraPs3 {
namespace Spu {

using OmniSpu::Count;
using OmniSpu::Job;
using OmniSpu::Kind;
using OmniSpu::Work;

/** How many SPUs work for us, 0 to 6. The first call starts them. */
int count();
/** Should this kind of work go to the SPUs? No = do it where you are. */
bool takes(Kind kind);

/** A number of jobs to wait for together. */
struct Batch {
  Batch();
  ~Batch();
  Batch(const Batch&) = delete;
  Batch& operator=(const Batch&) = delete;
  bool done() const;
  Count* line;
};
/** An empty job to fill in; hand it in with post(). One thread at a time. */
Job& blank();
void post(Kind kind, Work work, Batch& batch);
void wait(const Batch& batch);

#ifdef TYRA_XBOX360
/** The 360 has no SPUs: its other processors take the jobs (x360_jobs.cpp), and
 * this is told what to do for each. */
void does(Work work, void (*job)(const Job&));
/** Anything else that can be done beside the rest: `what` with `with`. Without
 * other processors it is done here and now. */
void call(Batch& batch, void (*what)(void*), void* with);
#endif

/** What the SPUs did since the last call: seconds and jobs a kind, and the part of
 * their time they were busy. */
struct Report {
  double seconds[OmniSpu::kKinds];
  u32 jobs[OmniSpu::kKinds];
  double busy;
  double held;  // how long the main processor waited for SPUs
};
Report report();
/** One line about it. Counts from its own last call. */
void tellReport(unsigned pictures);

/** An address as the SPUs know it. */
inline u32 at(const void* p) { return static_cast<u32>(reinterpret_cast<u64>(p)); }

}  // namespace Spu
}  // namespace TyraPs3
