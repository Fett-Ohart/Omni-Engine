/*
# TyraX Xbox 360 target - the sound card of a Modern game's mixer
# (pc_modern_sound.hpp): it is mixed on top of the engine's own sounds.
# Licensed under Apache License 2.0
*/

#include <cstdlib>

#include "pc_modern_sound.hpp"
#include "x360_sound.hpp"

namespace Tyra::Platform::Modern::Sound {

struct Speaker::Inside {
  bool up = false;
};

Speaker::Speaker() : in(std::make_unique<Inside>()) {}
Speaker::~Speaker() {
  if (in->up) TyraX360::alsoMix(nullptr, nullptr);
}
void Speaker::start(Mixer& from) {
  if (const char* silent = std::getenv("TYRA_PC_SILENT"); in->up || (silent && *silent == '1')) return;
  in->up = TyraX360::alsoMix([](void* of, float* out, uint32_t frames) { static_cast<Mixer*>(of)->render(out, static_cast<int>(frames)); }, &from);
}

}  // namespace Tyra::Platform::Modern::Sound
