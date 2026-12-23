/*
# TyraX Omni - optional hard-drive install (docs/hdd-install.md).
# Licensed under Apache License 2.0
#
# A game can offer "install to hard drive": a full copy of the disc's files on
# the console's hard disk, which then serves every read (faster loads, less
# laser wear). The disc always works on its own; an install that is missing,
# half-copied or from another build of the game is ignored.
#
#   Xbox: copies D:\ to E:\TDATA\54595258\<game title>\ (xbox_install.cpp).
#   PS2:  with TYRA_PS2_HDD_INSTALL (engine and game built with it): copies
#         the disc to the hard disk's __common partition (ps2_install.cpp).
#   PS3:  a game on a disc copies itself to /dev_hdd0/game/<title id>INSTALL
#         (ps3_install.cpp).
#   PC:   not offered (the game already runs from its own folder).
#
# Where it is not offered, every call below is an inline no-op, so the PS2
# build gains no code.
*/

#pragma once

namespace Tyra {
namespace Install {

enum class State {
  Unsupported,  // this platform has no install
  None,         // no usable copy; the game reads the disc
  Copying,      // start() is running on its own thread
  Installed,    // a complete copy serves every read
  NoSpace,      // start() refused: not enough free space
  Failed,       // the copy stopped (disk error, disc read error)
};

#if defined(TYRA_XBOX) || defined(TYRA_PS3) || (defined(TYRA_PS2_HDD_INSTALL) && !defined(TYRA_PC))

/** Current state. Cheap: call every frame from a menu. */
State state();

/** Bytes the install needs (the disc's files) and bytes free on the drive.
 * The first call walks the disc once (a few hundred milliseconds). */
unsigned long long bytesNeeded();
unsigned long long bytesFree();

/** Starts the copy on a background thread. False when it cannot start
 * (no space, already copying, already installed). Reads keep coming from the
 * disc until the copy is complete and checked. */
bool start();

/** 0..1 while copying, 1 when installed. */
float progress();

/** Deletes the copy; reads go back to the disc at once. */
void remove();

#else

inline State state() { return State::Unsupported; }
inline unsigned long long bytesNeeded() { return 0; }
inline unsigned long long bytesFree() { return 0; }
inline bool start() { return false; }
inline float progress() { return 0.0F; }
inline void remove() {}

#endif

}  // namespace Install
}  // namespace Tyra
