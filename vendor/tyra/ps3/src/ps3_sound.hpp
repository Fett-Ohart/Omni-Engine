/*
# TyraX PS3 target - the console's sound output (docs/ps3-target.md).
# Licensed under Apache License 2.0
*/

#pragma once

#include <ppu-types.h>

namespace TyraPs3 {

/** Starts 48 kHz stereo sound: `mix` fills `frames` pairs of floats
 * (-1..1) from a thread of its own, a few milliseconds ahead of the TV.
 * False (and silence) when the console gives no sound port. */
bool openSound(void (*mix)(float* stereo, u32 frames));
void closeSound();

}  // namespace TyraPs3
