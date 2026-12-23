/*
# TyraX Xbox 360 target - the console's sound output (docs/xbox360-target.md).
# Licensed under Apache License 2.0
*/

#pragma once

#include <stdint.h>

namespace TyraX360 {

/** Starts 48 kHz stereo sound: `mix` fills `frames` pairs of floats (-1..1)
 * from a thread of its own, a few milliseconds ahead of the speakers. False
 * (and silence) when the console gives no sound. */
bool openSound(void (*mix)(float* stereo, uint32_t frames));
void closeSound();

/** One more mix on top of that one, with `of` handed to it; the sound starts
 * when it isn't open yet. nullptr takes it away, and it is no longer in use
 * when this returns. */
bool alsoMix(void (*mix)(void* of, float* stereo, uint32_t frames), void* of);

}  // namespace TyraX360
