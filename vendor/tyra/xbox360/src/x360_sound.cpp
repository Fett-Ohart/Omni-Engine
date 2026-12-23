/*
# TyraX Xbox 360 target - the console's sound frames, filled from a thread
# (docs/xbox360-target.md).
# Licensed under Apache License 2.0
*/

#include "x360_sound.hpp"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <thread>

#include "xsdk/audio.h"
#include "xsdk/thread.h"

namespace TyraX360 {
namespace {

void (*mixer)(float*, uint32_t) = nullptr;
std::atomic<bool> open{false};
std::thread feeder;

void feed() {
  // The other core pairs belong to the game's own threads.
  xsdk_thread_move(4);
  static float stereo[XSDK_AUDIO_FRAME_SAMPLES * 2];
  while (open) {
    // The console takes six channels, one after another, 256 samples each.
    float* to = nullptr;
    if (!NT_SUCCESS(xsdk_audio_next_frame(100, &to))) continue;
    mixer(stereo, XSDK_AUDIO_FRAME_SAMPLES);
    std::memset(to, 0, XSDK_AUDIO_FRAME_FLOATS * sizeof(float));
    float* left = to + XSDK_AUDIO_FRONT_LEFT * XSDK_AUDIO_FRAME_SAMPLES;
    float* right = to + XSDK_AUDIO_FRONT_RIGHT * XSDK_AUDIO_FRAME_SAMPLES;
    for (int i = 0; i < XSDK_AUDIO_FRAME_SAMPLES; i++) {
      left[i] = stereo[i * 2];
      right[i] = stereo[i * 2 + 1];
    }
    xsdk_audio_queue_frame();
  }
}

}  // namespace

bool openSound(void (*mix)(float*, uint32_t)) {
  if (open) return true;
  const NTSTATUS s = xsdk_audio_open(0);
  if (!NT_SUCCESS(s)) {
    std::printf("TyraX 360: no sound (0x%08X)\n", static_cast<unsigned>(s));
    return false;
  }
  mixer = mix;
  open = true;
  feeder = std::thread(feed);
  return true;
}

void closeSound() {
  if (!open.exchange(false)) return;
  feeder.join();
  xsdk_audio_close();
}

}  // namespace TyraX360
