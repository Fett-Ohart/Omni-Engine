# The PC target (prototype)

The PC target builds the in-tree Tyra engine for Windows, Linux and macOS, so
the same game code can run in a PC window as well as on a PS2. It is a
**prototype**, and a working one: a game the editor generates builds and runs
on PC - its 3D world, reflections and glows, HUD and text, music and sound
effects, controller and keyboard, and memory card saves. What is still missing
is in [Status](#status). It is a native program on every PC system: no
emulator, Wine or Proton anywhere.

![The showcase example built for PC: the tiled garden, the turquoise pool, glowing lamp posts and the domed observatory, with the HUD's FPS line and the on-screen hint](img/pc-target-showcase.png)

The goal is one project that ships on both a PS2 disc and Steam. The PS2 stays
the reference: the PC build must never change a byte of what the PS2 build
does, and the PS2 look is what the PC draws by default.

## How it works

The engine is not rewritten for the PC. Almost every engine source file is
compiled as it is, with the host's C++ compiler, and a thin layer under it
stands in for the PS2 hardware:

| Folder / file | What it does |
|---|---|
| `vendor/tyra/pc/CMakeLists.txt` | Builds the engine sources plus the layer below into `libtyra_pc`, and the `tyra-pc-hello` sample. |
| `vendor/tyra/pc/src/pc_platform.cpp` | The window (GLFW, OpenGL 3.3 core), frame begin/end, 60 Hz pacing, and the static pipeline's draw: one OpenGL draw per bag, with the same lighting maths as the VU1 program. |
| `vendor/tyra/pc/src/pc_kernel.cpp` | The EE kernel's threads and semaphores on real host threads, so the engine's helper threads (music streamer, audio feed) run unchanged. |
| `vendor/tyra/pc/src/pc_audio.cpp` | `audsrv` on the sound card through miniaudio: the PCM music stream with its fill-buffer callback, and 48 voices playing SPU2 ADPCM samples (decoded when loaded), mixed at 48 kHz. No sound card: a silent device keeps the same timing. |
| `vendor/tyra/pc/src/pc_memcard.cpp` | `libmc` on a folder: saves are ordinary files under `$TYRA_PC_SAVE_DIR` (default `pc-memcard/` next to where the game runs). |
| `vendor/tyra/pc/src/pc_pad.cpp` | `libpad` for the engine: an Xbox-style controller through GLFW's gamepad mapping, or the keyboard on pad 1. |
| `vendor/tyra/pc/src/pc_hw_shadow.cpp` | Maps plain memory at the PS2's fixed hardware addresses (EE and GS registers, VU memory, scratchpad), so a register write the engine still makes lands somewhere harmless, and runs a stand-in DMA controller that finishes every transfer the moment it starts (nothing reads them: the PC draws through the hooks). |
| `vendor/tyra/pc/src/ps2sdk_stubs.cpp` | Do-nothing versions of the ps2sdk calls the engine makes (IOP, SIF, DMA, threads), plus the IRX and VU program symbols. |
| `vendor/tyra/pc/shim/` | Host versions of four ps2sdk headers that only make sense on the EE (`tamtypes.h`, `debug.h`, `math3d.h`, `fastmath.h`). |
| `vendor/tyra/engine/inc/platform/pc.hpp` | The seam: the hooks the engine calls under `TYRA_PC` (`initWindow`, `beginFrame`, `endFrame`, `drawStaticBag`, `drawSprite`). |
| `vendor/tyra/engine/inc/platform/cycles.hpp` | The EE cycle counter (`mfc0 $9`) for both targets; on PC it is the host's steady clock at the same 294.912 MHz rate. |

Inside the engine, PS2-only inline assembly (VU0 macro mode, MMI, COP0) sits
behind `#if defined(_EE)` with a plain C++ version in the `#else` branch. The PS2
build defines `_EE` (`vendor/tyra/Makefile.base`), so it compiles exactly the
code it compiled before. This was checked by building the engine for PS2 with
and without the PC changes and comparing the machine code of all 199 object
files: the only differences are `__LINE__` numbers in assert messages.

The PC build reads ps2sdk's **headers** (for the types the engine's own headers
use, such as `packet2_t`) and links none of its code. It compiles with
`-fpermissive` because the engine stores pointers in 32-bit integers in a few
places, which a 64-bit PC compiler refuses by default. Those spots work today
only because the PC keeps them away from the paths that would use the pointer;
they are on the list to fix properly.

## Building and running

```sh
./setup.sh                      # once: fetches GLFW and stb into vendor/
cmake -S vendor/tyra/pc -B build-pc -DTYRA_PS2SDK=$PS2SDK
cmake --build build-pc -j
cd build-pc/hello-res && ../tyra-pc-hello
```

`TYRA_PS2SDK` is an installed ps2sdk (the TyraX toolchain's `ps2sdk` folder).
Without one, `-DTYRA_PS2SDK_SRC=<a ps2sdk git checkout>` reads the headers from
the source tree instead. On Linux, GLFW needs the X11 development packages
(`libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev`). Re-run the
`cmake -S` step after adding a source file: the file list is collected when
CMake configures.

### A game made with the editor

Build the project once the normal way (`tyrax-editor --build <project>`, or F5)
so its assets are baked into `bin/`, then point the PC build at it:

```sh
cmake -S vendor/tyra/pc -B build-pc -DTYRA_PS2SDK=$PS2SDK -DTYRA_PC_GAME=<project>
cmake --build build-pc -j
cd <project>/bin && <checkout>/build-pc/tyra-pc-game
```

The game's own sources compile unchanged: `src/` minus the host-only `src/vu*/`
folders, as the PS2 Makefile does. The PC build is optimised (`-O2`) but keeps
the asserts and `TYRA_LOG`, like a PS2 debug build.

Environment variables the PC build reads:

| Variable | Effect |
|---|---|
| `TYRA_PC_WIDTH`, `TYRA_PC_HEIGHT` | Window size (default 1280x720). A window wider than 3:2 switches the engine to widescreen. |
| `TYRA_PC_SCREENSHOT=path.png@N` | Saves frame N (default 120) as a PNG and exits. Frames are counted from the engine's start, so the first ~120 are the start-up banner. |
| `TYRA_PC_DEBUG=1` | Prints the first few static-pipeline draws. |
| `TYRA_PC_BAGDUMP=N` | Prints every static bag drawn in frame N with what it asks of the GS (texture, colours, env mapping, blend, depth). The first thing to read when the PC picture differs from PCSX2. |
| `TYRA_PC_SAVE_DIR` | Where memory card saves go (default `pc-memcard`). |

The sample also builds for PS2 with its own `Makefile`
(`vendor/tyra/pc/samples/hello/Makefile`, instructions inside).

## Controls

A controller is read through GLFW's gamepad mapping, Xbox layout: A = Cross,
B = Circle, X = Square, Y = Triangle, bumpers and triggers = L1/R1/L2/R2,
Back = Select, Start = Start, stick clicks = L3/R3.

Without a controller, the keyboard is pad 1:

| Key | PS2 button |
|---|---|
| Arrow keys | D-pad |
| W A S D | Left stick |
| I J K L | Right stick |
| Space / Backspace / R / E | Cross / Circle / Square / Triangle |
| 1 / 2 / 3 / 4 | L1 / L2 / R1 / R2 |
| Enter / Tab | Start / Select |
| F / G | L3 / R3 |

## Status

The showcase example, built for PC and compared with the same build in PCSX2
(`docs/img/pc-target-showcase.png`): the same scene, textures, reflections,
glows and HUD.

| Part | On PC |
|---|---|
| Frame loop, timing, the engine's start-up | Works |
| A game generated by the editor | Builds and runs (tested: a new third-person project, the showcase example) |
| Static pipeline: colours, textures (4/8/24/32-bit), directional lighting, depth test and depth-write modes, strips | Works |
| Env (matcap) reflection pass, additive and subtractive blending (glows, reflections) | Works |
| 2D: sprites, fonts, HUD | Works |
| Widescreen | Works (from the window shape) |
| Music and sound effects | Works (stream + 48 ADPCM voices, through miniaudio); SPU2 reverb not yet |
| Memory card saves | Works on a folder (built; not yet played through) |
| Controller and keyboard | Works (tested by build only; no person has played it yet) |
| Skinned meshes (dynamic pipeline) | Engine skinning maths compiles and runs; nothing draws it yet |
| Billboards, packed (quantized) meshes, fog, spot light and dynamic lights | Not yet |
| Post effects, BLSS, shadows, mirrors, particles | Not yet |
| Windows and macOS | Written for (the hardware shadow uses `VirtualAlloc` on Windows) but only Linux is tested |

Linux is the main PC target: the game is a native Linux program using OpenGL,
which every Linux graphics driver supports, the Steam Deck included.

Known PS2 note found along the way: the hello sample's plain
`StaticPipeline::render(mesh, options)` call draws on PC but shows only the
clear colour in PCSX2. That happens with or without the PC changes (the PS2
machine code is identical), and the editor's generated games use a different
route, so it is a separate engine issue to look at.

## Design rules

- **The Xbox target reuses this layer.** `vendor/tyra/xbox`
  ([docs/xbox-target.md](xbox-target.md)) compiles every file here except
  `pc_platform.cpp` and `pc_pad.cpp`, with `NXDK` defined: keep anything
  GLFW- or OpenGL-3.3-specific in those two files, and the rest portable to a
  32-bit, exception-free nxdk build.

- **The PS2 build does not change.** Every engine edit for the PC is either
  behind `TYRA_PC` or an `#if defined(_EE)` split whose PS2 half is the
  original code. Check it the way this page describes: build the engine for
  PS2 before and after, and compare the disassembly.
- **The PC renderer lives in `vendor/tyra/pc`**, not inside the PS2 renderer
  files. The engine calls it through `platform/pc.hpp` only.
- **Same assets, PS2 look by default.** The PC draws the same textures and
  vertex lighting at the window's resolution; no PC-only effects unless a
  project asks for them.
