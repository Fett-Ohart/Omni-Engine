# The PC target (prototype)

The PC target builds the in-tree Tyra engine for Windows, Linux and macOS, so
the same game code can run in a PC window as well as on a PS2. It is a
**prototype**, and a working one: a game the editor generates builds and runs
on PC - its 3D world, reflections and glows, HUD and text, music and sound
effects, controller and keyboard, and memory card saves. What is still missing
is in [Status](#status). It is a native program on every PC system: no
emulator, Wine or Proton anywhere.

![The showcase example built for PC: the tiled garden, the turquoise pool, glowing lamp posts and the domed observatory, with the HUD's FPS line and the on-screen hint](img/pc-target-showcase.png)

To push the PC side past PS2-sized models and textures, see
[Modern assets on the PC target](pc-modern-assets.md).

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
| `vendor/tyra/pc/src/pc_platform.cpp` | The window (GLFW, OpenGL 3.3 core), frame begin/end, 60 Hz pacing, and the static pipeline's draw: one OpenGL draw per bag, with the same lighting maths as the VU1 programs (directional lights, the dynamic spot and point lights with their cone and falloff, GS fog, per-texture repeat or clamp). The shadow mask (`RendererCoreAlphaMask`) runs on the stencil buffer, and `ps2_screenshot` (the game's own screenshot) reads a copy of the last frame. |
| `vendor/tyra/pc/src/pc_kernel.cpp` | The EE kernel's threads and semaphores on real host threads, so the engine's helper threads (music streamer, audio feed) run unchanged. |
| `vendor/tyra/pc/src/pc_audio.cpp` | `audsrv` on the sound card through miniaudio: the PCM music stream with its fill-buffer callback, and 48 voices playing SPU2 ADPCM samples (decoded when loaded), mixed at 48 kHz. No sound card: a silent device keeps the same timing. |
| `vendor/tyra/pc/src/pc_modern_sound.cpp`, `pc_modern_speaker.cpp` | The mixer of a Modern game, beside `audsrv` and only in the Vulkan build ([Sound in a Modern game](modern-sound.md)). |
| `vendor/tyra/pc/src/pc_memcard.cpp` | `libmc` on a folder: saves are ordinary files under `$TYRA_PC_SAVE_DIR` (default `pc-memcard/` next to where the game runs). |
| `vendor/tyra/pc/plugins/` | Plugins: folders with a Lua script that a PC game loads when it starts ([Plugins for your game](plugins-for-games.md)). `-DTYRA_PC_PLUGINS=OFF` leaves them out; the environment variable `TYRA_PC_PLUGINS` names another plugins folder. |
| `vendor/tyra/pc/src/pc_pad.cpp` | `libpad` for the engine: an Xbox-style controller through GLFW's gamepad mapping, or the keyboard on pad 1. |
| `vendor/tyra/pc/src/pc_hw_shadow.cpp` | Maps plain memory at the PS2's fixed hardware addresses (EE and GS registers, VU memory, scratchpad), so a register write the engine still makes lands somewhere harmless, and runs a stand-in DMA controller that finishes every transfer the moment it starts (nothing reads them: the PC draws through the hooks). |
| `vendor/tyra/pc/src/ps2sdk_stubs.cpp` | Do-nothing versions of the ps2sdk calls the engine makes (IOP, SIF, DMA, threads), plus the IRX and VU program symbols. |
| `vendor/tyra/pc/shim/` | Host versions of four ps2sdk headers that only make sense on the EE (`tamtypes.h`, `debug.h`, `math3d.h`, `fastmath.h`). |
| `vendor/tyra/engine/inc/platform/pc.hpp` | The seam: the hooks the engine calls under `TYRA_PC` (`initWindow`, `beginFrame`, `endFrame`, `drawStaticBag`, `drawSprite`, `alphaMask`). `StaPipCore::renderNow` calls `pcRender`, which picks the lights the VU1 programs would add (`pickDynLight`, the extra light passes) and hands them to `drawStaticBag`. Because the hook sits in `renderNow`, the PS2's frame recording and deferral run unchanged on PC, so each bag is drawn at the moment the PS2 would build it. |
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
| `TYRA_PC_FULLSCREEN=1` | Full screen on the main monitor at its own resolution (overrides the size above). |
| `TYRA_PC_TITLE` | Window title (default `TyraX Omni (PC)`). |
| `TYRA_PC_SCREENSHOT=path.png@N` | Saves frame N (default 120) as a PNG and exits. A `%` in the name (`p%.png@N`) saves every frame up to N, numbered. Frames are counted from the engine's start, so the first ~120 are the start-up banner. |
| `TYRA_PC_SIMPLER=folder` | Writes every simpler shape for far away that the modern look works out into that folder, for a PS3 build to read ([ps3-target.md](ps3-target.md)). |
| `TYRA_PC_DEBUG=1` | Prints the first few static-pipeline draws. |
| `TYRA_PC_BAGDUMP=N` | Prints every static bag drawn in frame N with what it asks of the GS (texture, colours, env mapping, blend, depth, shadow-mask gate) and the dynamic lights it gets. The first thing to read when the PC picture differs from PCSX2. |
| `TYRA_PC_SAVE_DIR` | Where memory card saves go (default `pc-memcard`). |

The sample also builds for PS2 with its own `Makefile`
(`vendor/tyra/pc/samples/hello/Makefile`, instructions inside).

### The Vulkan build

`-DTYRA_PC_VULKAN=ON` swaps the OpenGL backend (`pc_platform.cpp`) for a
Vulkan 1.3 one (`pc_platform_vk.cpp`). Off, the default, nothing changes. It
needs the Vulkan loader and headers and `glslangValidator`
(`libvulkan-dev glslang-tools`). `TYRA_PC_VK_VALIDATE=1` turns on the
validation layers.

- **The PS2 look** goes through the same seam (`platform/pc.hpp`), so a game
  made with the editor runs unchanged. The hello sample and the
  `large-terrain` example match the OpenGL picture to about 0.3 of 255 on
  average (software renderer).
- **The modern look** is a second path beside it (`src/pc_modern.hpp`):
  indexed meshes and instances kept on the card, skinning on the card, light
  per pixel, three sun shadow maps, 4x anti-aliasing, glow and tone mapping,
  sky, water and grass. Meshes a view cannot see are left out by their
  bounding ball. The engine's 2D draws over it. The two paths do not share a
  depth buffer yet, so use one or the other for the 3D of a scene.
- **Drawn size and FSR 1.** `Scene::renderScale` draws the 3D smaller than the
  window; under 1, AMD's FSR 1 (`vendor/ffx-fsr1`) scales it up and sharpens.
  0 = automatic, next.
- **Sharp Enough.** The automatic size, in `src/pc_modern_pace.hpp`, grew out
  of the Godot plugin of that name
  ([Sharp-Enough](https://github.com/Fett-Ohart/Sharp-Enough), MIT). It reads
  the card's own clock, draws the 3D smaller within a few pictures when the slow
  ones run out of time, and larger again after a calm second. What fits is
  worked out from the part of the work that size changes; shadows, which it
  doesn't, are measured. When only a guess speaks against a larger size it dares
  one step, and waits longer after each time that was wrong. The size glides by
  2% a picture, so that nobody sees a jump, and the 2D over it stays sharp. It
  leaves the size alone when the processor is what is slow. `Scene::leastScale`
  (0.75) is the floor, `targetMs` the time to hold (0 = by the frame rate).
  **A heads-up** goes further: `const int token = M::brace("storm");` a quarter to
  half a second before heavy work brings the size down before the first slow
  picture, `M::release(token)` ends it, and `brace(reason, most, seconds)` ends
  by itself. During one it may go to `leastBraced` (0.65) and stays down between
  bursts; while the heavy work itself leaves room, a size it guessed too low goes
  up again step by step (never above one you gave). For each reason it learns how many times the usual work it brings, so
  it holds at any size and on any card; keep that with `bracesLearned()` and
  `learnBraces()` (lines from before 2.28 are ignored and learned anew).
  **Coming back to a place** needs no call from the game. When the eye leaps more
  than 25 m in one picture (a door, a jump on the map), Sharp Enough takes that
  as arriving somewhere. It measures what a place costs in the first seconds
  after arriving, and when the eye arrives within 12 m of an old spot again, it
  starts at the size that fits there. It only ever starts smaller; going up
  follows the usual rules, and a first visit goes as before. Rooms that are all
  loaded round 0, 0, 0, or lie closer together, need a name: set `Scene::place`,
  and it goes by that alone. It keeps the 128 places visited last, until the game ends or the
  window's size or `Scene::edges` changes. It needs the card's own clock, doesn't
  shorten loading, and can't help where the 3D is at `leastScale` already.
  `TYRA_PC_PACE="places=0"` switches it off, to compare. PC only: on PS3 a game
  still gives its own heads-ups.
  When smaller isn't enough, the far shadows are drawn seldomer and simpler.
  `M::paceWords()` is a line for a readout. To try other settings:
  `TYRA_PC_PACE="raiseAt=0.9 window=8"` or `M::tunePace`. Tests: `cmake --build
  <folder> --target tyra-pc-test-pace`, then run it. Tuned on numbers from a
  Radeon RX 6800 at 4K and 120 Hz.
- `keepShaders("shaders-made.bin")` before the first `render()` keeps what the
  driver made of the shaders, so that only the first start waits for it. All of
  them are made at the start, on every core, and each material is drawn once as
  a speck: nothing stops the picture when it is first seen.
- What each view shows is chosen on several cores (`pc_modern_crew.hpp`);
  `stats().sortMs` and `hideMs` say how long that took.
- `Scene::beams`: mist catches the light of the sun and of lamps.
- **Packed pictures.** `M::makePacked(w, h, mips, M::Packed::BC7, blocks, bytes)`
  takes what a `.dds` file holds after its header, the largest size first. 265
  pictures up to 4096 wide load in a few seconds that way. It answers -1 on a
  card without them (phones; `M::packs()` tells beforehand), so keep a plain one
  for that case. `setPacked` puts one in the place of another, as `setTexture`.
- **A pipeline for each material.** `kMaterial` in `modern_common.glsl` leaves out
  of the big mesh shader what a material doesn't need; use `MATERIAL` there, not
  `p.material`. `noise()` reads its random numbers from a small picture
  (`makeHashes()`), four at once. Counted by Mesa's compiler for a Radeon RX 6800
  (`RADV_FORCE_FAMILY=navi21`, no such card needed), a dot of land costs 39% less
  than with each material picked out alone, houses and things 34%, water 49%.
- **Far shadows by turns.** Of the sun's three shadow maps the nearest is drawn
  with every picture, the two far ones by turns, with the matrix they were drawn
  with. Everything is drawn at once when the view has moved on too far, the sun
  jumps or pictures are slow. `Scene::shadowEvery = 1` draws all of them always.
- **Frame rate and screen.** 60 pictures a second unless the game asks:
  `Pc::frameRate(0)` follows the screen, whatever its rate. The second argument
  is for screens: `Screen::Adaptive` stays a little under the highest rate of a
  screen with FreeSync or G-Sync, where it follows the game (the driver and the
  desktop must have it switched on); `Late` shows a late picture at once,
  `Free` never waits. Only for games that measure their own time: the PS2-style
  ones count on 60. Not tried on an adaptive screen yet.
- **Culling and simpler stand-ins.** `Draw::lod` names up to three simpler
  meshes with the distance each takes over, `Draw::gone` where a thing stops
  being drawn; far shadows use the next simpler one early. Grass is left out by
  the patch. Both count for a thing of size
  1, more for bigger ones. Over the last fifth of a distance (`Scene::fade`)
  both are drawn, each in its own share of the dots, so nothing pops.
  Levels closer together than that fade in turn: the second starts where the
  first ends. Parts of one thing (leaves, trunk) change together only when their
  meshes have the same bounds; two points no triangle uses can widen them.
  `Stats::steps` is the card's time for each step of a picture; the last,
  `steps[6]`, is smoothing the edges (all of the picture, whatever is in it).
  With `Scene::depthFirst` the grass comes between finding out what is in front
  and colouring the rest, so the ground it covers costs nothing.
- **Behind hills and houses.** `makeHider` takes a simple shape that stays
  inside a hill or a house, `hide` puts it in a frame. The processor draws them
  into a small depth picture (`src/pc_modern_hide.hpp`, 256 x 144) and leaves
  out of the main view what is wholly behind it; shadows are not touched. The
  picture must be the same to the last dot with `Scene::hide` off. About 1.3 ms
  for 32 thousand triangles and ten thousand things; `Stats::hidden` and
  `Stats::hideMs` tell. Without a hider nothing changes. Test:
  `tools/verify-hide-picture.cpp`.
- **Bold days.** `Scene::vivid` (0 to 1, off by default) gives a clear day a
  deeper blue sky, stronger sun and darker shade; clouds take it back, nights
  stay the same. `Scene::paleNight` lightens the shade of a night, for a fight
  under storm clouds where one has to see what is coming.
- **Running water.** `Material::Stream` is a sheet of water that goes somewhere:
  a brook, rapids, a waterfall. The game makes the mesh; u = metres across, v =
  seconds since the water set out, so where it runs faster its pattern is drawn
  out by itself. Vertex colours say the rest: red 0 in the middle to 1 at the
  rim, where it frays; green how wild, 0 a calm brook to 1 white water; blue
  how deep, metres / 2. Seen from both sides, sorted
  with glass, no shadow, never solid. Two sheets one before the other make a
  fall one can look into; spray is `makeCard()` puffs.
- **Painted skies.** Four dials of `Scene`, 0 to 1 and off by default: `heaps`
  = tall clouds standing over the horizon, lit from the sun's side and coloured
  by a low sun; `streaks` = thin ones high up, along `Scene::wind`; `rainbow` =
  opposite the sun, so by day and only while the sun is low; `aurora` = curtains
  of light over the north (-z) of a night. They are worked out for each dot of
  sky (`modern_sky.frag`); what is at 0 is skipped, and the sky is then as it
  was. Mirrors and water show them too. What drifts (clouds, northern lights)
  has no fine lines, so in pictures more than 720 dots high it is drawn on
  fewer, down to half as many each way, and laid over the sky;
  `TYRA_PC_CLOUDS_FULL=1` draws it dot by dot, to compare.
- **Skies of another world.** `Scene::other` (`OtherSky`), off at `part` 0 and
  the picture is then as it was. Its colours are those of a fine afternoon;
  night, dusk, rain and moonlight follow by themselves, and so do light, shade,
  the far hills, fog and what water mirrors. `mid` is the sky half way up: far
  apart colours, such as teal and gold, would meet in a grey. `veins` = bands
  of a second colour; `spirals`, `plates`, `towers` = whirls, stacked flat
  clouds, pillars with a spreading head (`charged` lights those from within);
  `ring` = a planet's ring that stands still, `ringWide` how
  wide; `planet` = a small far world with a ring of its own. `water` and `deep` give water a
  colour of its own under any sky, `glow` a light that lives in it and flares
  where it is stirred. `leafy` = how many trees have coloured leaves, by groves,
  and `sandy` the sand. Keep `sun` and `shade` near 1: strong ones hide what
  is ripe, what is burning and how a face looks.
- **What is in front, first.** With `Scene::depthFirst` the things in view are
  drawn into the depth before anything is coloured, so a dot is coloured once
  and not once for everything behind it: 1 = things without holes, which need
  no picture for it, 2 = leaves, cut-out pictures and things fading in or out
  too (`modern_first.frag`, which must leave out the same dots as
  `modern_mesh.frag`). Whether a picture has holes is looked up when it is made
  (`src/pc_modern_holes.hpp`; test: `tools/verify-holes.cpp`). The picture is
  the same to the dot. It costs each triangle in view a second time: worth it
  where much stands behind much or many lamps shine. Off by default. What
  mirrors and water show follows the same setting. In the detailed street of 3
  million triangles in view a dot was coloured 3.4 times without it. On an RX
  6800 at 3840 x 2160 the evening went from 77.5 frames a second to 92.3 (1) and
  94.2 (2).
- **Day and night.** `Scene::hour` places the sun or moon and colours sky,
  light, fog and water. `Scene::lamps` shine at night
  and in the dark, each in its own colour (`Scene::lampColors`), as many as
  there are within 250 m: the world is cut into 8 m squares and a dot asks only
  for the lamps that reach its square (`src/pc_modern_lamps.hpp`; test:
  `tools/verify-lamp-map.cpp`). A square with more than six is cut again into
  blocks of 2 m. What costs is how many overlap in one spot.
  `Scene::lampShadows` (0..8, 0 by default) lets the few that matter most in
  the picture throw shadows, each into six small pictures of 512 dots a side
  (48 MB on the card once any are asked for). A side is drawn anew only when
  something in it moved, at most `Scene::lampSides` a picture, and shadows come
  and go softly as one walks past more lamps than that. Land casts none, and a
  lantern or lamp post isn't in the way of its own light; a spot is a flame, so put the lamp
  where the flame is. `Stats::lampShadows` and `lampSides` tell what was done.
  Which and when: `src/pc_modern_lamp_shade.hpp` (test:
  `tools/verify-lamp-shade.cpp`); drawing them: `src/pc_modern_lamp_pass.hpp`.
- **Pictures while playing.** `makeTexture` no longer waits for the card: the
  picture travels with the next `render()`. `setTexture` puts another one in
  its place (a small one first, the sharp one when somebody comes near), and
  `freeTexture` / `freeSurface` let go of what is far behind. Pictures share
  big blocks of memory, since cards allow only some thousand separate ones.
- **Nights.** `Scene::starlight` fills the sky with stars and lifts the dark
  until one can walk without a torch. `Scene::moons` takes up to two, each with
  its own size, colour, phase and time of rising; the first throws the shadows,
  the second only gives light. Left alone, both are the one moon of before.
- **Crowds.** Any number of bodies with joints. Each is left out when it is out
  of view, with the balls round what hangs on its joints as its outline, so no
  raised arm is cut off. `makeSimpler` (or `simplerShape`, on
  any thread, then `makeMesh`) makes the simpler meshes for `Draw::lod`
  by itself (meshoptimizer, optional: without `vendor/meshoptimizer` it makes
  none). A game of 60 foxes of 45 thousand triangles went from 12.6 to 5.0
  million triangles a picture, 2.7 of them the village.
- **Fog, rain and wind.** `Scene::mist` lays fog on the land, thick at the
  water and thin above, so a mountain stands out of it. `Scene::wet` darkens
  and polishes what faces up and leaves puddles on paths; under `Scene::roofs`
  and in dark places it stays dry. `Scene::wind` and `Scene::blown` turn and
  strengthen the wind in grass and trees. All 0 looks as before.
- **What weather leaves behind.** `Scene::mud` (0..1) soaks the land: paths turn
  to dark, lumpy mud, patches beside them give way in the grass, and puddles
  stay when `Scene::wet` is 0 again. `Scene::parched` does the opposite: pale
  dust on paths and straw in the green. How they come and go is the game's to
  say. Both 0 look and cost as before; roofs keep their ground out of it.
- **Dirt on people.** `addSkin()` takes mud, soot and blood for every joint
  (four numbers, 0..1 each, the last one free), and shows them on every `Draw`
  with that skin whose `dirty` is the number of its joints, clothes and hair
  layers as well. It lies in patches that stay with the fur and flows from one
  joint to the next; mud is dark while `Draw::wet`, and pale once dry.
  `Draw::mud`, one height for the whole body, still works without it.
- **`tyra-pc-wander`** is its sample: walk a character round a village. Put
  `hero_walk.glb` and `hero_idle.glb` in the working directory for a rigged
  character. `WANDER_AT="x,z,yaw,pitch"`, `WANDER_DEMO=1`, `WANDER_STEP`
  (seconds a frame), `WANDER_GRASS` (blades), `WANDER_HOUR`, `WANDER_SCALE`,
  `WANDER_SNOW`, `WANDER_WET` (0 to 1), `WANDER_MUD`
  (how muddy, how parched: `1,0`), `WANDER_BALLS=1` (three metal balls that show what lies round), `WANDER_STORM` (torn clouds, rain on water, fog in banks, lightning: `1,1,0,0.5`), `WANDER_CARDS=1` (a fire out of a moving picture, lightning, veils of mist), `WANDER_DARK` (metres: the first house
  becomes a place without daylight), `WANDER_LENS` (blur, focus in metres, motion,
  flare, heat, bounced light, eyes, with commas between), `WANDER_LAMPS` (how many
  throw shadows, mist), `WANDER_WORN` (mud on the hero, wetness), `WANDER_FUR` (hair on the
  hero, in metres), `WANDER_DRY` (x,
  height, z of a boat's opening, to see that no water shows in it), `WANDER_STIR` (x, z of
  something that swims in circles), `WANDER_DETAIL`, `WANDER_CULL=0`,
  `WANDER_READOUT=1` and `WANDER_LOG=1` help
  testing. `WANDER_BENCH=1` walks six times with the savers off and on and
  writes `speed-report.txt` and `speed-frames.csv` (every frame). At start the
  Vulkan build prints the graphics cards, drivers and screen it found.
- **Materials.** `Draw::surface` says what a thing is made of:
  the names for `surfaceType("wood")` live in `src/pc_style.hpp`, and
  `makeSurface` adds pictures for colour, bumps, roughness/metal and glow.
  [The painterly rules](pc-style.md) say which numbers to stay inside.
- **Patterns.** In the shaders `patchy()` is `fbm()` made up beforehand, for a
  fraction of the work: take it for colours, and `fbm()` for waves and clouds.
- **Glass.** `Material::Clear` is seen through: panes, bottles, lamp covers.
  `surfaceType("glass")` is clear; less `Surface::through` makes it milky, the
  tint colours what isn't clear. It catches the sky, passing clouds, the sun and
  lamps, more the flatter one looks at it. With `through` 0 the picture's alpha
  says what is there, with soft edges: stains on a wall, lace, a torn poster.
  Clear things are drawn the furthest first, one draw after the other, never
  hide anything behind them and throw no shadow. What stands opposite isn't seen
  in them: that takes `Material::Mirror`.
- **Fur.** `Material::Fur` draws a body's furry parts once more over the body, with
  the same skin, in 5 to 40 thin layers with holes in them, the more the nearer
  it is: together they look like single hairs. `Surface::fur` is their length in
  metres. The corners' colour says how much of it grows there (alpha) and how
  large the picture is there (red, metres to one width / 4). Give it a simpler
  mesh than the body and a `Draw::gone` of some 9 m, and `Draw::lod` for further
  off, since every layer has all its triangles. `Scene::hairs` limits what many
  furry folk close by may cost together; `Draw::dear` gives the one looked at a share of their own, so a crowd never thins them.
  `TYRA_PC_WHOLE_HAIR=1` draws all layers, to compare. `TYRA_PC_HAIR_TWICE=1`
  finds out first which layer is seen where and colours only that; the same
  picture, but whether it is faster is not known yet. It throws no shadow, isn't
  shown in mirrors, lies flat when wet and is followed by `Scene::steady`. Seen
  in software drawing only, not timed on a card.
  With `Surface::fine`, on this surface and on the skin's, the hairs are thin
  and close together (2.3 mm apart) and end in points, for bodies whose coat
  should look real and not painted. Long ones gather in tufts, and those that
  are neither pale nor black are banded, a light ring under a dark tip. The corners then say how it lies (green and
  blue) and hold one size for each patch of the picture (red). Such a coat gets
  some of the sky's light from every side (`kCoat` in `modern_style.glsl`), so a
  grey one isn't black in the shade, and no ink outline or shade in corners.
- **Flat stand-ins for far trees.** `makeStandIn` (`pc_modern_stand.hpp`) draws
  a tree from eight sides while loading and gives a card of two triangles that
  turns to the eye, or to the sun for its shadow. Make it the last `Draw::lod`
  of the leaves, put its surface on that same Draw, and let the trunk end
  (`gone`) where it begins. Light, autumn, bare winter branches and snow stay
  as on the real tree. The trunk has to stand at x = z = 0.
- **Scaling up over time.** With `Scene::steady`, a picture drawn smaller than
  the window is put together from the last few, each drawn from a slightly
  other spot (`modern_steady.frag`), instead of FSR 1 guessing from one. The
  world is followed by the camera's own movement; every body with joints that
  is drawn once is drawn a second time into a small picture of which way each
  spot went (`modern_ways`). Smoke, sparks and whatever has just come out from
  behind something take only the present. At half size it is closer to a
  full-size picture than FSR 1, standing (27.7 against 27.0 dB) and turning
  (27.2 against 27.0). Things without joints that move, and grass in the wind,
  are not followed and get a little softer.
- **In-between pictures.** `Scene::between` shows a made-up picture between
  every two drawn ones (`modern_between.frag`, `pc_modern_between.hpp`): each
  spot stands half way along the way it went, by the camera's movement and
  `modern_ways`. What the game lays over the 3D is laid over it as well, not
  made up. The game then draws at half the screen's rate at most, and
  `Pc::frameRate()` and Sharp Enough go by that. The two pictures reach the
  screen in a queue, so the window waits for the screen whatever `Pc::Screen`
  says. The drawn picture comes one step of the screen later than without, so
  what the hand does is seen later too. Below half the screen's rate the steps
  get uneven. Transparent things, sparks and things without joints that move
  are not followed and look double. `Stats::betweenMs` is what it takes.
  To judge it: `TYRA_PC_BETWEEN_CHECK=1` with `TYRA_PC_SCREENSHOT=p%.png@60`
  makes pictures of moments that were drawn too, `p00012-before.png` for
  `p00011.png`. Running through the RPG's meadow they came out
  at 35.8 dB (36.0 at 4K), against 28.1 for the picture before shown twice;
  running and turning beside its village, 29.4 against 22.8. Look at 4K
  as well: drawn outlines (`Scene::ink`) are three dots wide there, one at 720.
  `modern_ways` is drawn shifted to the first sample of each dot, whose depth
  is the one kept: a dot with a body's depth and no way would be taken for
  something standing still, and leave a trace beside the body.
  On a Radeon RX 6800 at 4K a made-up picture takes 2.0 to 2.4 ms, and turning
  round, 60 drawn a second came out as 120 evenly spaced ones.
- **Light that lives.** `Scene::bounce` lets lit walls and ground shine back on
  what is beside them, from the picture itself; `Scene::adjust` dazzles for a
  moment after a dark place (it always settles on the painted look);
  `Scene::motion` smears what moves past, never what is as near as `player`;
  `Scene::hot` and `heat` make the air tremble over fires and far, hot land.
  All are off by default.
- **Light from below** has the land's colour: grass green, straw, snow. In a
  town of stone or indoors set `Scene::meadow` to 0, or every wall turns green.
- **Soft particles.** `Material::Haze` draws smoke, sparks, drops, flames and
  bubbles as cards that never write depth: one mesh from `makeCard()`, one
  instance from `card()` for each, the furthest first. Smoke is lit like
  everything else; `shining` ones only add their light. Four kinds needn't face
  the camera: a paw print and a ring on water lie flat, leaves and wings turn
  any way (`Card::Print`, `Ripple`, `Leaf`, `Wing`). `Card::Sheet` plays a moving picture out
  of the Draw's texture (its frames in rows, `frame` with a fraction fades one
  into the next), as light or lit like smoke, and `recoloured` gives fire another
  colour; `Card::Beam` is a line of light for lightning.
  `Card::Wisp` is a veil of mist or loose snow: a long card with `right` along the
  wind and `up` across it, turned to the camera by whoever places it; its
  threads flow by themselves. The PS3 leaves these three out.
- **Land that loads as you go.** `Material::Land` meshes read a ground picture
  that rolls with the player (`setGroundRolling`, `updateGround`), and meshes
  can come and go (`freeMesh`, `freeInstances`) without a pause.
- **Drawn-looking light (cel shading)** is set for four kinds apart, 0 to 1:
  `Scene::cel` for built things, `celPeople`, `celLand` for ground and plants,
  `celSky` (-1 = the same as `cel`). `Scene::ink` draws the outlines, round
  built things only. All 0 = plain painterly light.
- **Mirrors and water.** A flat mesh drawn with `Material::Mirror` shows the
  world in front of it, whoever looks included, and so does water at the height
  `Scene::water`. The surface decides the rest: metal 1 is a mirror, metal 0 a
  polished floor; roughness blurs it, a normal picture bends it. Water breaks
  the picture up by `Scene::waves` (0 still, 1 a breeze, 2 a storm). Each of
  these is the scene drawn once more (`src/pc_modern_mirror.hpp`), so only
  `Scene::mirrors` of them, the largest on the screen, get a picture; the rest
  show the sky's colours, as does a mirror seen in a mirror.
  Only the part of the screen the surface covers is drawn, cleared and blurred.
  A sheet of water is
  looked at in pieces for that, and pieces behind a hider (`hide()`) don't
  count: a river's sheet may run on under the land without costing more.
  A mirror with `Draw::through` is a doorway instead: `leads` takes a spot at it
  to the same spot at another place, and that place is what one sees in it, with
  grass, at full size and also when `reflections` is 0. A doorway gets its
  picture before any mirror. Things there have no sun shadows, those only lie
  round the eye. Moving whoever goes through is up to the game; it moves the
  camera only once the eye itself passes the doorway. `reflections` is
  the size of the pictures (0 = off), `mirrorGrass` adds grass to them, and
  `Stats::steps[5]` is what they cost. Lakes, ponds
  and pools may lie at any heights: each height is a mirror of its own, up to 8
  in a picture, and counts as one of `mirrors`. `Scene::water` is only the one
  that is tried first. Sheets under 2 metres round, or less than 5 cm apart,
  don't count as another water.
- **A start without a stop.** `warmUp()` builds the shaders and paints the
  land's textures on the other cores while a logo or start animation plays; otherwise the first picture stands
  still for it (0.2 s, and 0.7 s the very first time, on a Ryzen 7 5800X3D).
- **Smooth edges.** `Scene::edges` = samples a dot: 1 (none), 2, 4 (the usual)
  or 8, or fewer where the card can't. It may change while the game runs; the
  old number stays until the new shaders are built on the other cores.
  `TYRA_PC_MSAA` in the environment wins, for tests.
- **Leaves that would hide the player.** `Scene::clearView` = metres round the
  player's middle that are kept clear (1.1 fits a person, 0 = off, the
  default): leaves between the eye and the player, and those right before the
  eye, thin out to a few dots. This goes for `Material::Leaves` and for plain
  things with `Draw::aside` (ferns); trunks, shadows and mirrors stay as
  they are.
- **Windows.** A mesh of `Material::Glow` glows day and night. With a surface
  whose `room` is above 0, it is glass by day: the sky, clouds and houses
  across the street (`Scene::around`, here up to 60 metres away) lie on it, and
  behind it is a room with curtains, a cupboard or a shelf, that shifts as one
  walks past. Nothing of the room is built; it is worked out in
  `shaders/modern_window.glsl`, for less than half of what a dot of wall costs.
  The picture's place of each corner says where on which window it is, see
  `Surface::room` in `src/pc_modern.hpp`; it also tells coloured glass and
  lanterns apart. At night all of it glows as it did.
- **Curved shiny things.** `Scene::around` (dots a side, 128 is plenty; 0 = off,
  the default) keeps a picture of all that lies round `Scene::player`: a cube,
  one side of it drawn anew with every picture, small and with simple shapes.
  Everything smooth enough shows it, blurred by its roughness: armour, a
  kettle, rain pools, panes of `Material::Clear`, and mirrors without a picture
  of their own. It is taken at one spot, so it fits what is near the player:
  from 12 to 20 metres away it gives way to the sky's colours, and it is
  slightly off for things beside the player. What is nearer than 0.6 metres to
  the player's middle isn't in it; `Draw::around = false` leaves out the player,
  who would hide the rest, so a round mirror doesn't show who holds it. Nor is
  the sun itself, as its highlight is there already. After a jump of more than
  5 metres the sky's colours fill in for a few pictures. One more small view of
  the world is what it costs, also part of `Stats::steps[5]`
  (`lookRound()` in `src/pc_modern_mirror.hpp`).
- **Moods, blur and the lens.** `Scene::grade` is a small table the finished
  picture's colours go through; `mood()` makes one from a tint, saturation and
  contrast, `then()` joins two and `part()` weakens one. `tellApart()` makes one
  that moves colours a colour-blind player mixes up to ones they can tell
  apart; give it to `screenMood()` as well, for what is drawn flat. With
  `Scene::blur` over 0, what is nearer or further than `Scene::focus` metres
  goes soft, and what is sharp keeps a clean edge. `Scene::flare` lets the sun
  play in the lens while nothing stands before it. All three are off by default
  and then cost nothing.
- **River banks.** Land up to half a metre above `Scene::water` is sand and earth,
  darkest where the water keeps it wet. The thin wash along the edge fades with
  the daylight.
- **The sea.** `Scene::sea` turns the water beyond a line on the map (a point
  and the way out) into a sea: rolling waves that come in sets, stand up in the
  shallows, break and leave a lace of foam, over sand that stays wet as far as
  they reach. `high` is how high they are in metres (0 = no sea), `run` the way
  they roll. The engine makes the mesh itself, finer near the eye, and leaves
  it out where nobody can see it; the game only stops its own water at the
  line. `M::seaHeight()` answers how high the water stands at a spot this
  moment, so that swimmers, boats and barrels ride the waves one sees: it has
  the same sums as `shaders/modern_sea.glsl`, so change both. Far waves are
  part of the shading only, and the sea reflects in the picture `Scene::water`
  already pays for.
- **Boats.** `Scene::hulls` names the boats of a picture, up to four: where each
  is, and its rim at eight ribs from stern to bow. Water seen through that
  opening isn't drawn, so nothing has to float higher than it should. Only what
  is seen: how the boat rides the waves is up to the game.
- **Shores.** `Scene::shore` says where land stands in the water; rings and
  wakes turn back there, a little weaker, instead of running through.
- **Moving water.** Name what touches the water in `Scene::stirs` (where, how
  wide, how hard): what `falls` in makes ring after ring, what pushes with every
  picture gets a wake. A square of 36 metres round the player really moves
  (`src/pc_modern_ripples.hpp`, on the processor, and only while something
  does). Gusts of `Scene::wind` make the waves of `Scene::waves` run over the
  water in patches; with no wind set they are even, as before.
- **Pictures on the screen.** `picture()` lays a texture over the 3D, among
  `panel()` and `text()` in the order they were called: a map, a portrait, or,
  with `sharp`, a small picture whose every dot stays a square. With
  `setTexture()` before it, it can be another one every time, such as a little
  old-console game inside the game.
- **The time of year.** `Scene::spring`, `autumn`, `bare` and `snow`, each 0 to
  1 and 0 by default: fresher green with more flowers, turning leaves and
  straw, leaves fallen from the trees, and snow on whatever faces up. Nobody
  with a skeleton is snowed in, and no snow lies in `Scene::dark` or under the
  boxes in `Scene::roofs`. The colours are in `modern_style.glsl`. Every
  `Material::Leaves` mesh turns and falls; there are no evergreens yet.
- **Your own game on this path** can live in another folder or repository:
  `-DTYRA_PC_APP=<folder>` reads that folder's `CMakeLists.txt`, which links
  `tyra_pc` and includes `vendor/tyra/pc/src/pc_modern.hpp`. Wander is the
  example to copy. Escape ends the program unless the game calls
  `Tyra::Platform::Pc::keepEscape()` and reads the key itself.

- **When something goes wrong.** The log names each step of the start with its
  time. No picture for `TYRA_PC_PATIENCE` seconds (60; 0 = wait for ever) ends
  the program with `STUCK` and the last step. `TYRA_PC_CARD=second` uses the
  graphics chip in the processor on a laptop with two (or part of a card's
  name), `TYRA_PC_SILENT=1` opens no sound device, `TYRA_PC_NO_LOGO=1` skips
  wander's start animation (any key does too;
  `samples/common/boot_animation.cpp`), `TYRA_PC_X11=1` stays off
  Wayland. Test with a sound system running: `audsrv_init` once froze on every
  desktop with PulseAudio or PipeWire, and a machine without sound hides it.

