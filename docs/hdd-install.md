# Optional hard-drive install

A game can offer **Install to hard drive**. This puts a full copy of the
disc's files on the console's hard disk, and that copy then serves every
read: loads are faster, and a worn laser is spared. It is optional. The disc
always works on its own, and an install that is missing, half-copied or from
another build of the game is ignored.

| Platform | Status |
|---|---|
| Original Xbox | Works (`vendor/tyra/xbox/src/xbox_install.cpp`): copies `D:\` to `E:\TDATA\54595258\<game title>\` |
| PS2 (HDD) | Works, opt-in (`TYRA_PS2_HDD_INSTALL`, `vendor/tyra/engine/src/platform/ps2_install.cpp`): copies a disc boot's files to `pfs0:/TYRAX/<volume id>/` in the hard disk's `__common` partition |
| PS3 | Works for a game on a disc, in RPCS3 (`vendor/tyra/ps3/src/ps3_install.cpp`): copies the disc's files to `/dev_hdd0/game/<title id>INSTALL/USRDIR/`. A game installed from a `.pkg` is on the hard drive already: `Unsupported` |
| PC | Not offered (the game already runs from its own folder) |

No game menu offers it yet: a game calls the functions below from its own
options screen.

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

## How the PS2 does it

It is **opt-in**: both the engine and the game are built with
`-DTYRA_PS2_HDD_INSTALL`, and the game links `-lfileXio`. Without the define,
`ps2_install.cpp` is empty, `disc_map.cpp` compiles to the same machine code,
and the extra IOP modules stay out of the ELF. In a game's `user.mk`:

```make
CFLAGS += -DTYRA_PS2_HDD_INSTALL
LIB += -lfileXio
```

The engine library is shared by every project of a checkout, so it needs
the same define in `vendor/tyra/engine/Makefile`'s `CFLAGS` (or a separate
engine copy, built with `make ENGINEDIR=...`).

- **Disc boots only, at boot.** `prepareDiscMap()` loads `poweroff`,
  `ps2dev9`, `ps2atad`, `ps2hdd-osd` and `ps2fs-osd` (the OSD builds read
  drives formatted by the Sony browser, uLaunchELF or OPL). It then checks the
  drive (`HDIOC_STATUS` 0 = present and formatted), mounts `hdd0:__common` on
  `pfs0:`, and reads the disc's volume descriptor. With no expansion bay, no
  drive, an unformatted drive or no `__common`, it stops there, and the game
  reads the disc as always.
- **Complete or nothing.** The copy is used only when `INSTALL.TXT`, written
  after the last file, names this disc's ISO creation date. The editor stamps
  every export, so a new build of the game ignores an old copy.
- **The copy** runs on its own thread at the room-pack reader's priority. It
  reads the disc with `sceCdRead`, 128 KB at a time, and waits while the
  game's own reads have the drive. It copies every file in `TYRAFS.MAP` except
  the room packs. Open flags are iomanX's `FIO_O_*`: newlib's `O_WRONLY` is 1,
  which iomanX reads as read-only (every write then returns 0).
- **The redirect** sits in `disc_map.cpp`'s `open`/`stat` hook, after a
  `cdrom0:` path is translated, so it covers every loader. Room packs are
  skipped once installed (`discPackOpen` answers -1). The first redirected
  read is logged: `TyraX HDD install: first read from the copy: ...`.

## How the PS3 does it

- **Complete or nothing.** As on the Xbox: `tyrax-install.txt` is written last
  and names the build (size and time of `EBOOT.BIN`), the count of files and
  their bytes. A copy that doesn't match the disc is ignored.
- **The console knows it.** Only the console may make or delete a folder in
  `/dev_hdd0/game`, so it is asked to (`sysGameCreateGameData`,
  `sysGameContentPermit`, `sysGameDeleteGameData`). The folder gets the game's own `PARAM.SFO`, turned
  into "game data", and its picture, so it is listed in the PS3's *Game Data
  Utility* and can be deleted there too.
- **Redirect at the open.** Every `fopen`, `stat` and `opendir` of a file under
  `/dev_bdvd/PS3_GAME/USRDIR/` asks `tyraPs3Elsewhere()` (called from
  `ps3_early.c`). The program itself starts from the disc.
- **Saves.** A disc can't be written, so what a game on a disc writes beside
  itself goes to `/dev_hdd0/game/<title id>SAVES/USRDIR/`, and is read from there
  first. `remove()` leaves that folder alone. A folder that is on the disc and
  in the saves is listed from the saves only.
- `tools/ps3/make-disc.sh` lays a built game out as a disc.

## Testing

`cmake ... -DTYRA_XBOX_INSTALL_SELFTEST=ON` builds a check into the game.
Three seconds after boot it logs the state, needed size and free space to
`E:\tyrax-log.txt`. With no copy, it installs and logs `done, state 3`. With
one, it logs where reads go and opens `D:/default.xbe` through the copy. Boot
twice on the same hard-disk image (xemu: keep the image between runs) to see
both halves. Checked in xemu on 2026-12-21: texture-feeds (45 files, 7 MB)
installed, and the second boot drew the scene from `E:`.

PS2: add `-DTYRA_PS2_HDD_INSTALL_SELFTEST` to the engine's flags. A disc boot
with no copy then installs at once and logs `INSTALL selftest:` lines and
`TyraX HDD install: N files ...` on the EE console. For PCSX2:

- Make a formatted drive image with
  [pfsshell](https://github.com/ps2homebrew/pfsshell):
  `truncate -s 8G hdd.raw`, then `device hdd.raw` and `initialize yes`. This
  creates `__common` (1 GB), and `ls` inside it shows the copy afterwards.
- In `PCSX2.ini`, set `[DEV9/Hdd] HddEnable = true` and `HddFile = <path>`.
- Export the ISO (`--export-iso`) and boot it twice.

Checked on 2026-12-21 with a dumped SCPH-39001 BIOS and texture-feeds (41
files):
- The first boot installed. A re-exported ISO ignored the older copy and
  installed again.
- The second boot logged `reading from the copy` and drew the same picture.
- With `HddEnable = false`, the game booted as before and printed no install
  lines.
- The default build's ELF is unchanged (4193 KiB, none of the modules
  inside).

PS3: put `TYRA_PS3_INSTALL_TEST=1` into the game's `environment.txt`, lay it out
with `tools/ps3/make-disc.sh`, and start `PS3_GAME/USRDIR/EBOOT.BIN` in RPCS3
twice. The first run copies and logs `INSTALL test:` lines, the second says
`reading from the copy on the hard drive` and that it has written once before.
