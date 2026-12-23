/*
# TyraX PS3 target - the sound card of a Modern game's mixer
# (pc_modern_sound.hpp): a port of its own beside the engine's (ps3_sound.cpp).
# Licensed under Apache License 2.0
*/

#include <audio/audio.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "pc_modern_sound.hpp"

namespace Tyra::Platform::Modern::Sound {
namespace {
constexpr u32 kBlocks = AUDIO_BLOCK_8;
constexpr u32 kAhead = 4;  // blocks kept filled: 21 ms
}  // namespace

struct Speaker::Inside {
  std::thread works;
  std::atomic<bool> up{false};
  u32 port = 0;
};

Speaker::Speaker() : in(std::make_unique<Inside>()) {}
Speaker::~Speaker() {
  if (!in->up) return;
  in->up = false;
  in->works.join();
  audioPortStop(in->port);
  audioPortClose(in->port);
}
void Speaker::start(Mixer& from) {
  if (const char* silent = std::getenv("TYRA_PC_SILENT"); in->up || (silent && *silent == '1')) return;
  audioInit();  // says no when the engine already did
  audioPortParam want;
  std::memset(&want, 0, sizeof want);
  want.numChannels = AUDIO_PORT_2CH, want.numBlocks = kBlocks, want.level = 1.0F;
  if (audioPortOpen(&want, &in->port) != 0) {
    std::printf("TyraX PS3: no sound port for the game's mixer\n");
    return;
  }
  audioPortConfig c;
  audioGetPortConfig(in->port, &c);
  float* ring = reinterpret_cast<float*>(static_cast<u64>(c.audioDataStart));
  const volatile u64* reading = reinterpret_cast<const volatile u64*>(static_cast<u64>(c.readIndex));
  std::memset(ring, 0, kBlocks * AUDIO_BLOCK_SAMPLES * 2 * sizeof(float));
  in->up = true;
  audioPortStart(in->port);
  in->works = std::thread([this, &from, ring, reading] {
    u32 next = (static_cast<u32>(*reading) + 1) % kBlocks;
    while (in->up) {
      const u32 now = static_cast<u32>(*reading) % kBlocks;
      u32 ready = (next + kBlocks - now) % kBlocks;  // the one being played included
      if (ready == 0 || ready > kAhead + 1) next = (now + 1) % kBlocks, ready = 1;  // fell behind
      for (; ready <= kAhead; ready++) {
        from.render(ring + next * AUDIO_BLOCK_SAMPLES * 2, AUDIO_BLOCK_SAMPLES);
        next = (next + 1) % kBlocks;
      }
      std::this_thread::sleep_for(std::chrono::microseconds(2500));
    }
  });
}

}  // namespace Tyra::Platform::Modern::Sound