#### In the editor

The editor's viewport can show a scene this way while it is edited
([modern-view.md](modern-view.md)): `samples/modernview` draws it with
`TYRA_PC_HIDDEN=1`, which opens no window and leaves each frame for
`Pc::grabFrame`. `samples/common` holds what it shares with `wander`.

#### Keeping the old consoles safe

All of it lives in `vendor/tyra/pc` (and `vendor/cgltf`, `vendor/ffx-fsr1`), behind the option.
The engine's shared sources and the PS2 Makefiles are not touched, and the
editor offers it only in a project set to *Modern* ([modern-view.md](modern-view.md)).
To check after a change, build `vendor/tyra/engine` for PS2 from before and
after in the same folder, unpack both `libtyra.a` files and compare the
objects: they must be identical. The Xbox target compiles every
`pc/src/*.cpp` but the window, pad, soak and `*_vk` files, so build it
([xbox-target.md](xbox-target.md)) after changing any of them.

## Controls

A controller is read through GLFW's gamepad mapping, Xbox layout: A = Cross,
B = Circle, X = Square, Y = Triangle, bumpers and triggers = L1/R1/L2/R2,
Back = Select, Start = Start, stick clicks = L3/R3.

A game made for PC can also shake it: `Tyra::Platform::Pc::shake(heavy, light)`,
each 0 to 1, said every picture (`src/pc_rumble.cpp`; Linux only so far). One
that reads its keys itself calls `Pc::padKeys(false)`, and then controller 1 is
only what the controller says. `padSetActDirect` still does nothing on PC.

