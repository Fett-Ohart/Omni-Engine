/*
# TyraX PS3 target - the line that jobs for the SPUs stand in: spu/main.cpp and
# src/ps3_spu.cpp.
# Licensed under Apache License 2.0
*/
#pragma once

#include "omni_spu.h"

namespace OmniSpu {

/** 128 bytes: what an SPU can read and write in one indivisible step. */
struct Line {
  uint32_t put;    // jobs ever handed in; only the main processor writes it
  uint32_t taken;  // jobs ever taken
  uint32_t stop;
  uint32_t pad[29];
};
static_assert(sizeof(Line) == 128);

/** Written by each SPU for itself, after every job. */
struct Diary {
  uint32_t busy[kKinds];  // ticks of the 79.8 MHz clock
  uint32_t jobs[kKinds];
  uint32_t pad[16];
};
static_assert(sizeof(Diary) == 128);

}  // namespace OmniSpu
