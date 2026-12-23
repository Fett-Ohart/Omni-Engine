# The Xbox 360 target (early)

The Xbox 360 target builds the in-tree Tyra engine for the Xbox 360 with
[xsdk](https://github.com/xenosworks/xsdk), an open-source homebrew kit (MIT)
with its own shader compiler, and never Microsoft's SDK. It is
**early: tested in the Xenia emulator, not yet on a real console**. See
[Status](#status) for what has run and [What is missing](#what-is-missing).

The PS2 stays the reference. As with the [PC](pc-target.md),
[Xbox](xbox-target.md) and [PS3](ps3-target.md) targets, the 360 work must not
change what the PS2 build produces.

## Status

Checked on 2026-12-23. "Emulator" means Xenia Canary, drawing on the processor
because the test machine has no graphics card, so its speed says nothing.
**Nothing has run on a real Xbox 360 yet.**

| What | Emulator | Notes |
|---|---|---|
| Start-up: C++ library, threads, exceptions, files | yes | `omni-360-basics`, ten checks that print PASS or FAIL |
| `hello` sample | yes | |
| Editor-made games: conversations, weapons-arena, showcase, particle-lab, two-players, mirror-room, night-walk, vehicle-playground | yes | conversations is within 0.1 of 255 of the PC's picture on average; the others were only looked at |
| Textures, vertex lights, baked light, additive glow, text, menus, water, skeletal animation | yes | |
| Bloom (showcase) | yes | the PC's list of effects, `pc_postfx.hpp`; the others are written, not tried |
| Controller: left and right stick, buttons | yes | the emulator's keyboard controller; rumble is written, also for a Modern game, not tried |
| Sound effects | yes | the recorded sound matches the game's own files; music not tried |
| A Modern game's own mixer ([modern-sound.md](modern-sound.md)) | its checks pass | `omni-360-test-sound`; its sounds are mixed on top of the engine's own and stay packed in memory until they are heard, as on PS3 |
| Saves | saved, restarted, loaded | in a package on the hard disk; the texts still say memory card buttons |
| Split screen | yes | played with one controller |
| Mirrors | yes | mirror-room; render targets |
| Stencil shadows, two controllers | not tried | written |
| The Modern look: sun and shadows, land, grass, trees, lamps, stars, snow, wet ground, dark places, mirroring water | yes | `omni-360-wander`, beside the PC's pictures of the same places; see [The Modern look](#the-modern-look) |
| The Modern look: people, mirrors, crowds, text | yes | in a game kept elsewhere, beside the PC's pictures |
| The Modern look: open sea, storm, fur, fog in banks, skies of another world | yes | in a game kept elsewhere, 22 places, ten of them beside the PC's pictures |
| The Modern look: mud | not tried | written; it comes with the PS3's code |

### What is missing

- **A real console.** Nothing is known about its speed, heat or the disc drive.
- Music and a second controller have not been tried.
- In the Modern look: shadows of lamps (`Scene::lampShadows`) and what lies round
  shiny things (`Scene::around`) are not drawn. Each draws into a part of a large
  picture, and here a picture is copied out whole. Far shapes change at once
  instead of softly (`Scene::fade`).
- Far shapes are best made on the PC: run the game there with
  `TYRA_PC_SIMPLER=<folder>` and put that folder as `simpler/` beside the program,
  as on [PS3](ps3-target.md). A shape without a file is worked out on the console,
  which takes seconds in a large game.
- The time the graphics chip takes is not measured, so a game can't lower its
  picture size by it.
- Install to the hard drive.

## Building

```sh
tools/xbox360/setup.sh      # once; about an hour: it compiles the kit
```

Linux (or WSL) only. Then *Build > Build for Xbox 360 (early)*, or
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
| `src/x360_pad.cpp`, `x360_sound.*`, `x360_modern_speaker.cpp`, `x360_save.cpp`, `x360_system.cpp` | Controllers, the sound port, saved games, clock and memory. |
| `src/x360_modern_chip.cpp`, `x360_modern_programs.*`, `modern/` | The Modern look's side of the chip, below. |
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
- **The C library is built for a processor without a square root.** The engine
  compiles with `-mpowerpc-gpopt -fno-math-errno`, and `x360_math.cpp` has
  `sqrt`, `floor`, `ceil` and `hypot` again for this one. `hypot` is meant for
  the lengths of a world: it does not guard against squares too large to hold.
  `sinf`, `cosf`, `powf`, `expf`, `logf`, `fmodf` and `remainderf` are there too:
  the kit's take several single numbers for each step where one double does, and a
  sine of a number over 200 took hundreds of steps. `omni-360-test-math` checks
  them against the C library's double ones.

## The Modern look

The 360 draws the Modern look with the PS3's code: `vendor/tyra/ps3/src/ps3_modern.cpp`
and its Cg programs, because both chips are of one age
([ps3-target.md](ps3-target.md)). Three things make that possible:

- `tools/xbox360/shaders_from_cg.py` turns the PS3's Cg programs into HLSL when
  the engine is built. What differs is marked `#ifdef XBOX360` in the programs.
- `vendor/tyra/xbox360/modern/` has stand-ins for the PS3 kit's headers, and
  `src/x360_modern_chip.cpp` does what those calls ask with the 360's chip.
- `#ifdef TYRA_XBOX360` in `ps3_modern*` marks the few places that differ.

A change to those files changes both consoles: build both.

What is different from the PS3:

- **The three shadow maps stand one above the other** in one picture of 1536 by
  4608 dots, and the programs compare nine dots by themselves: this chip has no
  comparison of its own.
- **Everything is drawn at the start of the 10 MB** and copied out when the next
  picture begins; the frame's depth waits behind it.
- **A grass blade is one piece repeated** by the chip. Its program must read the
  number of the piece, or the shader compiler draws the first only.
- **Memory for pictures takes whole 32-bit words only**, so pairs of 16-bit
  numbers are written together (`putShorts`).
- **At most 53 joints** for each piece of a body (the PS3: 60).
- **Many copies of a thing take one order** (`x360_modern_many.hpp`), because
  the orders were what the processor and the chip spent their time on. The place
  and tint of each copy come from a list, and `x360_m_*_many` programs read it.
  Things with lamps of their own near them are sorted by those lamps first.
- **Only values that changed are sent** to the programs, four numbers at a time.
- **Pictures the chip fills are tiled, those the processor writes are row by
  row.** The chip must be told which: `drawnInto` in `x360_modern_chip.cpp`
  remembers the ones it filled.
- **Grass and people's joints are worked out on the other processors**
  (`x360_jobs.cpp`), where the PS3 uses its SPUs: threads on hardware threads 2,
  3, 5 and 1. The game is on 0 and the sound on 4. A thread a game starts itself
  stays on the processor of the one that started it.
- **Light and shade at half size stay off the edges of things.** The finish takes
  the one of the four half-size dots around that is as far away as the dot itself
  (`beside()` in `ps3_m_finish.fcg`). Passes that read depth at half size nudge
  the place a little: the middle of their dot is a border between full ones.
- **What shines hides a little more of what is behind it** (`hidesMore()` in
  `ps3_modern.cgh`): light is stored squeezed, and squeezed light doesn't add up.
  Without it a flame before bright grass was a yellow blaze.
- **A program has 256 constants, and each number written in its text takes one.**
  Bodies with joints and lamps come close: `ps3_m_fur.vcg` uses all of them, and
  "does not fit in 8 unsigned bits" from the shader compiler means too many. Use
  a number twice, or send four of them as one constant (`ps3_modern_banks.cgh`).
- **Rings on water move there too**, while the main one draws. The picture shows
  the rings of the one before it (`ps3_modern_rings.hpp`).
- **The open sea's corners are lifted there too**, in eight shares, while the main
  one takes shares as well (`seaShare()` in `ps3_modern_sea.hpp`).
- **A game can hand over work of its own**: `TyraPs3::Spu::call(batch, what, with)`
  from `ps3_spu.hpp`, then `wait(batch)`, which helps while it waits. The work
  must not draw, and asking for memory in it makes the processors wait for each
  other.

To compare, in `environment.txt`: `TYRA_360_ONE_BY_ONE=1` draws each copy with an
order of its own, `TYRA_360_JOBS=0` to `4` sets how many other processors help.

The log says every five seconds where the time went: "each picture" counts the
waits for the picture's turn, for the chip and for room for orders, and the KB
of orders; "the other processors" what those did.

**Measuring the processor alone.** `xenia_canary --gpu=null` draws nothing and
runs a game in real time on a machine without a graphics card. The time of a
picture is then the processor's.

`omni-360-wander` is the PC's `wander` sample. The console has no environment
variables, so a file `environment.txt` beside `default.xex` holds them, a line
each: `WANDER_AT=0,6,0,0` (x, z, turn, tilt), `WANDER_HOUR=22`, `WANDER_SNOW=0.8`,
`WANDER_WET=1`, `WANDER_DARK=8`, `WANDER_LOG=1`. The same variables and
`TYRA_PC_SCREENSHOT` give the PC's picture (`tyra-pc-wander`) to hold beside it.

A program kept elsewhere builds against the engine with
`-DTYRA_X360_APP=<folder>`, as `TYRA_PC_APP` does on PC: its `CMakeLists.txt`
links `tyra_pc` and calls `x360_program(<target> <files or "">)`.

**An add-on.** `-DTYRA_360_ADDON=<folder>` reads `addon_draws.hpp` from a folder
kept elsewhere in the place of `ps3_modern_addon.hpp`. Nothing in the engine
needs one.

**Check xsdk's shader compiler before the program.** Two of its faults looked
like ours: a purple sky and a night without stars. `setup.sh` applies the fixes
(`xsdk-shader-lanes.patch`), and

```bash
python3 tools/xbox360/check_builtins.py ~/.config/tyra-editor/toolchain/xbox360/xsdk
```

runs each function we may use, with one to four numbers, on xsdk's simulator and
compares it with the right answer. `fmod` of a negative number is wrong in
glslang itself; none of our programs use it.

**A game that loads and then waits for good** was a fault in xsdk's threads:
`pthread_once` held one lock for the whole program while its routine ran, and
`std::async` runs its whole function in one. `setup.sh` applies the fix
(`xsdk-once-by-itself.patch`). To find such a wait, build with GCC's
`-finstrument-functions` and let another thread print the functions the main one
is in: addresses read from the stack are mostly leftovers.

## Licences

xsdk is MIT and carries parts of libxenon and Xenia (BSD), which ask that their
notices come with a program built from them: ship xsdk's
`THIRD_PARTY_NOTICES.md` with a game you give away or sell. This is not legal
advice.

## Rules for the repository

Nothing of Microsoft's goes in: no SDK, no headers from it, no system files, no
keys.