Without a controller, the keyboard is pad 1:

| Key | PS2 button |
|---|---|
| Arrow keys | D-pad |
| W A S D | Left stick |
| I J K L | Right stick |
| Space / Backspace / R / E | Cross / Circle / Square / Triangle |
| 1 / 2 / 3 / 4 | L1 / L2 / R1 / R2 |
| Enter / Tab | Start / Select |
| Esc | Quit the game (PC only) |
| F / G | L3 / R3 |

## Status

The showcase example, built for PC and compared with the same build in PCSX2
(`docs/img/pc-target-showcase.png`): the same scene, textures, reflections,
glows and HUD. The showcase's fountain statue still draws light cyan on PC
where PCSX2 shows stone, and is on the list.

| Part | On PC |
|---|---|
| Frame loop, timing, the engine's start-up | Works |
| A game generated by the editor | Builds and runs (tested: a new third-person project, the showcase example, a lighting test room) |
| Static pipeline: colours, textures (4/8/24/32-bit), directional lighting, depth test and depth-write modes, strips | Works |
| Env (matcap) reflection pass, additive and subtractive blending (glows, reflections) | Works |
| 2D: sprites, fonts, HUD | Works |
| Widescreen | Works (from the window shape) |
| Music and sound effects | Works (stream + 48 ADPCM voices, through miniaudio); SPU2 reverb not yet |
| Memory card saves | Works on a folder (built; not yet played through) |
| Controller and keyboard | Works (tested by build only; no person has played it yet) |
| Skinned characters (skinned on the EE, drawn through the static pipeline, as generated games do) | Works |
| Spot and point lights, the extra light passes, GS fog | Works |
| Shadow volumes (the counted shadow mask and the lights it gates) | Works, on the stencil buffer |
| Billboard bags (rain, particle sprites): expanded into quads on the CPU, the way VU1 does (`platform/billboard_expand.hpp`) | Works (tested: the vehicle playground in the rain) |
| Ground cover (grass cards expanded on the CPU like the VU1 grass program; [ground-cover.md](ground-cover.md) "PC and Xbox") and the GS alpha test (clear cutout texels write no depth) | Works (tested next to PCSX2) |
| Roads, traffic, weather and street lamps ([roads.md](roads.md), [traffic.md](traffic.md), [weather.md](weather.md)) | Works (tested: the vehicle playground, dry and in the rain, next to PCSX2) |
| The dynamic pipeline (DynPip) | Not yet (generated games do not use it) |
| Runtime procedural volumes ([procedural-runtime.md](procedural-runtime.md)) | Works (tested: blocks-terrain). Their chunks keep plain float arrays: `StaPipCore::canPackGeometry` answers no here, because only the PS2's VU1 decodes packed slices |
| Mirrors (re-drawn geometry) and camera feeds / hand mirrors (render to texture: `beginTarget`/`endTarget` on an FBO with depth + stencil) | Works (texture-feeds and mirror-room examples match PCSX2's pictures); the raytraced mirror is traced on the CPU by the VU0 kernel's rules (`vu0_raytracer_pc.cpp`, 2.29.4) |
| Split screen ([multiplayer.md](multiplayer.md)), OpenGL and Vulkan | Works (tested: the two-players example); scenes of the Modern path are not split |
| Full-screen effects: bloom, colour grading, film grain, motion blur, depth of field, god rays, heat haze (OpenGL) | Works for a project that turns them on, see "Post effects" below; a no-op in the Vulkan build |
| BLSS (the upscaler) and custom screen effects written as GS blits | Not drawn: the picture is already full size, and a GS packet means nothing here |
| Soak runs (`TYRAX_SOAK`, `soak.log`, crash and hang reports) | Works on Linux ([soak-runs.md](soak-runs.md)); the Windows half is written but not built |
| Windows | Builds from Linux with MinGW-w64 (Vulkan) and runs under Wine; not tried on a real Windows PC. What the consoles' code takes for granted is in `shim/pc_windows.h` |
| macOS | Written for, never tried |

Linux is the main PC target: the game is a native Linux program using OpenGL,
which every Linux graphics driver supports, the Steam Deck included.

A PS2 bug the PC found: the classic `StaticPipeline::render(mesh, options)`
built its bag on the stack and freed its info right after handing it over,
but frame recording keeps a pointer and draws later - so on PS2 the hello
sample showed only the clear colour, and on PC (once the PC draws at the
PS2's moment) it crashed. `render(mesh)` now flushes each bag's draw before
freeing it, and the hello sample draws in PCSX2.

## PC and PS2 side by side

Once the PC build draws a project the way PCSX2 does, most look-and-logic
checks can run on PC in seconds. `tools/pc-parity.sh` is the check that says
whether that is true for a given project:

```sh
tools/pc-parity.sh <projectDir> [frame] [outDir]
```

It builds the project twice with `TYRAX_PARITY_FRAME=<frame>` (default 600),
once for PS2 and once for PC, runs it in PCSX2 and on PC, and compares the
results:

- **The same frame, frame-locked.** With the define, every frame is exactly
  one nominal time step (no real-time `dt`), so both runs reach the same game
  state at the same frame number however fast each machine is.
- **The same picture path.** At that frame the game takes its own screenshot
  (the Live Debugger's *Capture frame*, which writes `bin/frame.tga`). On PC,
  `ps2_screenshot` reads the last finished frame instead of GS memory, at the
  PS2 frame buffer's size, so both files come out of the same code. The PC
  window is 640x480 for the run, the TV's shape.
- **The same camera.** The game prints a `PARITY` line with the frame's
  view-projection matrix; the two must agree.

`tools/pc-parity-compare.py` writes `side-by-side.png` (PS2, PC, difference
x4) and `diff.png`, and passes when the mean difference is at most 6/255,
at most 3% of pixels differ by more than 48 levels, and the cameras agree to
1e-3. `PARITY_IGNORE="0,0,512,112"` leaves the debug HUD out (its FPS, MEM
and FRAME lines measure the platform, not the game).

The project needs the debug profile with the Live Debugger on (that is where
the screenshot lives). `PCSX2`, `PCSX2_LOG`, `PS2SDK` / `PS2SDK_SRC` and
`PARITY_TIMEOUT` adapt it to a machine; PCSX2 needs *Host filesystem* on.

![PS2, PC and their difference](img/pc-parity-lighting-example.png)

`examples/lighting` at frame 600 (a copy switched to the debug profile):
cameras identical, mean difference 2.7/255 and 0.11% of pixels off by more
than 48, with the HUD left out. The check has already paid for itself:

- A PS2 bug: draws the stamp pass replays skipped their extra light passes,
  so a lamp post went dark in PCSX2 (fixed in the engine, fork PR 22).
- PC fixes: projected textures (the flashlight's pool, a spot lamp's gobo
  and projected shadows) carry S, T, Q, and the PC now divides by Q per
  pixel as the GS does; the projected-shadow slots render into their own
  offscreen targets, cleared transparent.

Run on the other examples: `mirror-room` matches (0.36% of pixels).
`texture-feeds` matched except the screens that show the VU0 raytraced
mirror, a sky-only stand-in then; since 2.29.4 it is traced here too.

### Post effects

`src/pc_postfx.hpp` is `RendererCorePostFx::apply` as a list of blended
rectangles, in the PS2's order: heat haze, depth of field, god rays, motion
blur, bloom, grading, grain. It draws through a `Device` (`draw(Quad)`,
`hasPrevious()`), so a target brings only that; the OpenGL PC and the PS3 do.
The blur buffers have the PS2's size (an eighth of the engine's framebuffer
each way), which keeps a halo as wide as it is there. What differs on purpose:

- the frame shrinks in two steps that read every pixel, where the PS2 reads
  2 x 2 of every 8 x 8: a sharper screen would otherwise flicker;
- god rays fade when the sun leaves the picture at the top or the left. The GS
  cannot read at negative coordinates, so the PS2 shows next to nothing there,
  and drawn in full a lamp comes out as loose copies of itself.

They are a choice per project, **off** until someone makes it: *Project >
Preferences > Picture > Screen effects on PC*, kept as `pceffects 1` in the
project's `modern-look.txt`, which `CMakeLists.txt` reads. A project without the
line gets the picture it had before 2.30.1, dot by dot. The PS3 always draws
them. `TYRA_PC_POSTFX=1` or `0` in the environment overrides the choice for one
run, to compare. Checked: bloom beside
PCSX2's picture of `glow` and `lighting`; all seven by eye in a test that turns
them on one by one, the same on PC and in RPCS3. The rays themselves were not
compared with a PS2's picture. Not checked: speed on a real graphics card.

### What the PC cannot stand in for

A passing check means the PC draws the same scene from the same game state.
It says nothing about these, which only PCSX2 (and, at the end, a real PS2)
can answer:

- **Memory.** The PS2 has 32 MB of RAM and 4 MB of VRAM. The PC has plenty,
  so a scene that runs out of memory on PS2 still runs on PC. Read MEM and
  VRAM on the HUD in PCSX2.
- **Frame time.** The PC is many times faster; a scene at 60 FPS on PC can be
  at 20 on PS2. Measure performance only in PCSX2 and, at the end, on
  hardware.
- **VU1 and GS paths.** The PC replaces the VU1 microprograms, VIF packets,
  the clipper and GS registers with OpenGL. A bug in a microprogram, a packet
  layout, texture upload to VRAM, or the GS's own rules (page geometry,
  16-bit buffers, the interlaced flicker filter) does not show on PC.
- **IOP side.** Sound is mixed by miniaudio, not the SPU2 (no reverb yet),
  and file and memory card access skip the IOP, so load times and streaming
  hitches differ.
- **Timing-driven behaviour.** Anything that measures real time (profilers,
  time-budgeted loading) behaves differently, which is why the check runs
  frame-locked.

## Design rules

- **The Xbox target reuses this layer.** `vendor/tyra/xbox`
  ([docs/xbox-target.md](xbox-target.md)) compiles every file here except
  `pc_platform.cpp`, `pc_pad.cpp` and `pc_rumble.cpp`, with `NXDK` defined: keep
  anything GLFW- or OpenGL-3.3-specific in those files, and the rest portable to a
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
