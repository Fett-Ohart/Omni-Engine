# The Xbox target (proof of concept)

The Xbox target builds the in-tree Tyra engine for the original Microsoft
Xbox (2001), so a game made for the PS2 can also ship as an Xbox disc. It uses
[nxdk](https://github.com/XboxDev/nxdk), the open-source Xbox toolchain, and
never Microsoft's XDK. It is a **proof of concept**: the engine and the PC
target's hello sample compile, link and pack into a bootable Xbox ISO.
Booting it in xemu is the next step (xemu needs a BIOS dumped from a real
Xbox). What runs and what is still missing is in [Status](#status).

The PS2 stays the reference. As with the [PC target](pc-target.md), the Xbox
work must not change a byte of what the PS2 build produces.

## How it fits

The Xbox is the PC target's close cousin. It runs the same engine sources
through the same seam (`platform/pc.hpp`: `initWindow`, `beginFrame`,
`endFrame`, `drawStaticBag`, `drawSprite`). The Xbox build defines `TYRA_PC`
**and** `TYRA_XBOX`, reuses every PC stand-in that does not touch a window or
a GPU, and puts only the console-specific parts in `vendor/tyra/xbox`:

| File | What it does |
|---|---|
| `vendor/tyra/xbox/CMakeLists.txt` | Builds the engine, the shared PC layer and this folder into `tyra_xbox`, links the sample, then runs nxdk's `cxbe` (EXE to XBE) and `extract-xiso` (folder to ISO). `tyra_xbox_game()` does this for any game. |
| `vendor/tyra/xbox/src/xbox_platform.cpp` | The seam's hooks on **pbGL** (OpenGL 1.x over nxdk's pbkit, the NV2A GPU's command layer): 640x480 video mode, clear and flip, the static pipeline's draw and 2D sprites. pbGL has no shaders, so the matrices go to the GPU's fixed transform unit and the VU1 lighting macro runs on the CPU into per-vertex colours. The GS's "texel x colour / 128" is the texture combiner at 2x. |
| `vendor/tyra/xbox/src/xbox_pad.cpp` | `libpad` from the Xbox controllers through nxdk's SDL2: controller 1 is port 0, controller 2 is port 1, and trigger travel is passed on as L2/R2 pressure. |
| `vendor/tyra/xbox/src/xbox_system.cpp` | The console: the cycle counter (performance counter scaled to the EE's 294.912 MHz), `nanosleep`, `memalign`, `getcwd` (`D:\`, the disc), a small `open`/`read`/`write` layer for memory-card saves, mounting `E:` (the hard disk), free RAM, thread exit. It is the one file that includes `<windows.h>`. |
| `vendor/tyra/xbox/shim/` | `xbox_compat.h` (included before every source: the POSIX calls above, and the PS2-vs-Win32 `CreateThread`/`ExitThread`/`GetThreadId` names kept apart), plus `syslimits.h`, `memory.h`, `fcntl.h` and `sys/stat.h`. |
| Shared with PC, unchanged in behaviour | `pc_kernel.cpp` (threads, semaphores), `pc_memcard.cpp` (saves, here in `E:\UDATA\54595258`), `pc_hw_shadow.cpp`, `ps2sdk_stubs.cpp`, `pc_audio.cpp` (miniaudio, silent device for now), `disc_map_pc.cpp`, `vu0_raytracer_pc.cpp`, `pc/shim/`. |

The Xbox is a 32-bit x86 machine (733 MHz Pentium III, 64 MB shared RAM, an
NV2A GPU of the GeForce 3 family). Being 32-bit, the engine's pointer-in-`u32`
spots that need `-fpermissive` on a 64-bit PC are harmless here.

nxdk compiles with clang for the Windows-style i386 target. That brought a few
portable engine edits, all checked to leave the PS2 machine code identical:

- `float x[4] alignas(16)` (alignas after an array name) is now written
  `alignas(16) float x[4]`. Clang rejects the old order; GCC reads both the same.
- `alignas(16) M4x4` is `TYRA_M4X4_ALIGN16 M4x4`. An M4x4 is 64-byte aligned,
  so a weaker alignas is ill-formed: clang refuses it, while GCC accepts it
  and really lays the object out at 16. The macro keeps that on GCC.
- nxdk's libc++ has no iostreams and its libc no `mallinfo`, so the start-up
  banner's console text and `Info::getFreeRAMBytes` have NXDK branches.
- The MSVC-style C++ ABI puts a variable's type into its symbol name, so the
  VU program stand-ins in `ps2sdk_stubs.cpp` match the engine's declarations
  exactly under NXDK.

## Building

```sh
tools/xbox/setup.sh             # once: nxdk, pbGL and ps2sdk headers, pinned
export NXDK_DIR=~/.config/tyra-editor/toolchain/xbox/nxdk PATH=$NXDK_DIR/bin:$PATH
cmake -S vendor/tyra/xbox -B build-xbox \
      -DCMAKE_TOOLCHAIN_FILE=$NXDK_DIR/share/toolchain-nxdk.cmake \
      -DTYRA_PS2SDK_SRC=~/.config/tyra-editor/toolchain/xbox/ps2sdk \
      -DTYRA_PBGL=~/.config/tyra-editor/toolchain/xbox/pbgl
cmake --build build-xbox -j
```

The host needs `git make cmake clang lld llvm bison flex`. A clean build
takes under a minute on eight cores. The result is `build-xbox/tyra-xbox-hello.iso`,
with `build-xbox/tyra-xbox-hello-disc/` (the XBE and the game files) next to it.
`-DTYRA_XBOX_GAME=<project>` builds an editor project the same way, from its
`bin/` folder (build the project for PS2 first so its assets are baked).

To run it: xemu (`flatpak install flathub app.xemu.xemu`) with an MCPX boot ROM,
a flash BIOS and a hard-disk image, then *Machine > Load Disc* the ISO. The
BIOS files must come from a console you own and never go into this repository.
A modded Xbox runs the same ISO or the `-disc` folder.

## Status

| Part | On Xbox |
|---|---|
| Engine, PC layer, hello sample: compile and link with nxdk | Works (2.7 MB XBE) |
| Bootable ISO from the build | Works (made; not yet booted) |
| Video mode, clear, flip, static pipeline (colours, textures, directional lighting, depth modes, strips, env pass, add/sub blending), sprites | Written; waiting on a first boot |
| Controllers | Written (SDL2); face-button pressure not yet read |
| Memory card saves on the hard disk | Written; not yet run |
| Audio | Silent (the PC's miniaudio stand-in on its null device) |
| Skinned meshes, fog, extra lights, billboards, packed meshes, post FX, shadows | Not yet (follows the PC target's order) |

## Plan from here

1. **First boot in xemu** of the hello sample, a screenshot next to the PC one.
2. **A generated game** (the showcase example), as the PC target did.
3. **Sound**: an SDL2 audio device under the shared miniaudio mixer.
4. **Real pressure buttons.** The Xbox's A, B, X, Y, Black and White are
   analog like the DualShock 2's, but SDL reports them as on/off. Read the
   controller's own report (nxdk's XID driver) so pressure features carry over.
5. **Shader path.** pbGL is fixed function. The NV2A has vertex programs
   (nxdk compiles Cg for them) and register combiners, which can take over the
   lighting from the CPU and add the PC's per-pixel effects. pbkit can do this
   directly once the fixed-function path is proven.
6. **Shared features**, built once for every target:
   - *Button prompts per platform*: the game asks the engine which button set
     it runs on (PS2, Xbox, PC keyboard, PC pad) and shows prompts and
     controller pictures drawn for the project, never copied.
   - *Optional hard-drive install / cache*: a file layer under the engine's
     loaders (including the sliced `.tmdl` streaming) that reads a complete
     hard-disk copy when one is there, and the disc otherwise; a game menu
     option to install, with a free-space check. The Xbox installs to `E:`;
     the PS2 caches to its HDD. The game always runs fully from the disc.

Risks: pbGL is young (no non-power-of-two textures, partial GL), so a gap may
mean drawing through pbkit directly. xemu is more lenient than the console, so
real hardware has the last word. 64 MB is shared by CPU and GPU, which is
more than the PS2's 32 + 4 MB but needs watching once textures are kept at higher
resolution.
