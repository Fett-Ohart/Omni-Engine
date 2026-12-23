/*
# TyraX PS3 target - work for the SPUs: what the main processor and the SPUs
# both know (docs/ps3-target.md, "The SPUs").
# Licensed under Apache License 2.0
#
# Jobs stand in one line. An SPU that is free takes the one in front. Both sides
# keep numbers the same way round.
*/
#pragma once

#include <stdint.h>

namespace OmniSpu {

// An add-on (TYRA_PS3_ADDON) may use the numbers that are left.
enum Kind : uint8_t { kTest, kGrass, kBodies, kKinds = 8 };
enum Work : uint8_t { kAdd, kGrow, kPose, kWorks = 8, kOwn = 255 };

constexpr uint32_t kSlots = 128;   // jobs in the line, taken round and round
constexpr uint32_t kWaiting = 64;  // at most so many wait, so a taken one is never written over
constexpr int kMostSpus = 6;
constexpr uint32_t kBodiesAJob = 16;

/** Jobs that belong together; the main processor waits until none are left. */
struct Count {
  uint32_t left;
  uint32_t pad[31];
};
static_assert(sizeof(Count) == 128, "one line");

struct Job {
  uint32_t count;  // where its Count is
  uint8_t work, kind;
  uint8_t own[10];  // for whoever shares the jobs out
  union {
    uint32_t a[28];
    float f[28];
  };
};
static_assert(sizeof(Job) == 128, "one line");

/** A project's own job (spu/own.cpp) with what goes in and comes out. */
constexpr uint32_t kOwnWords = 60, kOwnBench = 0xFFFFFFFF;
struct OwnPacket {
  uint32_t job, inCount, outCount, status;
  int32_t data[kOwnWords];
  uint32_t ticks, pad[31];  // how long it took: 79.8 million a second
};
static_assert(sizeof(OwnPacket) == 384);

struct Start {
  uint32_t board, lines, diary, spu;
};

}  // namespace OmniSpu
