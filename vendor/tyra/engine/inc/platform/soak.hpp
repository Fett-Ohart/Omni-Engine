/*
# TyraX Omni - long unattended runs ("soak runs", docs/soak-runs.md).
# Licensed under Apache License 2.0
#
# A soak run is the game left playing itself for hours (an autopilot in game
# code) while the platform layer writes what happened to a log: the PROFILE
# line, a per-minute summary, crashes and hangs. Game code only asks whether a
# run is on and which seed it plays with, so the autopilot stays portable.
#
# PC (vendor/tyra/pc/src/pc_soak.cpp): the run starts from the environment,
# TYRAX_SOAK=<seed> or TYRAX_SOAK=random, before main(); log in soak.log.
# PS2 and Xbox: header-only for now. A game starts a run with start(seed)
# (for instance from a setting); lines go to the console like TYRA_LOG.
*/

#pragma once

#if defined(TYRA_PC) && !defined(TYRA_XBOX) && !defined(TYRA_PS3) && !defined(TYRA_XBOX360)

namespace Tyra {
namespace Soak {

/** True while a soak run is on (TYRAX_SOAK set, or start() called). */
bool active();

/** The run's seed: TYRAX_SOAK's number, or the one picked for "random". */
unsigned int seed();

/** Starts a run from game code (a setting). The environment wins if set. */
void start(unsigned int seed);

/** Writes one line (no newline needed) to the soak log and the console. */
void log(const char* line);

/** PS2-equivalent EE memory in use, in MB (what the PS2's
 * 32 - Info::getAvailableRAM() reads): see docs/soak-runs.md. */
float memUsedMB();

}  // namespace Soak
}  // namespace Tyra

#else

#include <stdio.h>

namespace Tyra {
namespace Soak {

inline bool soakOn = false;
inline unsigned int soakSeed = 0;

inline bool active() { return soakOn; }
inline unsigned int seed() { return soakSeed; }
inline void start(unsigned int s) {
  soakOn = true;
  soakSeed = s;
}
inline void log(const char* line) { printf("%s\n", line); }

}  // namespace Soak
}  // namespace Tyra

#endif
