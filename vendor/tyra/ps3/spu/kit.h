/*
# TyraX PS3 target - what a job on an SPU may use.
# Licensed under Apache License 2.0
*/
#pragma once

#include <spu_intrinsics.h>
#include <spu_mfcio.h>
#include <sys/spu_thread.h>

#include "omni_spu.h"

namespace OmniSpu {

using Run = void (*)(Job&);

// Between main memory and here. At most 16 KB, both sides in step to 16 bytes.
inline void get(void* here, uint32_t there, uint32_t bytes, uint32_t tag) { mfc_get(here, there, bytes, tag, 0, 0); }
inline void put(const void* here, uint32_t there, uint32_t bytes, uint32_t tag) { mfc_put(const_cast<void*>(here), there, bytes, tag, 0, 0); }
/** Waits for the moves under these tags; ~0U for all. */
inline void settle(uint32_t tag) {
  mfc_write_tag_mask(tag == ~0U ? tag : 1U << tag);
  mfc_read_tag_status_all();
}
/** Room for whatever a job is working on, the same for all of them. Nothing in
 * it lasts from one job to the next. */
constexpr uint32_t kRoom = 112 * 1024;
extern uint8_t room[kRoom];
template <class T>
T& roomFor() {
  static_assert(sizeof(T) <= kRoom);
  return *reinterpret_cast<T*>(room);
}

void add(Job&);
void grow(Job&);
void pose(Job&);
void own(Job&);

}  // namespace OmniSpu
