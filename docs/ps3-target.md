# The PS3 target (experiment)

The PS3 target builds the in-tree Tyra engine for the PlayStation 3 with
[ps3toolchain](https://github.com/ps3dev/ps3toolchain) and
[PSL1GHT](https://github.com/ps3dev/PSL1GHT), the open-source homebrew kit, and
never Sony's SDK. It is an **experiment**: see [Status](#status) for what has
run and what has only been compiled. The editor does not know this target yet.

The PS2 stays the reference. As with the [PC](pc-target.md) and
[Xbox](xbox-target.md) targets, the PS3 work must not change what the PS2
build produces.

## Status

STATUS_TABLE

## Building

```sh
tools/ps3/setup.sh          # once; an hour or two: it compiles the kit
```

It prints the lines to build with. Without `TYRA_PS2SDK_SRC`, `TYRA_PS3_PNG`
and `TYRA_PS3_ZLIB` only the two samples that do not use the engine are built.
Every program ends up in a folder of its own, `<build>/<program>-ps3/`: the
`.self` and, beside it, the game's files. In RPCS3 use *File > Boot (S)ELF*.

| Program | What it is |
|---|---|
| `omni-ps3-cube` | A lit, textured cube drawn with the RSX layer alone. When it runs and a game does not, the fault is above that layer. |
| `omni-ps3-party` | The cube bursts into confetti under fireworks, with sound: thousands of moving pieces, additive drawing, the sound port. Cross bursts it, Circle sends up a rocket, the left stick turns the view, Start ends it. |
| `omni-ps3-hello` | The PC target's `hello` sample, unchanged: the engine's static pipeline, models, a PNG texture, lighting. |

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
| Shared with PC | `pc_audio.cpp` (the mixer; the sound port is ours), `pc_memcard.cpp`, `ps2sdk_stubs.cpp`, `disc_map_pc.cpp`, `vu0_raytracer_pc.cpp`, `pc/shim/`. |

## What is different on this console

- **The big end comes first.** Every baked file is little-endian. The loaders
  call `Platform::fromFile4` / `fromFile2` (`platform/file_order.hpp`) after
  copying numbers out of a file; on every other system those are empty. A new
  loader, or a new field in an old one, needs them too. Textures are bytes and
  need nothing.
- **The PS2's register addresses are the game's own memory here.** PC and Xbox
  map plain memory at `0x10000000`; a PS3 program's data is loaded there. Use
  ps2sdk's names (`GS_REG_CSR`), never a bare address.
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

## Rules for the repository

Nothing of Sony's goes in: no firmware, no keys, no SDK, no headers from it.
RPCS3 wants the console's firmware for most games; each person downloads that
from Sony themselves.
