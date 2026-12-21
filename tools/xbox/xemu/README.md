# xemu test tools (Xbox target)

How the Xbox features in `docs/xbox-target.md` were checked: boot an ISO
in xemu on a virtual screen, screenshot it, read the game's log out of the
emulated hard disk, and sample where the CPU is when something hangs.

| File | What it does |
|---|---|
| `runxemu.sh <iso> <secs> <png>` | Fresh 8 GB FATX hard disk, boots the ISO (the ISO must sit under `~/xboxrun`: the flatpak cannot read `/tmp`), waits, screenshots the window |
| `build-and-run.sh <build dir> <name> ['#define X 1' ...]` | Rebuilds with extra defines prepended to `xbox_platform.cpp` (restored after), boots, prints the last `N fps` log line. Debug switches and bisecting a hang both go through it |
| `rawlog.py <hdd.img>` | The game's log (`E:\tyrax-log.txt`) from the raw disk image |
| `mkhdd.c` / `readlog.c` | Format the disk image as a retail FATX drive / read one file from it. Build against libfatx from [fatx](https://github.com/mborgerson/fatx): `cc -I fatx/libfatx mkhdd.c fatx/libfatx/*.c -o mkhdd` |
| `prof.py <map> [n]` | With xemu started with `-s`, samples eip over gdb and names the function from a link map (`-DCMAKE_EXE_LINKER_FLAGS=-map:<file>`). A failed assert reboots: the game looks "stuck on its logo" and the log shows only boot lines |
| `eeprom_video.py <flags> <orig> <out>` | Dashboard video flags (480p, 720p, widescreen) in a copy of xemu's EEPROM, checksum fixed |
| `xemu.toml.example` | The settings these runs use |

Setup: `flatpak install app.xemu.xemu`, `Xvfb :77 -screen 0 1280x960x24 &`,
the console's own BIOS and MCPX dumps (never in any repository), then
`tools/xbox/setup.sh` for nxdk. xemu runs the GPU in software here, so its
frame rate says nothing about a real console.
