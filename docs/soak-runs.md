# Soak runs

A soak run leaves a game playing itself for hours to catch what short tests
miss: slow memory leaks, rare crashes, hangs and frame-time spikes. The game
drives itself with an autopilot written as ordinary game code. The platform
layer writes down what happened. This page covers the platform half: how to
start a run, what the log says and how its numbers compare across targets.

## Starting one (PC)

```sh
cd <project>/bin
TYRAX_SOAK=1234 ../../path/to/build-pc/tyra-pc-game     # fixed seed
TYRAX_SOAK=random ../../path/to/build-pc/tyra-pc-game   # seed picked and logged
```

On a machine with no display, wrap it in `xvfb-run -a`. The game needs no
controller or keyboard, and nothing has to have focus.

| Variable | Meaning |
|---|---|
| `TYRAX_SOAK` | Turns the run on: a seed number, or `random` |
| `TYRAX_SOAK_LOG` | Log file (default `soak.log` in the working folder) |
| `TYRAX_SOAK_HANG` | Seconds without a finished frame before `SOAK HANG` (default 5) |
| `TYRAX_SOAK_SELFTEST` | `hang` or `crash` at frame 120, to check those lines on a new machine |
| `TYRAX_PS2_ELF` | The PS2 ELF the memory figure reads (default: the `.elf` in the working folder) |

The run starts before `main()`, so a crash during the game's own start-up is
caught too.

## Game code

`#include "platform/soak.hpp"`:

```cpp
if (Tyra::Soak::active()) {
  autopilot.seed(Tyra::Soak::seed());
}
Tyra::Soak::log("SOAK door 12 opened");   // a line in the log
Tyra::Soak::start(seedFromSetting);       // start from a setting instead
```

On PC, `TYRAX_SOAK` wins over `start()`. On PS2 and Xbox, `soak.hpp` is
header-only for now: `start()` turns the run on and `log()` prints to the
console (PCSX2's emulog, or ps2link). The PS2 build's machine code does not
change unless a game calls these functions.

## The log

Everything the game prints goes to the console and to the log, in order.
That includes the generated game's PROFILE line, once per 50 frames, when the
project's profiler is on (Debug profile, "Show profiler"). The platform adds:

```
SOAK START seed 42 (TYRAX_SOAK) at 2026-12-20 22:41:04, PS2 image 5.72 MB
LOG: PROFILE FRAME 16.66 SCENE 2.85 HL 0.00 PART 0.00 CLOTH 0.00 MEM 20.1/32 WORST 17.61
SOAK min 1 mem 18.0 worst 21.73 frames 3599
SOAK HANG frame 120: no frame for 2.1 s
SOAK RESUMED frame 125 after 4.1 s
SOAK CRASH SIGSEGV (11) frame 120
/path/tyra-pc-game(_ZN4Tyra8Platform2Pc9soakFrameEv+0x1f3)[0x55ae8ebecf33]
...
```

- `SOAK min N` comes once a minute. `mem` is in MB, counted the PS2's way
  (below). `worst` is the slowest frame of that minute in ms, by the wall
  clock. `frames` is how many frames finished in that minute.
- `SOAK HANG` comes from a watchdog thread when no frame has finished for the
  hang limit. `SOAK RESUMED` follows if the game comes back.
- `SOAK CRASH` names the signal (or `uncaught exception`) and the frame, then
  a backtrace. On Linux the game is linked with `-rdynamic`, so the backtrace
  names the game's own functions. `c++filt` turns them into readable names.

## Memory, the same way on both

The PS2's MEM is 32 MB minus what `Info::getFreeRAMBytes` finds free. That
covers the kernel's first MB, the ELF image (code, data, bss), the heap in
use and the 128 KB stack. On PC, `Info::getFreeRAMBytes` counts the same
parts:

- the PS2 ELF's own image: the end of its loaded segments, read from the
  `.elf` next to the PC game;
- what the heap has grown by since before `main()`, minus what opening the
  window and the OpenGL context took (GLFW's and the driver's own memory);
- the 128 KB stack.

So the HUD's MEM and the PROFILE line's MEM use the same rule on both
targets. Growth over hours means the same thing on both. The absolute
numbers do not match: in Lucid's lighting room the PC reads about 21 MB where
PCSX2 reads about 29 MB. The PS2-only buffers (VU1 packets, stamp records)
do not exist on PC, and a software GL driver keeps texture copies in the heap.
Use the PC for trends and leaks. Use PCSX2 for the budget.

## Xbox

`pc_soak.cpp` is left out of the Xbox build (POSIX signals and pipes). The
Xbox uses the header-only half until it gets its own.
