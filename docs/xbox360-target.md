# The Xbox 360 target (experiment)

The Xbox 360 target builds the in-tree Tyra engine for the Xbox 360 with
[xsdk](https://github.com/xenosworks/xsdk), an open-source homebrew kit (MIT)
with its own shader compiler, and never Microsoft's SDK. It is an
**experiment**: see [Status](#status) for what has run.

The PS2 stays the reference. As with the [PC](pc-target.md),
[Xbox](xbox-target.md) and [PS3](ps3-target.md) targets, the 360 work must not
change what the PS2 build produces.

## Status

Checked on 2026-12-22. "Emulator" means Xenia Canary, drawing on the processor
because the test machine has no graphics card, so its speed says nothing.
**Nothing has run on a real Xbox 360 yet.**

| What | Emulator | Notes |
|---|---|---|
| Start-up: C++ library, threads, exceptions, files | yes | `omni-360-basics`, ten checks that print PASS or FAIL |
| `hello` sample | yes | |
| Editor-made games: conversations, weapons-arena, showcase, particle-lab, two-players, mirror-room, night-walk, vehicle-playground | yes | conversations is within 0.1 of 255 of the PC's picture on average; the others were only looked at |
| Textures, vertex lights, baked light, additive glow, text, menus, water, skeletal animation | yes | |
| Bloom (showcase) | yes | the PC's list of effects, `pc_postfx.hpp`; the others are written, not tried |
| Controller: left and right stick, buttons | yes | the emulator's keyboard controller; rumble is written, not tried |
| Sound effects | yes | the recorded sound matches the game's own files; music not tried |
| Saves | saved, restarted, loaded | in a package on the hard disk; the texts still say memory card buttons |
| Split screen | yes | played with one controller |
| Mirrors | yes | mirror-room; render targets |
| Stencil shadows, two controllers | not tried | written |
| The Modern look | not written | |

## Building

```sh
tools/xbox360/setup.sh      # once; about an hour: it compiles the kit
```

Linux (or WSL) only. Then *Build > Build for Xbox 360 (experiment)*, or
without a window:

```sh
tyrax-editor --build-xbox360 <project> [--rebuild]
```

Both run the usual bakes and code generation, fill the project's `bin/` without
compiling anything for the PS2, and hand over to `tools/xbox360/build.sh`. The
game ends up in `<project>/xbox360/<name>/`: `default.xex` and its files. In
Xenia use *File > Open*. The engine is compiled the first time and kept for
every game, in the kit's `build/` folder.

`TYRAX_XBOX360_DXT=0` leaves the pictures unpacked, to compare.

`setup.sh` prints the lines that build the samples:

| Program | What it is |
|---|---|
| `omni-360-basics` | No engine: tries what the engine needs from the kit's C++ library, one line each. |
| `omni-360-hello` | The PC target's `hello` sample, unchanged. |
| `omni-360-game` | A game made in the editor, with `-DTYRA_X360_GAME=<project>`. |

While a program runs it prints its speed, its textures and the memory left
every five seconds. xsdk writes this to `cache:\default.log`, which is
`cache/default.log` in Xenia's folder.

### Xenia

Xenia has no display controller, which xsdk's `present.h` asks for.
`tools/xbox360/xsdk-show-in-xenia.patch`, applied by `setup.sh`, then shows the
frames through the system's swap alone, 60 a second at most. A console takes
the usual way. xsdk's build also lists instructions that older Xenias skip;
the current Canary runs them.

## How it fits

The 360 is the PC target's cousin, like the PS3: `TYRA_PC` **and**
`TYRA_XBOX360` are defined (`TYRA_XBOX` is the original Xbox), and the engine
calls the same seam (`platform/pc.hpp`).

| File | What it does |
|---|---|
| `vendor/tyra/xbox360/CMakeLists.txt`, `engine.cmake` | The samples and the engine (`tyra_xbox360`). `x360_program()` turns a program into a folder with its `default.xex`. |
| `src/x360_gpu.*` | The graphics chip in a few calls, on xsdk's `gpu.h`. Knows nothing of the engine. |
| `src/x360_platform.cpp` | The seam's hooks, step by step as `pc_platform.cpp` does them. |
| `src/x360_pad.cpp`, `x360_sound.*`, `x360_save.cpp`, `x360_system.cpp` | Controllers, the sound port, saved games, clock and memory. |
| `shaders/` | GLSL, compiled at build time by xsdk's `xost`. |
| `shim/` | What a 32-bit PowerPC compiler lacks for the engine's headers: a 128-bit number and a few names. |
| `tools/xbox360/pack_textures.cpp` | Packs the game's pictures as DXT on the PC. |

## What is different on this console

- **The big end comes first**, as on the PS3: a new loader needs
  `Platform::fromFile4` / `fromFile2`
  ([ps3-target.md](ps3-target.md#what-is-different-on-this-console)). The
  register addresses of the PS2 are redirected the same way.
- **Pictures are packed on the PC.** Beside each `.png` the build puts a
  `.dds` in DXT1 or DXT5 with its smaller copies, an eighth or a quarter of the
  size. One that DXT would visibly spoil gets none, and the `.png` is used.
- **The middle of a pixel is at a whole number.** The viewport is moved by half
  a pixel (`setWindow`), or everything is drawn half a pixel off.
- **Pictures are drawn in 10 MB of memory of their own** and copied out
  (*resolved*) before anything can read them. 720p with depth takes 1440 of its
  2048 tiles; render targets use the rest. A copy also undoes the shaders and
  the target that were set.
- **One memory for everything**, 512 MB, of which a game gets about 440.
- **The game's folder may be read-only** (a disc, or Xenia). Saves go into a
  package on the hard disk, mounted as `save:`, the same for every profile.
- **A pixel program has no cheap branches**, so each kind of bag has a program
  of its own.

## Licences

xsdk is MIT and carries parts of libxenon and Xenia (BSD), which ask that their
notices come with a program built from them: ship xsdk's
`THIRD_PARTY_NOTICES.md` with a game you give away or sell. This is not legal
advice.

## Rules for the repository

Nothing of Microsoft's goes in: no SDK, no headers from it, no system files, no
keys.
