# The PS3 target (experiment)

The PS3 target builds the in-tree Tyra engine for the PlayStation 3 with
[ps3toolchain](https://github.com/ps3dev/ps3toolchain) and
[PSL1GHT](https://github.com/ps3dev/PSL1GHT), the open-source homebrew kit, and
never Sony's SDK. It is an **experiment**: see [Status](#status) for what has
run and what has only been compiled.

The PS2 stays the reference. As with the [PC](pc-target.md) and
[Xbox](xbox-target.md) targets, the PS3 work must not change what the PS2
build produces.

## Status

Checked on 2026-12-22. "Emulator" means RPCS3; **nothing has run on a real
PS3 yet**.

| What | Emulator | Notes |
|---|---|---|
| Cube, party, hello | yes | a steady 60 frames a second on a desktop graphics card, like the seven games tried there |
| Editor-made games: showcase, two-players, mirror-room, conversations, particle-lab, cube, vehicle-playground (driving, damage, traffic) | yes | the picture matches the PC target's |
| Textures, fog, vertex lights, baked light, additive glow, text, menus, water | yes | |
| Skeletal animation | yes | on the main processor, like the PC |
| Mirrors | yes | render targets; the raytraced mirror is traced on the CPU, as on PC and Xbox (raytraced-mirror and texture-feeds run) |
| Worlds made while the game runs (blocks-terrain), a city with streamed roads (big-city), a forest (deep-forest) | yes | |
| All the other examples but two, about 75 seconds each | yes | no crashes; portals, night-walk, big-city, blocks-terrain, texture-feeds and world-facts compared with the PC, the others only looked at |
| Sound effects and music | yes | looping engine sounds too, from builds made with *Build for PS3* |
| Conversations | yes | |
| Controller: sticks, buttons | yes | rumble and real button pressure are written, not tried |
| Saves | saved, restarted, loaded | files beside the game, not `dev_hdd0/savedata`; the messages still say memory card (PS2) |
| Full-screen effects: bloom, colour grading, film grain, motion blur, depth of field, god rays, heat haze | yes | the PC's list (`pc_postfx.hpp`, [pc-target.md](pc-target.md) "Post effects"); the same picture as on PC |
| Smoother edges: 2x multisampling | yes | below; its cost on a real console is not measured |
| Split screen | yes | the picture matches the PC target's; played with one controller |
| Hardware shadow, two controllers | not tried | |
| A `.pkg` to install | installed and run in RPCS3, never on a real console | made by PSL1GHT's own tools |
| iop-compute and vu-lab | do not build | they are about the PS2's own extra processors |
| The SPUs | not written | |

## Building

```sh
tools/ps3/setup.sh          # once; an hour or two: it compiles the kit
```

Linux (or WSL) only: that is where the kit builds.

**A game made in the editor:** *Build > Build for PS3 (experiment)*, or without
a window:

```sh
tyrax-editor --build-ps3 <project> [--rebuild]
```

Both run the usual bakes and code generation, fill the project's `bin/` with
the game's files without compiling anything for the PS2
(`TYRAX_ASSETS_ONLY=1` in `tools/toolchain/native-build.sh`), and hand over to
`tools/ps3/build.sh`. The game ends up in `<project>/ps3/<name>/`: `<name>.self`
and its files. The engine is compiled the first time and kept for every game,
in the kit's `build/` folder. A game's saves in that folder survive the next
build.

Beside it is `<project>/ps3/<name>.pkg`, the same game as a package that
installs: in RPCS3 with *File > Install Packages*, and meant for a console that
is set up for homebrew, where the game then has its own place in the menu. Its
title is the project's name, its picture `vendor/tyra/ps3/package/ICON0.PNG`,
and its title id is made from the name, so a new build replaces the old one. An
installed game keeps its saves in its own folder; removing the game removes
them.

**The samples, or by hand:** `setup.sh` prints the lines to build with. Without `TYRA_PS2SDK_SRC`, `TYRA_PS3_PNG`
and `TYRA_PS3_ZLIB` only the two samples that do not use the engine are built.
Every program ends up in a folder of its own, `<build>/<program>-ps3/`: the
`.self` and, beside it, the game's files. In RPCS3 use *File > Boot (S)ELF*.

| Program | What it is |
|---|---|
| `omni-ps3-cube` | A lit, textured cube drawn with the RSX layer alone. When it runs and a game does not, the fault is above that layer. |
| `omni-ps3-party` | The cube bursts into confetti under fireworks, with sound: thousands of moving pieces, additive drawing, the sound port. Cross bursts it, Circle sends up a rocket, the left stick turns the view, Start ends it. |
| `omni-ps3-hello` | The PC target's `hello` sample, unchanged: the engine's static pipeline, models, a PNG texture, lighting. |
| `omni-ps3-game` | A game made in the editor, with `-DTYRA_PS3_GAME=<project>`, whose generated code and `bin/` are up to date. `tools/ps3/build.sh` does this; `-DTYRA_PS3_GAME_FILES=OFF` leaves out the copy of `bin/`. |

While a program runs it prints its speed every five seconds
(`TyraX PS3: 60.0 frames a second, slowest 17.1 ms`): `TTY.log` in RPCS3's
folder.

### RPCS3 without the console's firmware

Homebrew needs none of Sony's modules, only the calls RPCS3 answers itself, so
a test machine can do without the firmware file:

- `Core: Libraries Control`: every library of `g_prx_list` in RPCS3's
  `Emu/Cell/lv2/sys_prx.cpp` as `<name>.sprx:hle`.
- `Video: Shader Mode: Legacy Recompiler (single-threaded)` - the default one
  prepares thousands of shaders at the first start.
- On a machine without a graphics card, Mesa's `lavapipe` draws; the static
  PPU interpreter starts at once where the LLVM recompiler takes minutes.
- `cellAudioInit` fails there until RPCS3 is patched to use its own
  `sys_mmapper_get_shared_memory_area`; with the firmware sound just works.

## How it fits

The PS3 is the PC target's cousin, like the Xbox: `TYRA_PC` **and** `TYRA_PS3`
are defined, the engine calls the same seam (`platform/pc.hpp`), and every PC
stand-in that touches no window, graphics card or thread library is reused.

| File | What it does |
|---|---|
| `vendor/tyra/ps3/ps3.toolchain.cmake`, `CMakeLists.txt`, `engine.cmake` | The cross compiler, the samples, and the engine (`tyra_ps3`). `ps3_program()` turns a program into a `.self` with its files beside it. |
| `vendor/tyra/ps3/src/ps3_gpu.*` | The RSX (the graphics chip) in a few calls: screen, vertex memory for a frame, programs, textures. Knows nothing of the engine. |
| `vendor/tyra/ps3/src/ps3_sound.*` | The console's 48 kHz stereo port, filled from a thread by a mixing callback. |
| `vendor/tyra/ps3/src/ps3_platform.cpp` | The seam's hooks on `ps3_gpu`, step by step as `pc_platform.cpp` does them in OpenGL. |
| `vendor/tyra/ps3/src/ps3_kernel.cpp` | The EE kernel's threads and semaphores as system calls. |
| `vendor/tyra/ps3/src/ps3_pad.cpp` | `libpad` from the PS3's controllers, with real button pressure and rumble. |
| `vendor/tyra/ps3/src/ps3_system.cpp` | Cycle counter (the time base scaled to 294.912 MHz), the game's folder, sleeping, free memory. |
| `vendor/tyra/ps3/shaders/` | Cg programs, compiled at build time by PSL1GHT's own `rsx-cgc` (NVIDIA's discontinued compiler is not needed) and linked in. |
| `vendor/tyra/ps3/shim/` | What the kit's libraries lack: `std::mutex`, `std::condition_variable`, `nanosleep`, `aligned_alloc`, `getcwd`, a few header names. |
| `vendor/tyra/ps3/cmake/ps2_registers.cmake` | Copies ps2sdk's register headers with each hardware address turned into a place in an ordinary array. |
| Shared with PC | `pc_audio.cpp` (the mixer; the sound port is ours), `pc_memcard.cpp`, `ps2sdk_stubs.cpp`, `disc_map_pc.cpp`, `vu0_raytracer_pc.cpp`, `pc_postfx.hpp` (what the screen effects draw), `pc/shim/`. |

## What is different on this console

- **The big end comes first.** Every baked file is little-endian. The loaders
  call `Platform::fromFile4` / `fromFile2` (`platform/file_order.hpp`) after
  copying numbers out of a file; on every other system those are empty. A new
  loader, or a new field in an old one, needs them too. Inside a long loading
  function use the macros of the same header (`TYRA_FROM_FILE4`): even an empty
  inline call can change the PS2's machine code there. Textures are bytes and
  need nothing.
- **The PS2's register addresses are the game's own memory here.** PC and Xbox
  map plain memory at `0x10000000`; a PS3 program's data is loaded there. Use
  ps2sdk's names (`GS_REG_CSR`), or `TYRA_HW_REGISTER(0x10003C00)`
  (`platform/hw_register.hpp`), never a bare address: writing to one is a crash.
- **Hand the commands over before asking for a flip.** `gcmSetFlip` moves the
  graphics chip's stop mark on by the size of its own command, from wherever
  it was. With unsent commands before it, the chip runs past the end into old
  ones: `rsxFlushBuffer` first (`TyraPs3::present`).
- **The kit's own start-up order matters.** libstdc++ opens `std::cout` before
  the kit has filled newlib's table of system calls, and the program stops
  before `main`. `src/ps3_early.c` fills it first.
- **The compiler thinks there is one thread.** GCC's homebrew build has no
  `std::thread`, and `shared_ptr` counts without atomics: do not share one
  between threads.
- **Fragment constants are slow on the RSX** (they are patched into the
  program), so everything a pixel needs is an interpolant, and each kind of bag
  has a program of its own instead of one program with switches.
- **There is no current folder.** `main` is wrapped at link time
  (`--wrap=main`) to read the program's own path; `FileUtils::fromCwd` builds
  on that. Do not open relative paths directly.
- **Memory** is 256 MB for the program and 256 MB for the graphics chip, and
  the main thread's stack is 1 MB at most.
- **The six small processors (SPUs) are not used.** Skinning and sound mixing
  would be the first things to move there.

### Smoother edges and leaves

The screen is drawn into a picture with two samples a pixel
(`TyraPs3::smoothEdges()`, the RSX's `DIAGONAL_CENTERED_2`), and `showSmooth()`
averages each pair into the one the TV shows. `backBuffer()` is the doubled
picture, `nextShown()` the TV's; a texture made from the doubled one is twice as
wide, and a linear filter read at a pixel's middle gives the average, which is
how the screen effects read it too. Render targets (mirrors, camera screens) keep
one sample. It costs 14.7 MB of graphics memory at 720p. RPCS3 without a graphics
card runs three to seven times slower with it, which says nothing about a
console: that is still to be measured. `-DTYRA_PS3_SMOOTH_EDGES=OFF` in
`tools/ps3/build.sh`'s cmake line leaves it out.

A cutout texture (`isCutout`: nearly every pixel clear or solid) is drawn twice:
the solid part first, keeping its depth, then the soft edge without depth where
nothing solid is in front. In one go the edge mixes with the sky and hides the
tree drawn there later, which leaves a line of sky round every leaf; the PS2, PC
and Xbox do that.

## Rules for the repository

Nothing of Sony's goes in: no firmware, no keys, no SDK, no headers from it.
RPCS3 wants the console's firmware for most games; each person downloads that
from Sony themselves.
