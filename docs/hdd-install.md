# Optional hard-drive install

A game can offer **Install to hard drive**. This puts a full copy of the
disc's files on the console's hard disk, and that copy then serves every
read: loads are faster, and a worn laser is spared. It is optional. The disc
always works on its own, and an install that is missing, half-copied or from
another build of the game is ignored.

| Platform | Status |
|---|---|
| Original Xbox | Works (`vendor/tyra/xbox/src/xbox_install.cpp`): copies `D:\` to `E:\TDATA\54595258\<game title>\` |
| PS2 (HDD) | Not yet. The PS2 HDD cache will implement the same calls |
| PC | Not offered (the game already runs from its own folder) |

## The game's side

`#include "platform/install.hpp"`. Every call is safe on every platform.
Where there is no install they are inline no-ops, and `state()` answers
`Unsupported`, so a menu can hide the option.

| Call | What it does |
|---|---|
| `Tyra::Install::state()` | `Unsupported`, `None`, `Copying`, `Installed`, `NoSpace` or `Failed`; cheap enough for every frame |
| `bytesNeeded()` / `bytesFree()` | the disc's total size and the drive's free space, for "needs 120 MB, 4.8 GB free" (the first call walks the disc once) |
| `start()` | starts the copy on a background thread; false if there is no room, or it is already copying or installed. A broken or older copy is deleted first, and its space counts as free |
| `progress()` | 0..1 while copying, for a progress bar |
| `remove()` | deletes the copy; reads go back to the disc at once |

The game keeps running while the copy runs, and reads keep coming from the
disc until the copy is complete.

## How the Xbox does it

- **Complete or nothing.** A marker file, `tyrax-install.txt`, is written
  after the last file. It names the build (the XBE's time stamp) and the
  disc's file count and byte total. At start-up the install is used only if
  the marker matches the disc in the drive. A copy cut short by a power-off,
  or left by an older build, is ignored.
- **Redirect at the open.** Every read-only open of a `D:\` path is sent to
  the copy, whether it comes from `fopen`/`ifstream` (`xbox_open.cpp`) or from
  `open`/`stat` (`xbox_system.cpp`). Writes, such as saves on `E:\UDATA`, are
  untouched. The XBE itself still starts from the disc, so the disc must be in
  the drive.
- **Per game.** The folder is named after the XBE's title (`-TITLE:` in
  `tyra_xbox_game`), so two TyraX games keep separate copies.

## Testing

`cmake ... -DTYRA_XBOX_INSTALL_SELFTEST=ON` builds a check into the game.
Three seconds after boot it logs the state, needed size and free space to
`E:\tyrax-log.txt`. With no copy, it installs and logs `done, state 3`. With
one, it logs where reads go and opens `D:/default.xbe` through the copy. Boot
twice on the same hard-disk image (xemu: keep the image between runs) to see
both halves. Checked in xemu on 2026-12-21: texture-feeds (45 files, 7 MB)
installed, and the second boot drew the scene from `E:`.
