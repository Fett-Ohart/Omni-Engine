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
| A Modern game's own mixer ([modern-sound.md](modern-sound.md)) | yes | through a second port; its sounds stay packed in memory until they are heard |
| Conversations | yes | |
| Controller: sticks, buttons | yes | rumble (`Pc::shake` in Modern games too: the small motor is only on or off, the large one has strengths) and real button pressure are written, not tried |
| Saves | saved, restarted, loaded | files beside the game, not `dev_hdd0/savedata`; the messages still say memory card (PS2) |
| Full-screen effects: bloom, colour grading, film grain, motion blur, depth of field, god rays, heat haze | yes | the PC's list (`pc_postfx.hpp`, [pc-target.md](pc-target.md) "Post effects"); the same picture as on PC |
| Smoother edges: 2x multisampling | yes | below; its cost on a real console is not measured |
| Split screen | yes | the picture matches the PC target's; played with one controller |
| Hardware shadow, two controllers | not tried | |
| A `.pkg` to install | installed and run in RPCS3, never on a real console | made by PSL1GHT's own tools |
| A project's own IOP jobs ([iop-compute.md](iop-compute.md)) | yes | on an SPU, from the same `iop/user_jobs.c`; example iop-compute |
| A project's own VU0 and VU1 programs ([vu-authoring.md](vu-authoring.md#on-other-systems)) | yes | on the SPUs, from the same C++; example vu-lab |
| The Modern look ([below](#the-modern-look)) | yes | drawn like the PC's; the list below says what is missing |
| The SPUs ([below](#the-spus)) | yes | grass and moving people; Modern only so far |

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
| `vendor/tyra/ps3/src/ps3_modern_speaker.cpp` | The same for a Modern game's mixer (`pc_modern_sound.*`), a port of its own. |
| `vendor/tyra/ps3/src/ps3_platform.cpp` | The seam's hooks on `ps3_gpu`, step by step as `pc_platform.cpp` does them in OpenGL. |
| `vendor/tyra/ps3/src/ps3_kernel.cpp` | The EE kernel's threads and semaphores as system calls. |
| `vendor/tyra/ps3/src/ps3_pad.cpp` | `libpad` from the PS3's controllers, with real button pressure and rumble. |
| `vendor/tyra/ps3/src/ps3_system.cpp` | Cycle counter (the time base scaled to 294.912 MHz), the game's folder, sleeping, free memory. |
| `vendor/tyra/ps3/shaders/` | Cg programs, compiled at build time by PSL1GHT's own `rsx-cgc` (NVIDIA's discontinued compiler is not needed) and linked in. |
| `vendor/tyra/ps3/shim/` | What the kit's libraries lack: `std::mutex`, `std::condition_variable`, `nanosleep`, `aligned_alloc`, `getcwd`, a few header names. |
| `vendor/tyra/ps3/cmake/ps2_registers.cmake` | Copies ps2sdk's register headers with each hardware address turned into a place in an ordinary array. |
| `vendor/tyra/ps3/src/ps3_modern*`, `shaders/ps3_m*` | The Modern look. |
| `vendor/tyra/ps3/src/ps3_spu.*`, `vendor/tyra/ps3/spu/` | Work for the SPUs. |
| `vendor/tyra/ps3/src/ps3_large.cpp` | `malloc` and its relatives: pieces of 512 KB or more get pages of their own from the system and give them back whole. In the C library's one heap a game that streams ended with 22 MB free and no 5 MB in a row. |
| `vendor/tyra/ps3/src/ps3_threads.cpp` | What `std::thread` and its relatives stand on. |
| Shared with PC | `pc_audio.cpp` (the mixer; the sound port is ours), `pc_memcard.cpp`, `ps2sdk_stubs.cpp`, `disc_map_pc.cpp`, `vu0_raytracer_pc.cpp`, `pc_postfx.hpp` (what the screen effects draw), `pc_modern_sound.*` and the file reading of `pc_modern_speaker.cpp`, `pc/shim/`. |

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
- **The system's way of going round the command buffer doesn't know calls.** It
  asks where the chip is reading to see whether the next piece is free, and
  takes a chip that is away at orders written ahead of time for one that is
  done. In a picture with more than 4 MB of orders it then wrote over some that
  were still to be read. `nextPiece` in `src/ps3_gpu.cpp` replaces it: each
  piece begins by writing its number where the processor can see it.
- **The kit's own start-up order matters.** libstdc++ opens `std::cout` before
  the kit has filled newlib's table of system calls, and the program stops
  before `main`. `src/ps3_early.c` fills it first.
- **The compiler thinks there is one thread.** GCC's homebrew build has no
  `std::thread`. `shim/bits/gthr-default.h` and `src/ps3_threads.cpp` put
  `std::thread`, `std::mutex`, `std::condition_variable` and `std::future` back
  on the system's own calls; a program that throws in several threads at once
  needs the linker's `--wrap=_Unwind_Find_FDE`, which `engine.cmake` gives it.
- **Fragment constants are slow on the RSX** (they are patched into the
  program), so everything a pixel needs is an interpolant, and each kind of bag
  has a program of its own instead of one program with switches.
  The Modern look has some eighty of them, and light and weather go to nearly
  all: `FragmentSide::set()` only keeps the numbers, and `use()` writes the ones
  that changed when a picture really draws with that program.
- **The C library's sines, powers and roundings are slow here.** They take
  numbers apart bit by bit, with a trip through memory each time.
  `src/ps3_math.cpp` takes in the Xbox 360's own, whose processor is much the
  same (`xbox360/src/x360_math.cpp`). The kit's sine of a double is only good to
  about 1e-11 and runs wild from about 1e9 on, so check them against a PC's.
- **There is no current folder.** `main` is wrapped at link time
  (`--wrap=main`) to read the program's own path; `FileUtils::fromCwd` builds
  on that. Do not open relative paths directly.
- **Memory** is 256 MB for the program and 256 MB for the graphics chip, and
  the main thread's stack is 1 MB at most.
- **`rename()` onto a file that is there** is refused by the console, so a game
  that keeps its last save as `.old` could save twice and never again.
  `renameHere` in `src/ps3_early.c` removes the file in the way first, as C
  programs expect. For a moment only the new file is there, under its old name.
- **A list in a loop that is never written.** GCC 13.2 for the PS3 can leave
  out the stores that fill a list such as `for (int b : {0, 1, 2})` inside
  another loop, once the list shares its place on the stack with some other
  passing value. The loop then runs over whatever lay there. In our game a body
  that went limp had a joint number of 0x3e7e6556, and the program ended the
  moment the hero fell. The PC compiler made no such mistake with the same code.
  `CMakeLists.txt` builds everything with `-fstack-reuse=none`, which gives each
  value a place of its own; the cost is a little more stack. Keep that flag in
  builds of your own.
- **"Access violation executing location" in RPCS3 is often a wrong read.** An
  address past 4 GB lands in the emulator's own table of programs, which it
  reports as a jump, at half the address (less 4 GB). Look at the registers for
  a number that makes twice the reported address before looking for a bad jump.
- **`printf` knows no `%zu`.** The kit's C library is older than it, and what
  follows is read from the wrong place. `engine.cmake` wraps `printf` and its
  relatives so that `z`, `t` and `j` work.
- **A large program needs `-mminimal-toc`** (programs built with
  `TYRA_PS3_APP` get it): the table every function finds its numbers in ends at
  64 KB, and past that the kit's own library reads somebody else's.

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

## The Modern look

`vendor/tyra/ps3/src/ps3_modern.cpp` answers the calls of
`vendor/tyra/pc/src/pc_modern.hpp` ([modern-view.md](modern-view.md)), so a
Modern program is built for the PS3 from the same sources: `omni-ps3-wander`
(the valley walk) is the PC's sample, and `-DTYRA_PS3_APP=<folder>` builds a
program kept elsewhere from its `CMakeLists.txt`. The numbers of the look are
the PC shaders'; change both.

There: the sun with three shadow maps, day and night, cel shading, painted
unevenness, shine, bumps and glow from pictures, people with joints, leaves,
land with paint, grass, water, brooks and falls (`Material::Stream`), the
moving sea and its beaches, lamps, fog, clouds, painted skies, stars and two
moons, panes and bottles (`Material::Clear`), mirrors, doorways and what still
water shows (`Scene::mirrors`), leaves that make way for the player (one by one), simpler shapes further away, soft
shade in corners, sun rays, beams, glow, outlines, places without daylight,
snow, wet ground and moss, old flagstones on paths, soft cards
(`Material::Haze`: smoke, sparks, drops, prints, leaves, moving pictures of
fire or splashes, bolts of lightning, veils of mist), the torn clouds of a storm
and lightning in them (`Scene::storm`, `flash`), rings where rain falls
(`Scene::rain`), grading, text and
flat pictures, windows that are glass by day (`Surface::room`), blur, the sun in
the lens, hot air and smear (`Scene::blur`, `flare`, `hot`, `heat`, `motion`),
light that comes back from lit things and eyes that get used to the light
(`bounce`, `adjust`), shadows of lamps and their light in the mist
(`lampShadows`, `beams`), leaving out what stands behind hills and walls
(`hide`), mud and wet fur (`Draw::mud`, `wet`),
soft fur (`Material::Fur`) and thin hair (`Surface::fine`), skies of another
world (`Scene::other`), rings on the water (`Scene::stirs`, `shore`), and Sharp Enough. Pictures packed as BC1 and BC3 are the chip's
own DXT1 and DXT5; BC7 blocks are put into those when they are loaded.

Not there yet: `Scene::depthFirst`, more than two samples a dot
(`Scene::edges`), and dirt joint by joint (`Draw::dirty`: the muddiest joint
says how muddy all of the body is). `Draw::aside` works except in the dark, in
rain and in snow.

What is done another way than on the PC, because the graphics chip is of 2005:

- The PC's card thinks up every blade of grass in every picture. Here blades
  are grown once, in square patches that stay where they are, and the chip
  makes their corners and sways them (`ps3_modern_grass.hpp`, `spu/grass.h`).
  A blade is stored once, in 28 bytes: the chip's frequency dividers hand it to
  each of its three or seven corners, and a list of corners to every blade.
  Seasons, snow, mud and drought change how it looks: patches are then grown
  anew a few at a time, and the old ones stand until the new ones are there.
- The sky of another world (`Scene::other`) is not worked out as a whole. The
  processor finds where each whirl, pillar, stack of plates and the ring stand
  (`ps3_modern_strange.hpp`), and the chip draws only their dots over the sky.
  The usual clouds are in the sky already, so whirls, plates and pillars stand
  before them, where the PC has them behind.
- Thin hair (`Surface::fine`) comes from a small picture made at the start, and
  a hair covers a dot or not; the PC shares a dot between hairs.
- Muddy and parched ground (`Scene::mud`, `parched`) is worked out in the same
  program as rain, snow and darkness, so dry land pays nothing for it.
  The PC takes a pattern of its own for where fields give way, the PS3 the one
  it already has in a picture: as much mud, in other places.
- Slow changes from one shape to the next (`Scene::fade`): the graphics chip
  leaves out dots by a pattern of its own (`Ps3Orders::WayOrder` in
  `ps3_orders.hpp`), 15 steps, so no program has to ask. Meanwhile both shapes
  are drawn, so it takes half as long a way as on a PC. Shadows, mirrors and what
  shiny things show change at once.
- What lies round the player (`Scene::around`, `ps3_modern_around.hpp`): six
  small pictures in one sheet instead of a cube, one of them new with every
  third picture and none while nothing shiny is in sight, and a second sheet an eighth as large for what is a little rough. At
  most 128 dots a side. Each reaches half a dot of the second sheet past its own
  edge, so that two neighbours know the same there and no seam shows. Only shiny things within 20 metres use the longer
  programs that look it up. The six views are drawn with the shapes meant for
  further away, and what would be a few dots wide stays out of them and of
  mirrors (`Eye::small`): in a village this work was four times that of the
  picture itself. Every five seconds a program prints which part of a picture
  takes how long and draws how much (`stage()` in `ps3_modern.cpp`).
- What the processors write for each picture (`TyraPs3::stream`) starts with
  1.5 MB for each of the two pictures under way and gets more pieces of 2 MB
  when a picture needs them. They are kept: a game pays for its own heaviest.
- A corner of a shape takes 20 bytes (`SmallVertex`): place and place in the
  picture are whole numbers of 16 bits, counted from the shape's middle in steps
  of a half of a half and so on of a metre, half a millimetre at most for a shape
  up to 31 m from its middle. The middle lies on such a step too, so pieces of
  the same size still meet. `uBox` and `uSheet` in `ps3_modern_vertex.cgh` say
  how to read them. Larger shapes, pictures repeated more than about 16 times
  within one shape, flat stand-ins and Xbox 360 keep plain numbers and 28 bytes
  (`CardVertex`). A shape with 16,384 corners or more that brings a tenth of them
  twice, as trees made of leaves do, keeps each once (`alikeCorners`, on Xbox 360
  too). The normal is one number of three parts (11, 11 and 10 bits). Which joints it hangs on is kept only for shapes that
  are drawn on joints. A shape with more than 60 joints, such as a large flag,
  is drawn in parts (`takeApart`): the chip has room for no more at once.
- A simpler shape for far away (`simplerShape()`) is drawn with the corners of
  the shape it came from and only has a list of its own, and shapes with the
  same corners have them once (`ps3_modern_share.hpp`). A game does nothing for
  it, except that the full shape comes to `makeMesh()` before the simpler ones.
- A shape or picture that finds the chip's own memory full stays in main
  memory, in blocks of 2 MB lent to the chip (`room()`). `moveHome` in
  `ps3_modern.cpp` looks at some of them with each picture and moves a megabyte
  or more over while 4 MB in a row stay free there. What finds no room yet, and
  what is meant for main memory (the orders, which the main processor writes,
  and grass), moves to earlier blocks, so that the last ones empty and go back
  to the program.
- The engine takes the chip's own memory whole and shares it out by itself
  (`room()`, and `cardRoom()` for what the chip draws into, in `ps3_gpu.cpp`).
  The kit's `rsxMemalign` keeps its list of what is free inside that memory,
  which the main processor reads at some 16 MB a second on a console; an
  emulator doesn't show it. After the first of them it has none left to give.
- `Material::Haze`: the PC thinks up every dot of a soft card in every picture.
  Here the kinds are painted once into one sheet, puffs in eight versions,
  flames in eight steps and veils (`Card::Wisp`) in four, and the main processor
  turns and lights each card as a whole (`ps3_modern_haze.hpp`). The sun's
  shadows don't fall on them. A `Card::Beam` is laid down twice, its colour and
  its white middle. A `Card::Sheet` shows its own picture with a program of its
  own (`ps3_m_sheet`), two frames of it mixed; one order draws all that follow
  one another out of the same picture. Pack a large one beforehand
  (`makePacked`, DXT1 or DXT5): 4096 x 4096 dots are 11 MB then, not 85.
- A storm's ceiling (`ps3_m_storm`) is laid over the usual sky, only while there
  is one. The PC works out the rings of rain for every dot; here 32 steps of
  them lie in one picture (`ps3_modern_rain.hpp`), and water, the sea and wet
  land each have a second program that looks there while it rains. Not here:
  water running down steep stone.
- Fog in banks (`Scene::banks`, `ps3_modern_banks.hpp`): whatever works out the
  air has a second program for it, in use only while there are banks. They are
  worked out for each corner, from numbers and not from a picture. A program may
  hold few numbers of its own on the Xbox 360, so some come as constants.
- Mirrors, doorways and water (`ps3_modern_mirror.hpp`): the PC's own code
  chooses which get a picture. What lies in front of a mirror isn't drawn
  because the surface takes the place of the near edge of the view; the PC's
  clip planes are not needed. One mirror or doorway may have a picture as large
  as the screen, the others half that, and one height of water at a time has
  one. That is 9 MB of graphics memory, taken when a scene first needs it. A
  rough mirror is softened with five looks at its picture, not with smaller ones.
- **Graphics memory held back.** What the chip draws into (the round mirrors, the
  water's mirror, the lamps' shadows, the lens) must be graphics memory. A game that has filled
  all of it before the first lamp is lit would have none left, so 18 MB
  (`kSheets` in `ps3_modern.cpp`) are kept free from the start and given out when
  such a sheet is first needed. If it still doesn't fit, that effect is left out
  and the log says so once.
- The lens (`ps3_m_blur`, `smear`, `flare`, `heat`): passes of their own between
  the 3D and the last one, so that a picture without them pays nothing. They
  take one more sheet of the screen's size, 3.6 MB, when a scene first asks.
  Blur looks at 12 spots, not 28; at most four fires tremble, not eight.
- Simpler shapes for far away (`makeSimpler`) take much memory and time to work
  out. Run the game on a PC first with `TYRA_PC_SIMPLER=<folder>`: what it works
  out is written there, a small file for each shape. Put those files in
  `simpler/` beside the PS3 program and it reads them; a shape without a file is
  still worked out on the console.
- A thing has at most eight lamps: the nearest ones, and of those it lies among,
  as land does, the ones nearest to the eye. Patches of grass that lamps reach
  have a program of their own (`ps3_m_night_grass.vcg`).
- People and animals (whatever is drawn on joints) take their simpler shapes at
  half the PC's distances, because the picture has half the lines, and in the
  last shadow map a shape two steps simpler (`choose` in `ps3_modern.cpp`).
- A far tree's flat picture (`makeStandIn`) has programs of its own
  (`ps3_m_stand*`, `STAND` in `ps3_modern_vertex.cgh`): the vertex program turns
  it to whoever looks and says which of the eight sides that is, once a corner.
  All of a kind go with one order (`drawStands` in `ps3_modern.cpp`,
  `ps3_m_stands` and `ps3_m_shadow_stands`): the chip starts the four corners
  again for each tree and reads its place and tint once for all four.
- `stream()` always gives out main memory and its offsets don't say so; those of
  `room()` do (`locationOf`). What reads from `stream()` must name
  `GCM_LOCATION_CELL`, or the chip reads its own memory at that place.
- What is let go of stays for three pictures, because the chip may still be
  reading it. After a jump to another place that can be all of the grass, twice;
  from 8 MB on the engine waits for the chip once and frees it at once
  (`sweep`). A shape that finds no room does the same and tries again
  (`cardMemory`), and `room()` borrows 1 MB of main memory where 2 MB in a row
  can't be had.
- An SPU sends its last piece rounded up to 16 bytes. Whatever it writes into
  needs room for that (`growPatch` in `ps3_modern_grass.hpp`).
- Pictures that are all white and only more or less solid (letters, leaves) are
  kept as one byte a dot, those with only red and green as two. `makeTexture`
  sees that by itself, and nothing is lost.
- Numbers that are the same for a whole picture are written into the fragment
  programs once a picture; air, lamps and wind are worked out for each corner.
  A large sheet, such as water, needs one every 30 metres or so.
  How far off a spot is comes from the corners too and is too long in between, so
  wide flat things (water, sea, mirrors, panes) work out the way to the eye for
  every dot: `normalize(uEye.xyz - world.xyz)`, not `/ world.w`.
- The chip has no cheap way to skip part of a fragment program, so the dark,
  the weather and moss are in programs of their own (`ps3_m_special*.fcg`), and
  only what is touched by them is drawn with those: `Scene::dark` is asked for
  each thing (`markDark` in `ps3_modern_orders.hpp`). The 8 nearest dark balls
  and the 4 nearest roofs count.
- The puffs of tall clouds (`Scene::heaps`) are a picture made once
  (`ps3_modern_sky.hpp`), not worked out for every dot.
- Light is kept squeezed into 8 bits a colour until the last pass.
- With `renderScale` under 1 the 3D uses the upper left part of the picture. All
  passes work at that size, and the very last spreads the picture out and
  sharpens it (`ps3_m_sharp.fcg`): FSR asks for more than this chip can spare.
- Sharp Enough aims at two things here (`Aim` in `ps3_modern_pace.hpp`). For 60 a
  second it goes down to 85% at most. When that won't do, the size comes back and
  goes down again only to stay above 30: to 75%, or to 60% where smaller has
  been seen to help. `Scene::leastScale` can ask for more, not for less.
- Lamps are worked out for each corner, so their shadows are taken off afterwards
  (`ps3_modern_lamps.hpp`): a pass at half size works out which part of all light
  on a spot comes from lamps that can't see it. Four lamps have shadows, not
  eight, in boxes of 256 dots a side: 3 MB, taken when a scene first asks.
  Whatever glows by itself keeps its glow. Lamplight in the mist has no shadows.
- Rings on the water are the PC's, in a square half as wide: 9 m to each side of
  the player (`ps3_modern_rings.hpp`).
- Hair is looked up in a picture made at the start that says how high it stands in
  each spot (`ps3_modern_fur.hpp`); the PC looks for the nearest locks round every
  dot. Ten layers at most, not eighteen, and only on what has joints.
- Boats stay dry (`Scene::hulls`) because a lid that only has depth is drawn over
  the opening of each before the water (`drawLids`); the PC asks every dot of water.
- What stands behind something is found with the PC's own little depth picture at
  160 x 90 dots (`ps3_modern_hide.hpp`), from the largest hiders in view and
  no more than 3000 of their triangles. People are left out by it too, which the
  PC doesn't do: here they cost the most.
- Letters under 28 dots start on a whole dot and aren't smoothed sideways, or
  they look smeared with 720 lines.

**Numbers in a vertex program have a place too.** Rows, tint and joints are
pinned (`C252`, `C255`, `C256` in `ps3_modern_vertex.cgh`) so that the orders
that fill them are the same for every program. In a program that doesn't use
one of those, the compiler puts numbers of its own there: writing a tint into
the shadow program changed its 1.0 and threw shadows to the wrong place.
`rsx-cgc -profile rsx_vp <file>` prints them as `#const`.

**The shader compiler can mix values up.** In programs of a few hundred steps
`rsx-cgc` has put one value over another without a word: the ground was black
where the sun shone, but only in the programs for the dark, snow and rain.
`tools/ps3/run-shader.py` works the compiled programs out on the computer and
holds each of them against the ordinary program it is made from. Run it
after every change to a shader; when one differs, work the values out in
another order until it doesn't. Listings of PSL1GHT before `a6ddaea` name the
wrong registers, so `tools/ps3/setup.sh` takes that version.
`tools/ps3/check-builtins.py` holds the compiler's own functions against plain
maths, 173 small programs. One fault is known: `(a > b) ? a : b` straight into the
finished colour loses its second half. `run-shader.py` looks for that in all our
programs.

## Smaller files for the PS3

A PS3 has 256 MB for pictures and shapes. `tools/ps3/pack-assets.sh <files>
<output folder>` makes a second copy of a Modern game's files for it and leaves
the originals alone: pictures become `.dds` files in DXT1, or DXT5 where they are
see-through, an eighth or a quarter of the size in memory, and hardly to be told
from the originals. Pictures inside a `.glb` are written beside it. They keep
their full size; `--most 1024` makes larger ones smaller. It runs again quickly,
because only what has changed is packed. The game reads the `.dds` files with
`Modern::makePacked`. Shapes for far away come from a PC run
(`TYRA_PC_SIMPLER`, see "The Modern look").


## A whole Modern game

`tools/ps3/build-modern.sh SOURCES PROGRAM FILES OUT` does it all in one go for a
Modern game with a `CMakeLists.txt` of its own: it builds the program, packs the
game's files into OUT with `pack-assets.sh` (the originals stay as they are) and
puts the program beside them. `--simpler FOLDER` adds the shapes for far away,
`--most 1024` makes large pictures smaller, `--disc "TITLE" OMNI00001` lays a disc
out as well. OUT is only written to when it is new, empty or its own. A project of
the editor needs none of this: *Build > Build for PS3* does it.
## The SPUs

The Cell has six small processors for a game (SPUs) beside its main one. Each
has 256 KB of memory of its own and fetches what it needs. Work that can be cut
into pieces is handed to them as jobs: `vendor/tyra/ps3/spu/` is the program that
runs on all six, `src/ps3_spu.*` the main processor's side.

Jobs stand in one line, and an SPU that is free takes the one in front. The
line's numbers are 128 bytes in main memory, which an SPU can change in one
indivisible step (`getllar`, `putllc`); without work it sleeps until they change.

```cpp
namespace Spu = TyraPs3::Spu;
if (!Spu::takes(OmniSpu::kGrass)) return doItHere();   // no SPUs, or switched off
Spu::Batch batch;
Spu::Job& job = Spu::blank();
job.a[0] = Spu::at(patch);                             // 28 numbers of your own
Spu::post(OmniSpu::kGrass, OmniSpu::kGrow, batch);
Spu::wait(batch);
```

| Job | What it does |
|---|---|
| `kGrow` | Grows one patch of grass into a place of its own; it then moves into memory of just its size. |
| `kPose` | Moves the joints of up to 16 bodies. |
| `kOwn` | One of the game's own jobs, or a share of the work of its VU0 and VU1 programs (`spu/own.cpp`). |

**A project's own jobs.** With *IOP compute* on ([iop-compute.md](iop-compute.md))
a project has jobs in C in `iop/user_jobs.c`, for the PS2's second processor.
*Build for PS3* compiles the same file for the SPUs and puts
`src/ps3_own_jobs.cpp.in` in the place of the PS2's `txiop.gen.cpp`: `call()`,
`submit()` and `poll()` work as they do there. `available()` is
false without SPUs, and the game does the work itself. `info()` gives the SPU's
times under the IOP's names; floats are no trouble here.

**Its VU0 and VU1 programs.** What a project has in `src/vu/` and `src/vu0/`
([vu-authoring.md](vu-authoring.md#on-other-systems)) runs on the SPUs as well.
`vu0_jobs.cmake` finds the C++ functions the generator wrote, compiles their
files for the SPUs and lists them in two small files, `vu0_bodies.cpp` for the
SPUs and `ps3_vu0_jobs.cpp` for the game, which shares the elements out.
Each SPU works through its share a batch at a time, fetching the next while it
works. Those files are compiled without `-ffast-math`, which would undo the VU's
way to round down.

To add one: a name in `Work` (`spu/omni_spu.h`), a function in `spu/*.cpp`, its
line in `kRuns` (`spu/main.cpp`), and the same work for the main processor. Keep
the working lines in a header both can use, as `spu/grass.h` and
`pc/src/pc_modern_crowd.hpp` do. A job's room is `roomFor<T>()`, shared by all;
`static` things that need a constructor do not work there.

**Switches for tests**, in `environment.txt` beside the program:

| | |
|---|---|
| `TYRA_PS3_FPS=1` | Pictures a second in the top right corner, green from 30 up and orange below, in both looks. Leave it out for clean pictures. |
| `TYRA_PS3_MEMORY=1` | Every ten seconds, what the graphics chip's memory holds: pictures by size, shapes with the largest of them, joints, grass, and what is let go of but may still be read. |
| `TYRA_PS3_SPUS=0` | Off: the main processor does everything. 1 to 6: so many. |
| `TYRA_PS3_PROVE=1` | Everything is worked out a second time by the main processor, and what differs is printed. |

Every five seconds a program prints what the SPUs did and how long the main
processor waited for them (`Spu::tellReport`). `-DTYRA_PS3_SPU=OFF`, or a kit
without `spu-gcc`, builds a program without them. `omni-ps3-spu` tests them by
themselves.

**An add-on.** `-DTYRA_PS3_ADDON=<folder>` reads `addon.cmake` from a folder kept
elsewhere, which may put sources of its own in the place of the engine's. Nothing
in the engine needs one.

**Sources.** Written from public ones only: IBM's published documents (*Cell
Broadband Engine Architecture*, *Cell Broadband Engine Programming Handbook*,
*SPU C/C++ Language Extensions*) and the headers, libraries and samples of
PSL1GHT.

## Licences, and selling a game

What ends up inside a PS3 build, read from the link line and from each
component's own licence text on 2026-12-22. None of them asks for a game's
source, and none forbids charging for it. What they ask for is their notice:
keep the texts in the `THIRD-PARTY-NOTICES.txt` beside the game (or in its
credits). This is a reading of the licences, not legal advice.

| Part | Licence | In a paid, closed game | What it asks for |
| --- | --- | --- | --- |
| Tyra engine, TyraX and Omni changes | Apache 2.0 | Yes | Licence text, `NOTICE`, changed files marked |
| Generated game code | the template exception (`LICENSE-EXCEPTION.md`) | Yes | Nothing |
| PSL1GHT: graphics, pads, sound, system calls, start code | MIT | Yes | Notice |
| PSL1GHT's `nv40.h` (names of the graphics chip's registers) | MIT style, nouveau project | Yes | Notice |
| PSL1GHT's `simdmath` (only if a game includes it; the engine doesn't) | BSD, 3 clauses | Yes | Notice; no use of the holder's name to promote |
| newlib 1.20 and libgloss, the C library, both processors | BSD and MIT style, many holders | Yes | Notice (`COPYING.NEWLIB`, `COPYING.LIBGLOSS`) |
| libstdc++ and libgcc, both processors | GPL 3 with the GCC Runtime Library Exception | Yes | Nothing, as long as the compiler is GCC itself (patched for the console or not) |
| zlib | zlib | Yes | Don't claim to have written it |
| libpng | libpng 2 | Yes | The same |
| stb, miniaudio | MIT / MIT-0 or public domain | Yes | Nothing, if public domain is chosen |
| cgltf, meshoptimizer | MIT | Yes | Notice |
| Lua (only with plugins) | MIT | Yes | Notice |
| Geist letters | SIL OFL 1.1 | Yes | Licence text; the font isn't sold by itself |
| PS2SDK headers (type names only) | AFL 2.0 | Yes | Notice |

A game adds its own: a physics library such as Jolt and a path finder such as
Recast are MIT and zlib, which allow it too. **Sounds, pictures, models and
recordings need the same check one by one**; that is where a non-commercial
licence hides most easily.

Used to make a build but not inside it: GCC and binutils (GPL), `rsx-cgc`
(NVIDIA's permissive Cg licence and Apache 2.0) and the packers. They can be used
for a paid game; only passing on the tools themselves brings their terms along.

Not covered by any of the above:

- **The emulator.** RPCS3 is GPL 2. Pointing players to it costs nothing;
  shipping it along with a game means shipping its source as well. Sony's
  firmware may not be shipped at all.
- **Names and marks.** Without Sony's licence a game can't carry PlayStation
  logos or look like an official release. Saying in plain words what it runs on
  is a different matter, and worth a lawyer's look before a first sale.
- **Shops.** Each has its own rules about homebrew for consoles.

## Rules for the repository

Nothing of Sony's goes in: no firmware, no keys, no SDK, no headers from it.
RPCS3 wants the console's firmware for most games; each person downloads that
from Sony themselves.
