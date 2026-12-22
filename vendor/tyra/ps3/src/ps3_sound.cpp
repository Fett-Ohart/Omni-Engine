/*
# TyraX PS3 target - libaudio's block ring, filled from a thread
# (docs/ps3-target.md).
# Licensed under Apache License 2.0
*/

#include "ps3_sound.hpp"

#include <audio/audio.h>
#include <sys/thread.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>

namespace TyraPs3 {
namespace {

constexpr u32 kBlocks = AUDIO_BLOCK_16;  // 5.3 ms each
constexpr u32 kAhead = 6;                // blocks kept filled: 32 ms

void (*mixer)(float*, u32) = nullptr;
u32 port = 0;
audioPortConfig config;
volatile bool open = false;
sys_ppu_thread_t thread = 0;

void feed(void*) {
  const volatile u64* reading =
      reinterpret_cast<const volatile u64*>(static_cast<u64>(config.readIndex));
  float* ring = reinterpret_cast<float*>(static_cast<u64>(config.audioDataStart));
  u32 next = (static_cast<u32>(*reading) + 1) % kBlocks;
  while (open) {
    const u32 now = static_cast<u32>(*reading) % kBlocks;
    // Blocks filled and not yet played, the one being played included.
    u32 ready = (next + kBlocks - now) % kBlocks;
    if (ready == 0 || ready > kAhead + 1) {  // fell behind: start over
      next = (now + 1) % kBlocks;
      ready = 1;
    }
    for (; ready <= kAhead; ready++) {
      mixer(ring + next * AUDIO_BLOCK_SAMPLES * 2, AUDIO_BLOCK_SAMPLES);
      next = (next + 1) % kBlocks;
    }
    usleep(2500);
  }
  sysThreadExit(0);
}

}  // namespace

bool openSound(void (*mix)(float*, u32)) {
  if (open) return true;
  if (audioInit() != 0) {
    std::printf("TyraX PS3: no sound\n");
    return false;
  }
  audioPortParam want;
  std::memset(&want, 0, sizeof(want));
  want.numChannels = AUDIO_PORT_2CH;
  want.numBlocks = kBlocks;
  want.level = 1.0F;
  if (audioPortOpen(&want, &port) != 0) {
    std::printf("TyraX PS3: no sound port\n");
    audioQuit();
    return false;
  }
  audioGetPortConfig(port, &config);
  std::memset(reinterpret_cast<void*>(static_cast<u64>(config.audioDataStart)),
              0, kBlocks * AUDIO_BLOCK_SAMPLES * 2 * sizeof(float));
  mixer = mix;
  open = true;
  audioPortStart(port);
  static char name[] = "tyrax sound";
  // Above the game's own threads (a lower number goes first).
  if (sysThreadCreate(&thread, feed, nullptr, 500, 64 * 1024,
                      THREAD_JOINABLE, name) != 0) {
    open = false;
    audioPortStop(port);
    audioPortClose(port);
    audioQuit();
    return false;
  }
  return true;
}

void closeSound() {
  if (!open) return;
  open = false;
  u64 result = 0;
  sysThreadJoin(thread, &result);
  audioPortStop(port);
  audioPortClose(port);
  audioQuit();
}

}  // namespace TyraPs3
