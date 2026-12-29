<p align="center">
  <img src="docs/img/omni-opening.gif" alt="Omni's opening: glowing paw prints walk in, a paw with runes on its toes is stamped inside a ring with the words Rune Paw Games, then the ring closes in to become the O of OMNI with a green, an orange and a blue dot. Below it: A Rune Paw Games Engine. Small credit line: Based on TyraX by doctorspider42 and Tyra by h4570." width="100%">
</p>

<h1 align="center">Omni Engine</h1>

<p align="center"><b>Make a game once. Play it on PC, PlayStation 2 and the original Xbox.</b></p>

<p align="center">
  <a href="https://github.com/Fett-Ohart/Omni-Engine/releases/latest"><img src="https://img.shields.io/github/v/release/Fett-Ohart/Omni-Engine?style=for-the-badge&label=release&color=6b4fb0&labelColor=0f3f44" alt="Latest release"></a>
  <a href="https://github.com/Fett-Ohart/Omni-Engine/actions/workflows/release.yml"><img src="https://img.shields.io/github/actions/workflow/status/Fett-Ohart/Omni-Engine/release.yml?branch=main&style=for-the-badge&label=release%20build&labelColor=0f3f44" alt="Release build status"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache--2.0-6b4fb0?style=for-the-badge&labelColor=0f3f44" alt="Apache-2.0 license"></a>
</p>

<p align="center">
  <a href="https://github.com/Fett-Ohart/Omni-Engine/releases/latest"><b>Download</b></a> ·
  <a href="#quickstart"><b>Quickstart</b></a> ·
  <a href="#gallery"><b>Gallery</b></a> ·
  <a href="#what-it-does"><b>Features</b></a> ·
  <a href="#example-projects"><b>Examples</b></a> ·
  <a href="docs/README.md"><b>Docs</b></a> ·
  <a href="CHANGELOG.md"><b>Changelog</b></a>
</p>

**Omni Engine**, or Omni for short, is a game engine with its own editor. You build the world by placing
things in it, wire up what happens in a visual graph, and press one key to play.

<p align="center">
  <img src="docs/img/omni-editor.png" alt="The Omni editor in its Rune Paw look, deep teal with purple highlights: tabs for Scene, Logic, Cinema and UI & HUD in the middle of the top bar, named buttons down the left side, the list of objects, the 3D view of the Motor District example with a car selected, and the car's properties on the right." width="100%">
</p>

> **Where it comes from.** Omni Engine is made by Rune Paw Games (it was called
> TyraX Omni before). It is based on [TyraX](https://github.com/doctorspider42/tyraX) by doctorspider42, which is built
> on the [Tyra](https://github.com/h4570/tyra) engine by h4570, and it would not
> exist without their work. It is an independent project, not affiliated with or
> endorsed by either author. What changed from TyraX is listed in
> [docs/omni-changes.md](docs/omni-changes.md). Where this page and the guides
> say *TyraX*, they describe a part Omni shares with it.

## See it running

<p align="center">
  <img src="docs/img/show-village-walk.webp" alt="A fox in a red scarf walks through a village of timber-framed houses with red and mossy roofs. Long grass moves in the wind, a campfire burns and the walk leads between two houses, out to open fields and a river." width="100%">
  <br>
  <sub><b>The Modern look, on PC.</b> The village of Rune Paw's own RPG, early in development. Grass that moves, sun shadows, water, clouds and drawn outlines on buildings.</sub>
</p>

<p align="center">
  <img src="docs/img/show-day-to-night.webp" alt="The same village as the hours fly by: afternoon light turns to sunset and then to a starry night, with the windows, door lamps and campfire glowing." width="100%">
  <br>
  <sub><b>Day turns to night.</b> The sun moves, and sky, light, fog and shadows follow. Lamps and windows light up the walls around them.</sub>
</p>

<p align="center">
  <img src="docs/img/show-house-insides.jpg" alt="Six furnished rooms: an inn with beds and a bar, a smithy with a forge, a shop, a herb house with a steaming cauldron, a fisher's home and a bedroom." width="100%">
  <br>
  <sub><b>Every house has an inside.</b> Six rooms from the same village, with fires that light the room.</sub>
</p>

### How detailed can it get?

<p align="center">
  <img src="docs/img/show-street-evening.webp" alt="A walk down a Paris street in the evening: past a green cafe with warm windows, red awnings and tables outside, under strings of coloured bulbs, towards a lit archway. The street lamps light the cobbles and throw shadows." width="100%">
</p>

<table>
  <tr>
    <td width="50%"><img src="docs/img/show-street-morning.jpg" alt="The same street corner in the morning sun: the green cafe, tables and a blue scooter on the cobbles, ivy on a yellow house, black street lamps, and the archway behind them."></td>
    <td width="50%"><img src="docs/img/show-street-archway.jpg" alt="Looking through the tall stone archway towards a courtyard with an old tree, ivy and flowers on both sides."></td>
  </tr>
</table>

**A street in the Modern look**, by evening and by morning, drawn by Omni and not
retouched. See-through glass and lamps that throw shadows are new in 2.30.0.

The same walk, measured live at 4K on a Radeon RX 6800:

| The street | Frames per second, on average | In the slowest 1% |
|---|---|---|
| Morning | 117 | 106 |
| Evening, 96 lamps | 94 | 70 |
| Evening, with [Sharp Enough](#sharp-enough-built-in) | 120 (the test's limit) | no late frame in 3,480 |

In our first test the evening ran at 75. Since then, the card first finds out what is in
front, and each spot asks only the lamps near it. The picture stays the same.

<sub>Measured 2026-12-22 with a Ryzen 7 5800X3D and a test build of 2.30.0. With Sharp Enough the 3D was drawn at 68% size on average; the other two are full 4K. In the evening, 8 of the lamps throw shadows. The clip was saved picture by picture, so it shows the look, not the speed.</sub>

<sub>Scene: [Amazon Lumberyard Bistro](https://developer.nvidia.com/orca/amazon-lumberyard-bistro), Open Research Content Archive (ORCA), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Changed: our own light and camera. The street was made by others and isn't part of a Rune Paw game. What is ours is the engine that draws it.</sub>

<p align="center">
  <img src="docs/img/show-detailed-models.webp" alt="A stone courtyard in sunlight. The camera glides round a leather flight helmet with goggles and a breathing hose on a wooden stand. A dark science fiction helmet, a wooden lamp post, a red chair, a toy car and a corset on a stand are around it." width="100%">
  <br>
  <sub><b>Finely detailed models.</b> Leather, metal, glass and wood that each catch the light their own way.</sub>
</p>

How much of this can it draw? We filled the courtyard with models like these and
measured it at 4K on a Radeon RX 6800:

| Models in the courtyard | Triangles drawn per frame | Frames per second |
|---|---|---|
| 23 | 4.4 million | 120 (the test's limit) |
| 67 | 12.0 million | 112 |
| 133 | 24.2 million | 87 |
| 265 | 46.3 million | 54 |

<sub>Measured 2026-12-21 at full 4K, shadows included, with a test build of what became Omni 2.28.0. The clip is a smaller arrangement, filmed separately. Models: CC0, from [Khronos' glTF Sample Assets](https://github.com/KhronosGroup/glTF-Sample-Assets).</sub>

<table>
  <tr>
    <td width="50%"><img src="docs/img/show-car.webp" alt="Motor District: an orange muscle car speeds down a city street with blue nitrous flames, past traffic lights and brick buildings."></td>
    <td width="50%"><img src="docs/img/show-aster.webp" alt="Aster, the Tide Observatory: the camera glides over a garden with blue pools, cypress trees and lit lamps towards a domed observatory."></td>
  </tr>
  <tr>
    <td align="center"><sub><b>The Classic look:</b> <a href="examples/vehicle-playground">Motor District</a>. Driveable cars, traffic lights that notice when you run them, and damage.</sub></td>
    <td align="center"><sub><b>The Classic look:</b> <a href="examples/showcase">Aster, the Tide Observatory</a>. A garden to walk through, with its own camera film at the start.</sub></td>
  </tr>
</table>

Both of these come with the engine and are made for a real PlayStation 2. They
were filmed here from their PC builds.

### Sharp Enough, built in

When a scene suddenly gets heavy, a Modern game draws its 3D a little smaller for
a moment, so the game stays smooth. Menus and text stay sharp. It started as our
free [Godot plugin](https://github.com/Fett-Ohart/Sharp-Enough), and since 2.28.0
it is part of Omni ([how it works](docs/pc-target.md)). It remembers how heavy a
place was, so it is ready when you come back; before other heavy moments, such as
a storm, the game's code can give it a heads-up.

<p align="center">
  <img src="docs/img/show-sharp-enough.png" alt="Late frames in a 20 second run with four sudden heavy moments, on a Radeon RX 6800 at 4K and 120 Hz. Built into Omni: 723 with Sharp Enough off, 2 with it on, 0 with a heads-up. The plugin in Godot 4.8: 745 off, 97 on, 55 with a heads-up." width="100%">
</p>

The two scenes are different, each made equally heavy for its own engine. So this
shows how much Sharp Enough helps in each one, not which engine is faster.

### Why use it

- **One project, three systems.** The same project builds for PC, PlayStation 2 and the original Xbox.
  PlayStation 3 and Xbox 360 are early: tested in emulators, not yet on real consoles.
- **Classic or Modern, per project.** *Classic* is the console look, the same on all three systems. *Modern* is
  the newer look for PC games. The editor shows it while you build, but for now a
  Modern game itself is written in C++ ([how it works](docs/modern-view.md)).
- **Press one key and play.** The editor stays connected while the game runs, so you can move things and change logic without starting over.
- **No code needed to start** a Classic game. Wire up what happens in a visual graph, and write C++ when you want more.
- **Built for small machines.** A PlayStation 2 has 32 MB of memory, and the tricks that make a city fit in there help everywhere.
- **Free and open source.** Use it, change it, sell what you make with it.

## One project, three systems

<p align="center">
  <img src="docs/img/omni-systems.jpg" alt="Omni on three systems. PlayStation: the showcase example in the PCSX2 emulator (PlayStation 2) and the Motor District driving example in the RPCS3 emulator (PlayStation 3, an experiment). PC: the showcase example running natively on Linux. Original Xbox: Motor District in the xemu emulator." width="100%">
</p>

One editor and one project file:

| System | State | Guide |
|---|---|---|
| **PlayStation** (blue) | **PlayStation 2:** everything TyraX does. Work for the other systems is checked so it never changes the PS2 build's machine code.<br><br>**PlayStation 3, an experiment:** built with the open-source PSL1GHT kit only (*Build > Build for PS3*, on Linux). The showcase and other editor-made examples run in the RPCS3 emulator with animation, sound and the controller, and can be made into a package that installs. Most of the [Modern look](docs/ps3-target.md#the-modern-look) is drawn there too. Not tried on a real console yet. | **PS2:** [native toolchain](docs/native-toolchain.md), [real PS2](docs/ps2link-setup.md)<br><br>**PS3:** [ps3-target](docs/ps3-target.md) |
| **PC** (orange) | Native Linux first, plus Windows and macOS, on OpenGL 3.3, or Vulkan 1.3 if you build it so. Each project is *Classic* (the same picture on all three systems, the default) or *Modern* (adds sun shadows, grass, water and light per pixel for PC games). Editor projects build and run, with lights, fog, shadows, camera feeds, mirrors, rain and ground cover. A parity check compares PC frames against PCSX2, so the PC can stand in for quick tests, and soak runs leave it playing for hours. | [pc-target](docs/pc-target.md), [Classic or Modern](docs/modern-view.md), [soak-runs](docs/soak-runs.md) |
| **Original Xbox** (green) | Early but real. Built with the open-source nxdk only. Editor-made examples boot in xemu, up to the Motor District roads example with traffic. Lighting and skinning run on the Xbox GPU, with compressed textures (plus optional sharper Xbox-only ones), 720p/480p/widescreen and 4x anti-aliasing. Xbox controllers (pressure buttons, rumble) and an optional install to the hard drive work. | [xbox-target](docs/xbox-target.md), [hdd-install](docs/hdd-install.md) |
| **Xbox 360** (green) | **Early: tested in the Xenia emulator, not yet on a real console.** Built with the open-source xsdk only, never Microsoft's kit (*Build > Build for Xbox 360*, on Linux). Editor-made examples run with animation, sound, saved games, split screen and the controller, and most of the [Modern look](docs/xbox360-target.md#the-modern-look) is drawn too. Still missing: how fast it runs on a console, music and two controllers (not tried yet), and in the Modern look lamp shadows and what shiny things show around them. | [xbox360-target](docs/xbox360-target.md) |

What is still missing on PC and Xbox is tracked in [docs/backlog.md](docs/backlog.md),
and on PS3 and Xbox 360 in their status tables ([PS3](docs/ps3-target.md#status),
[Xbox 360](docs/xbox360-target.md#status)).

### What Omni adds

On top of what it shares with TyraX, Omni has:

- **Every open upstream pull request merged in**, including roads, traffic,
  weather and street lamps ([roads](docs/roads.md), [weather](docs/weather.md)),
  cloth and wind ([cloth](docs/cloth.md)), foot IK, weapons and melee
  ([weapons](docs/weapons.md)), and the unmerged ground-cover branch: grass
  that grows on painted terrain and bends in the wind ([ground-cover](docs/ground-cover.md)).
- **Wet surfaces on any material**: mark a material wet and it darkens and
  shines with the weather ([weather](docs/weather.md)).
- **Skin overlays** on animated characters: grime, damage and running water,
  drawn only on the triangles they cover ([skin-overlays](docs/skin-overlays.md)).
- **A world detail dial** that turns the whole world's texture resolution up or
  down while the game runs ([world-detail](docs/world-detail.md)).
- **Several live lights adding up on one surface** ([multi-light](docs/multi-light.md)).
- **Animated characters skinned on the PS2's VU1**, not the main CPU: a
  detailed hero costs about half the frame time it did ([vu1-skinning](docs/vu1-skinning.md)).
- **Faster streaming**: rooms load from disc in one background sweep as room
  packs with ready-to-use textures, and layers stream in without long frame
  freezes ([streaming-layers](docs/streaming-layers.md)).
- **Lighter models**: smooth normals, triangle strips, model trim and
  seam-aware LOD tiers, and model geometry shared between instances.
- **Doorways you can rewire** at runtime (Set Portal Target) and objects seen
  only in mirrors and camera feeds ([portals](docs/portals.md), [texture-feeds](docs/texture-feeds.md)).
- **An optional hard-drive install**: the disc always works; Xbox (and, opt-in,
  PS2) can copy it to the hard drive for faster loads ([hdd-install](docs/hdd-install.md)).

Every change, one row per merged pull request, is listed in
[docs/omni-changes.md](docs/omni-changes.md).

Pictures on this page come from the engine's example projects, except the village
and its rooms, which are from Rune Paw's own RPG, the courtyard, which is a
speed test, and the detailed street, which is credited beside it.

---

## The editor

Sculpt terrain, drop in models and lights, wire the gameplay in a visual flow
graph — then press **one key** and a PS2 runs your world. PCSX2, or a real
console over ethernet.

Under the hood Omni writes the game as ordinary C++ against the engine and
compiles it with a native PS2DEV + OpenVCL toolchain. Scene object values compile
once for fast object iteration; game subsystems compile in parallel with an
automatic CPU job count ([details](docs/native-toolchain.md#parallel-game-compilation)).
Both halves live in this repo — the editor and the engine (`vendor/tyra/engine`) —
and the generated sources are yours to take over, file by file, whenever you
want them.

While the game runs, the editor stays attached: drag an object and it moves on
the console as you drag, hot-patch a flow graph with no rebuild, put a
breakpoint on a node and step through it, or rewind the console to where it was
a few seconds ago. A release build carries none of that — and proves it with an
audit.

And the ceiling is nowhere near 2002: baked global illumination with light
probes, portals you walk through, reflections **ray-traced per pixel on VU0**,
an upscaler that draws only the smoke and haze at a quarter of the pixels (**2.5× on a real console**), driveable cars on
terrain-following roads, split-screen co-op, NPCs that find their way around
walls.

The editor is C++20 + Dear ImGui (docking) + GLFW + OpenGL 3.3, one source tree
for **Windows, Linux and macOS**.

> [!NOTE]
> *PlayStation* and the PlayStation button symbols are trademarks of Sony Interactive Entertainment. Omni is an independent project, not affiliated with or endorsed by Sony.

> [!TIP]
> This file is the map. Every feature has a guide in **[docs/](docs/README.md)** —
> that index is the manual, and the same pages are baked into the editor, where
> the built-in [AI Assistant](docs/ai-chat.md) answers from them.

## Gallery

Every game frame below is **[Motor District](examples/vehicle-playground/README.md)**,
one of the example projects, captured from the running game in PCSX2 with the
devkit's own frame grab (`--capture-frame`) and stretched to the 4:3 a television
would show. Nothing is retouched; the speedometer and NOS gauge are the game's
own HUD.

<table>
  <tr>
    <td width="50%"><img src="docs/img/readme-district-day-start.png" alt="Motor District by day: the orange Ravager on the start line between a purple and a red car, apartment blocks and a garage behind"></td>
    <td width="50%"><img src="docs/img/readme-district-day-drive.png" alt="The Ravager at 80 km/h between brick apartment blocks, approaching a zebra crossing"></td>
  </tr>
  <tr>
    <td align="center"><sub><b>Day.</b> Three Blender-built cars on the start line; press Square to swap.</sub></td>
    <td align="center"><sub><b>80 and climbing.</b> Thirteen terrain-following roads with rounded junctions, forks and corners, a railway and a tram line, CC0 city scenery.</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/img/readme-district-night-start.png" alt="The same start line at night: street lamps cast pools of light, apartment windows glow, stars overhead"></td>
    <td width="50%"><img src="docs/img/readme-district-night-drive.png" alt="Driving at night between lit apartment blocks, street lamps with visible light cones along the road"></td>
  </tr>
  <tr>
    <td align="center"><sub><b>Night.</b> One pause-menu toggle flips the district to its night grade.</sub></td>
    <td align="center"><sub><b>Street lamps, light beams, lit windows</b> — rendered on the PS2 engine.</sub></td>
  </tr>
</table>

<p align="center">
  <img src="docs/img/readme-editor-district.png" alt="The TyraX editor with Motor District open: the Project panel with the main, dense and procedural scenes on the left, the 3D viewport in the middle showing the three cars on the road with the Ravager selected under a move gizmo, a street lamp with its light cone, and the Properties panel for the selected vehicle on the right" width="100%">
  <br>
  <sub><b>The same place in the editor</b> — the Ravager selected, its vehicle properties on the right. <code>F5</code> and it is on the console.</sub>
</p>

### More worlds

Four more of the [example projects](#example-projects), booted in PCSX2 with
only the debug overlays (FPS, memory, profiler) switched off. The Aster frame is a grab of the emulator window; the
other three are the game's own `--capture-frame`. All are stretched to 4:3.

<table>
  <tr>
    <td width="50%"><img src="docs/img/readme-showcase-aster.png" alt="Aster, the Tide Observatory: a tiled garden with a long turquoise pool leading to a domed observatory, cypress trees in terracotta planters, lamp posts and stone arcades, with the on-screen hint to find three brass lenses"></td>
    <td width="50%"><img src="docs/img/readme-impostor-grove.png" alt="The impostor grove: a stone path winding through generated birch and oak trees towards a ruined stone gateway"></td>
  </tr>
  <tr>
    <td align="center"><sub><b><a href="examples/showcase">showcase</a></b> — Aster, the Tide Observatory: a playable coastal garden with a planetarium, lenses to find and a guided tour.</sub></td>
    <td align="center"><sub><b><a href="examples/impostor-grove">impostor-grove</a></b> — generated trees that turn into two-triangle impostors with distance.</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/img/readme-night-walk.png" alt="Night walk: a brick warehouse wall at night lit by a street lamp, with a green shipping container and a pallet in the yard"></td>
    <td width="50%"><img src="docs/img/readme-gi-showcase.png" alt="The GI showcase: a white room with a red wall on the left whose colour bleeds onto the floor and a white column, and a small cat model standing on the floor"></td>
  </tr>
  <tr>
    <td align="center"><sub><b><a href="examples/night-walk">night-walk</a></b> — a dark backlot lit by lamps and the torch you carry.</sub></td>
    <td align="center"><sub><b><a href="examples/gi-showcase">gi-showcase</a></b> — station 1 of the baked-GI tour: the white pillar and wall pick up the red wall's colour from bounced light.</sub></td>
  </tr>
</table>

## At a glance

<table>
  <tr>
    <td align="center" width="25%"><h3>48</h3><sub>example projects, each with its own README</sub></td>
    <td align="center" width="25%"><h3>200+</h3><sub>guides in <a href="docs/README.md"><code>docs/</code></a>, baked into the editor</sub></td>
    <td align="center" width="25%"><h3>1 key</h3><sub>from the viewport to a running PS2 (<code>F5</code> / <code>F6</code>)</sub></td>
    <td align="center" width="25%"><h3>0</h3><sub>devkit code in a release ELF — <a href="docs/devkit.md">audited on every release build</a></sub></td>
  </tr>
</table>

<table>
  <tr>
    <td width="33%" valign="top">
      <b>🎮 Real hardware, not a mock-up</b><br>
      <sub>The same ELF boots in PCSX2 or on a <a href="docs/ps2link-setup.md">real PS2 over ethernet</a>, assets streamed from your PC — no ISO, no SMB.</sub>
    </td>
    <td width="33%" valign="top">
      <b>🔴 A devkit that stays attached</b><br>
      <sub><a href="docs/live-link.md">Live Link</a>, <a href="docs/live-logic.md">hot-patched logic</a>, <a href="docs/live-debugger.md">breakpoints</a>, a <a href="docs/time-machine.md">time machine</a> and a <a href="docs/remote-pad.md">remote pad</a>.</sub>
    </td>
    <td width="33%" valign="top">
      <b>✨ Past the 2002 ceiling</b><br>
      <sub><a href="docs/global-illumination.md">Baked GI + probes</a>, <a href="docs/raytraced-reflections.md">VU0 ray-traced mirrors</a>, <a href="docs/portals.md">portals</a>, the <a href="docs/upscaler.md">BLSS upscaler</a>.</sub>
    </td>
  </tr>
  <tr>
    <td width="33%" valign="top">
      <b>🧩 Gameplay without boilerplate</b><br>
      <sub>A visual <a href="docs/custom-flow-nodes.md">flow graph</a>, Unity-style <a href="docs/object-scripts.md">C++ object scripts</a>, menus, HUD, saves, cutscenes.</sub>
    </td>
    <td width="33%" valign="top">
      <b>🚗 Cars and roads</b><br>
      <sub><a href="docs/roads.md">Terrain-following streets</a>, <a href="docs/vehicles.md">driveable and AI vehicles</a> with damage, and a <a href="docs/blender-vehicle-modeling.md">Blender tutorial</a> to make your own.</sub>
    </td>
    <td width="33%" valign="top">
      <b>🧠 Your code, your game</b><br>
      <sub>Generated C++ you can take over file by file, and <a href="LICENSE-EXCEPTION.md">no conditions</a> on the games you ship.</sub>
    </td>
  </tr>
</table>

## Quickstart

**Just use it:** grab a package from the
[latest release](https://github.com/Fett-Ohart/Omni-Engine/releases/latest) — the
`TyraX-Setup-<version>.exe` installer on Windows, or on Linux the
`tyrax-<version>-linux-x86_64.tar.gz` (unpack anywhere, no root) or the `.deb` /
`.rpm`, There is no ready-made macOS download yet; build it from source there. All of them bring the engine and the PS2 tools with them, and the
editor tells you when a newer build is out — [Installing and
updating](docs/updates.md). The installer, the tarball and the Mac app update
themselves; a `.deb` or `.rpm` is your package manager's to update.

**Windows — build it**

```powershell
scoop install mingw cmake ninja      # editor toolchain (+ optional: scoop install ccache)
./build.ps1 -Run                     # everything else, including the first-run setup
```

**Linux**

```bash
./setup.sh --deps                    # system packages, for BOTH halves (see below)
./build.sh --run                     # everything else, including the first-run setup
```

That first line is the only one that needs root, and it covers the editor
*and* the games: the compiler and the X11/Wayland/GL headers the editor links
against, `zenity` for the file dialogs, `ccache`, plus `curl`, `tar` and
`rsync`, which the Docker-free PS2 toolchain uses to fetch, unpack and sync
itself on the first **Build & Run**. It knows apt, dnf, pacman and zypper; on
anything else it prints the package list and stops. **No Docker anywhere in
this path** — see [the native toolchain](docs/native-toolchain.md).

**macOS — build it** (Apple silicon or Intel)

```bash
xcode-select --install               # clang, once
./setup.sh --deps                    # Homebrew packages, for BOTH halves (no root)
./build.sh --run
```

`--deps` installs `cmake ninja git ccache` for the editor and, for the games,
`gmp mpfr libmpc zstd`, which the macOS PS2DEV compilers load from Homebrew
(make, rsync, curl and tar are the system's own). Games build natively with the same pinned PS2DEV + OpenVCL as on
Linux - [the native toolchain](docs/native-toolchain.md#macos).

**There is no setup step to forget.** On a fresh clone (or a stale worktree)
the build script notices that `vendor/` is missing something and runs
`setup.ps1` / `setup.sh` itself — fetching dependencies at pinned commits,
checking the toolchain, configuring CMake. The one thing it cannot do is
install *system* packages as root — that is what the first line above is for —
and when something is missing, it stops and names the exact command to run.

Run `cmake --build build --target check-ui` to check the Assets actions and fail on duplicate ImGui IDs; see [UI scripting](docs/ui-scripting.md).

Flags: `-Run`/`--run`, `-Clean`/`--clean` (from scratch), `-Dev`/`--dev` (a
fast-to-rebuild `-O1` build in its own `build-dev/` — too slow for host bakes
or benchmarks). ccache/sccache is picked up automatically if it is on `PATH`.
From `cmd.exe`, `build.cmd` / `setup.cmd` wrap the PowerShell scripts.

**Windows is MinGW-w64 GCC only — MSVC cannot build this.** The PS2 project
templates in `src/templates.cpp` are raw string literals far past MSVC's hard
16380-byte cap (*C2026 string too big*), and no flag lifts it. Point VS's CMake
settings at the scoop MinGW kit, or just use `build.ps1`.

Then, in the editor:

1. **New project** on the [start page](docs/start-page.md) (or `File > New
   Project`, `Ctrl+N`) — what it starts as (first person / third person /
   empty), name, location, ground, size and world scale. The start type is
   fixed for the project's life; everything else is editable later. Or open a
   copy of one of the bundled examples from the same page.
2. The *Viewport* shows the terrain (drag to orbit, scroll to zoom).
3. **Build & Run** (`F5`) — the first build downloads the pinned official
   PS2DEV archive, compiles the in-tree OpenVCL tools and then the whole
   engine: about **fifteen minutes on six cores, once** (measured on Linux —
   six for the toolchain, eight for the engine). Later builds take seconds,
   and PCSX2 boots the ELF automatically.

## Requirements

**Windows, Linux or macOS**, [PCSX2](https://pcsx2.net/) with a BIOS, and on Windows
WSL with a Debian/Ubuntu distribution. No Docker in the default path.

<details>
<summary><b>The full list, and the one path-length trap</b></summary>

- **Windows, Linux or macOS** (11+, Apple silicon or Intel).
- On Windows, WSL with a Debian/Ubuntu distribution. The installer can
  optionally prepare its host packages and pinned PS2 toolchain; the same
  explicit bootstrap is available in `tools/toolchain/prepare-host.*`. On
  Linux and macOS nothing extra is needed — the toolchain runs on the host. Docker is an
  optional fallback only.
- [PCSX2](https://pcsx2.net/) with a BIOS configured (auto-detected in
  `Program Files\PCSX2`, on `PATH`, in `/usr/games`, as a flatpak or an
  AppImage, or as `PCSX2.app` in `/Applications` / `~/Applications`; any other
  location goes in `Edit > Preferences`).
- **On Linux, `./setup.sh --deps` installs everything below.** It is listed
  here so you can install it by hand on a distro it does not know:
  - *the editor* — CMake, Ninja, GCC, git, pkg-config, and the development
    headers for GL, X11 (Xrandr, Xinerama, Xcursor, Xi), xkbcommon and
    Wayland (+ `wayland-protocols`);
  - *the games* — `curl`, `tar` and `rsync`, used to fetch, unpack and sync
    the pinned PS2DEV toolchain on the first build. `tools/toolchain/prepare-host.sh
    --check` reports these on their own, and `--install` gets them via apt;
  - *optional* — `zenity` (or `kdialog`) for the native file dialogs, and
    `ccache`, which the build picks up off `PATH` automatically.

  On Windows the editor toolchain is `scoop install mingw cmake ninja`; the PS2
  side lives inside WSL. On macOS it is the Xcode Command Line Tools plus the
  Homebrew list above (`./setup.sh --deps`); file dialogs use the system's own
  panels through `osascript`.
- **Keep the project path short.** PCSX2's `host:` loader silently refuses an ELF
  path longer than ~145 characters — the game never starts and nothing is logged.
  The editor warns in *Output*. Build & Run passes an absolute native path;
  invoking PCSX2 by hand should do the same, because its host loader can rebase
  a relative `-elf` path below `bin/` and leave only a black screen.

</details>

## What it does

Each line links to its guide; the full index is [docs/README.md](docs/README.md).

**World & assets**

- **Scenes and objects** — primitives, models, lights, markers and gameplay
  volumes, each in its own `objects/<id>.json` so a team edits different objects
  without git conflicts. Picking, gizmos, rubber-band selection,
  [surface snapping and cursor-following paste](docs/object-placement.md),
  [mesh-accurate selection with a right-click list of what is under the cursor](docs/object-selection.md),
  [persistent object groups](docs/object-groups.md),
  [offscreen model culling](docs/editor-performance.md),
  [orthographic and axis views](docs/orthographic-views.md), and a viewport that
  can rasterize, shade and colour the way
  [the console does](docs/ps2-viewport.md) — GS raster, per-vertex flat-shaded
  lighting, 16-bit colour with the GS dither, and the lights' own
  [visible beams](docs/flashlight.md) drawn the game's way.
- **[Shadows](docs/shadows.md)** - a one-quad blob with an optional baked,
  yaw-following silhouette on every renderable object, a real projected silhouette, or one
  **baked into a projected decal**, chosen per object; the cheap one works on a
  static prop too. The baked one is traced here and costs the console one draw
  call per atlas page however many shadows there are — the only static shadow
  that lands on a textured wall or an imported model, which a lightmap cannot.
  A scene's spot lights can carve per-pixel shadow volumes of their own, so a
  street lamp stops lighting the alley behind the wall it hangs on.
  Small ground-shadow sets stay resident within a bounded scene-load budget.
- **[A torch you hold](docs/flashlight.md)** - a per-pixel projected pool that
  lands on walls and props, an offset that takes the light out of the
  player's eye, where it could only ever cast shadows nobody can see, and
  shadow volumes that carve a big model's real outline (the build decimates a
  shadow proxy for it), not its bounding box.
- **[Terrain](docs/terrain.md)** — optional per scene, sculpted with a brush and
  [painted with blended material layers](docs/terrain-painting.md), with
  [ground cover](docs/ground-cover.md): grass that grows by itself on a painted
  material and thins out with distance.
- **Models** — [one importer](docs/model-import.md) for `.obj`/`.glb`/`.fbx`
  with a preview, pack splitting and optimization; `.obj` compiled into a binary
  [`.tmdl` with distance LOD](docs/model-pipeline.md), and
  [`.glb`/`.fbx` animated models](docs/animated-models.md) with a non-destructive
  clip editor that can also
  [borrow clips from another rigged file](docs/animation-import.md) — drop a
  Mixamo download onto a character you already have.
- **[Asset Browser](docs/asset-browser.md)** — a real file manager over `res/`
  that knows who references every asset and moves files with their references.
- **[Comments](docs/comments.md)** — notes pinned into the scene, drawn as a
  message icon, with optional always-expanded text from the View menu.
  Editor-only: nothing about a note reaches the game.
- **[Materials and texture painting](docs/material-painting.md)** — searchable library, direct object material editing, `.mtl`
  authoring, a layer stack painted onto your own mesh, UV unwrap/validator, and
  [raytraced map bakes](docs/material-baking.md) with smart masks.
- **Generators** — [procedural scatter graphs](docs/procedural-generation.md) with road avoidance or path scattering, material footprints and model overlap checks,
  baked to chunk meshes with a reversible freeze or [run on the EE](docs/procedural-runtime.md), with [packed vertex storage and optional VU1 decoding for eligible chunks](docs/procedural-runtime.md#native-vif-storage),
  [prefabs](docs/prefabs.md), the [Tree Generator](docs/tree-generator.md) with Blender-baked forest and hero foliage,
  [GPU/CPU impostors with 4/8/16 views plus one-material hull proxies](docs/impostors.md) and
  the [Drone Generator](docs/drone-generator.md) for ambient music.
- **[Character Generator](docs/character-generator.md)** builds playable characters on
  five meshes with custom torsos and limbs, 76 body and face sliders, a 50-bone rig and 87 clips.
  Bare Man and Woman presets and four face textures are available.
  Its 35 wardrobe choices include a cyberpunk set with clear plastic, seven hairstyles modelled as hair cards (six earlier ones kept as "old"), five tops, three trousers,
  a skirt, a dress, two pairs of shoes, two caps, two pairs of glasses and gloves. Players can
  switch characters and dress them in the in-game creator.
- **[World scale](docs/world-scale.md)** — one number that keeps imported reality
  the size your own content is.

**Look**

- **Lighting** — directional light, point and spot lights (baked or dynamic, with
  flicker), light beams, blob and projected shadows, lens flare and god rays.
- **Baked realism** — [global illumination + light probes](docs/global-illumination.md),
  [ambient occlusion](docs/ambient-occlusion.md) — scene contact shadows plus
  automatic per-model self-AO multiplied into each model's own texture, for no
  extra VRAM — [pre-lit models](docs/prelit-models.md) for per-pixel static
  light on a textured surface, and a [day/night cycle](docs/day-night-cycle.md)
  the whole bake follows, under a [painted sky](docs/sky-texture.md) if you want one,
  graded with full-screen [colour looks](docs/color-grading.md).
- **Surfaces** — [emissive materials](docs/emissive-materials.md),
  [sphere-mapped chrome](docs/reflective-materials.md) that mirrors the whole town
  as [boxes](docs/reflective-materials.md#static-scenery-in-the-probe-11610) over a
  [cheap coloured ground](docs/reflective-materials.md#the-ground-stand-in-11610), Mirror objects,
  [VU0-raytraced mirrors](docs/raytraced-reflections.md),
  [live texture feeds](docs/texture-feeds.md) and [portals with visible lamp effects](docs/portals.md).
- **Particles** — a [particle library](docs/particles.md): effects made once,
  used by emitters and vehicle tyre smoke, with additive fire and generated
  smoke / flame / glow textures.
- **Screen** — sky, fog, bloom, film grain, [motion blur](docs/motion-blur.md)
  and your own [`.screenfx` effects](docs/custom-screen-effects.md), plus
  [TV safe areas](docs/safe-areas.md) to frame against.
- **Frame delivery** — the [upscaler (BLSS)](docs/upscaler.md) - the whole
  scene or only its particles at a reduced raster, switchable from a flow graph,
  including automatic native/reduced resolution recovery from missed fields,
  [frame extrapolation](docs/frame-extrapolation.md) and
  [triple-buffered pacing](docs/frame-pacing.md).

**Gameplay & logic**

- **[Flow graph](docs/flow-graph.md)** — visual logic (triggers → actions), extensible with your own
  [`.flownode` nodes](docs/custom-flow-nodes.md).
- **[Object scripts](docs/object-scripts.md)** — Unity-style C++ components in
  `src/scripts/`, a directory the editor never touches, with a
  [script API](docs/script-api.md) that does everything a flow node does
  (raycasts, sounds, events shared with graphs, save data, HUD) and names your
  project's sounds, scenes and objects as typed constants. Members marked
  `[[tyra::prop]]` are set per object in Properties, and reusable code travels
  between projects as [script extensions](docs/script-extensions.md) (one
  ships: *Essentials*).
- **Player and physics** — FPP / third-person / noclip player entities with
  [walk, run and sprint speeds](docs/player-speeds.md),
  [rigid bodies that collide as their mesh's convex hull](docs/physics.md), [collision boxes and invisible walls](docs/collision-boxes.md), pickable and usable
  objects, and [two-player shared or split screen](docs/multiplayer.md).
- **[Conversations](docs/conversations.md)** — people who talk, answers to pick,
  conditions, and a memory of what was said, with a voice recording for any line.
  A game that keeps its story in its own files gets a [Story Map](docs/story-map.md)
  of its conversations and quests.
- **World state** — [areas](docs/areas.md),
  [streaming layers](docs/streaming-layers.md),
  [world facts](docs/world-facts.md), runtime spawning and the
  [endless scroller](docs/endless-scroller.md).
- **[Roads](docs/roads.md) and [vehicles](docs/vehicles.md)** — [draw roads in the viewport](docs/roads.md#drawing-roads) with snapping that makes the T's, crossings and corners for you and [presets](docs/roads.md#road-presets) for the whole look (city street, boulevard, highway, railway, ...), [lamps that light the street at night and rain with wet roads, puddles and car lights mirrored in them](docs/weather.md), [road traffic](docs/traffic.md) that drives the lanes by itself, changes lanes, and obeys stop lines and working traffic lights (an On Red Light Run node catches the player), terrain-following streets with automatic rounded junctions, T's, forks and corners, kerbs and pavements that follow the fillets, [bridges and overpasses](docs/roads.md#bridges-format-128), [railway and tram tracks](docs/roads.md#rails-and-tram-tracks-format-126) with level crossings, painted junctions, placed road details (manholes, gullies, patches, cracks, oil), [street furniture](docs/roads.md#street-furniture-format-129) (lamps, trees, bollards, signs and traffic lights generated from the roads, [breakable](docs/roads.md#breakable-furniture-format-137) Need for Speed style), [road streaming](docs/roads.md#road-streaming-format-130) by distance for big maps (its baked rows [read from a file](docs/roads.md#tables-on-disk-format-132) piece by piece) and [generated road textures](docs/road-textures.md), driveable and AI cars, model and sound authoring, damage and live previews. Try [Motor District](examples/vehicle-playground/README.md) or follow the [Blender vehicle tutorial](docs/blender-vehicle-modeling.md).
- **[NavMesh + NPC AI](docs/navigation-ai.md)** — baked on the host, A* on the EE.
- **[Cinematics](docs/cutscenes.md)** — the Cutscene Director, fed by keyframes
  or by a [phone-recorded 6DoF take](docs/camera-takes.md) or the
  [live phone viewfinder](docs/phone-camera.md).
- **Input** — [named actions and rebinding](docs/input-bindings.md),
  [button glyphs in text](docs/text-icons.md), and
  [USB keyboard & mouse](docs/keyboard-mouse.md).
- **Audio** — music, automatic PS2 WAV conversion, sound emitters, [voice priority](docs/sound.md) and
  [hardware reverb rooms](docs/reverb.md).

**The game around the game**

- **[Animated HUD](docs/hud-animation.md)** — sprites, live health/stamina bars,
  looped motion, show/hide transitions, one-shot effects and runtime text.
- Menus with [CSS-shaped stylesheets](docs/menu-styles.md) and scaffolded options
  screens (volume, controls, video mode).
- [Loading screens](docs/loading-screens.md) and boot splashes (stills or
  animated logos with sound and fades), after the animated TyraX logo,
  [credits rolls](docs/credits.md), and
  [memory card saves + checkpoints](docs/save-editor.md).
- [A bootable disc image](docs/disc-image.md) (*Project > Export PS2 ISO*) with a
  retail-shaped title ID, laid out in [load order](docs/disc-layout.md) - for
  PCSX2, a burned DVD-R or Open PS2 Loader.

**Performance**

- [Point-sampled textures](docs/texture-filtering.md) — Smooth, Pixel or Pixel
  close-up per project and per texture, previewed in the viewport.
- [Static batching for primitives and compact repeated models](docs/model-pipeline.md#compact-static-model-batching),
  [texture atlasing](docs/texture-atlasing.md), mesh LOD, draw distances and an
  adaptive overdraw budget for distant optional effects. A
  [draw distance no longer forces an object to draw alone](docs/model-pipeline.md#draw-distance-on-a-batch) —
  it groups the batch instead and cuts the whole batch off together.
- [See how static objects batch](docs/static-batching.md) — a panel and a
  viewport overlay showing what merged with what, what each batch costs in VU1
  packages, and the reason named for every object that stayed solo; plus a
  per-object opt-out for when one outlying member keeps a whole batch drawn.
- [Shared model geometry](docs/instance-sharing.md) — every copy of an
  imported model draws one model-space mesh under its own matrix and keeps only
  its lit colours: ~1.5 MB of EE RAM on the streamed big city.
- [Interleaved passes](docs/interleaved-passes.md) - batches and roads are
  drawn in between the objects, so the EE works while VU1 draws (-0.5 ms a
  frame in a dense scene); Auto times both orders and keeps the faster.
- [Dynamic light receivers](docs/dynamic-light-receivers.md) — optionally light
  only player models and the driven vehicle, with independent scene overrides.
- [Conservative occlusion culling](docs/occlusion-culling.md) — build-time
  inner proxies and a tiny CPU visibility buffer reject whole draw units behind
  solid walls, with per-object occluder and receiver opt-outs.
- [Triangle strips for static models](docs/model-pipeline.md#triangle-strips) —
  the build ships the strip beside the list, so a shared corner is packaged,
  transferred and transformed once instead of once per triangle; the
  [vehicle wheel batch](docs/vehicles.md) and the
  [projected-shadow receiver patch](docs/shadows.md) take one too.
- **[GS VRAM residency](docs/gs-vram.md)** — the frame buffers can be **16-bit**
  (with the GS's ordered dithering to keep skies from banding), which roughly
  doubles the texture budget, or **hybrid** (draw 32-bit, show a dithered 16-bit
  copy: half a buffer back, no banding in the blends, with optional
  [triple buffering](docs/frame-pacing.md#hybrid-triple-buffering)); a texture is charged the GS blocks it really
  spans instead of a flat pad; and the env-map and camera-feed render targets
  are reserved only for the projects that read them.
- **[VU1 clipping and the guard band](docs/vu1-clipping.md)** — geometry that
  merely leaves the screen is not clipped at all: it is drawn ~7× wider than the
  picture and the GS scissor crops it, so only near-plane crossings pay for a
  real cut.
- The in-game [frame profiler](docs/profiling.md).
- [Static submission batching](docs/static-submission-batching.md) combines resident object draws while preserving draw order and texture lifetimes.
- [Retained static command data](docs/retained-static-commands.md): a static bag's VU1 command block is captured once and replayed, so only the matrix, the light and the culling are rebuilt per frame.
- [VU1 arithmetic and DMA cache-flush cost](docs/vu1-and-dma-cache-cost.md): what a VU1 cycle per triangle costs on a physical PS2, measured.
- [Renderer work, checked on a second map](docs/engine-performance-on-a-second-map.md): the control that says it is the engine and not the showcase.
- [Attributing render submission](docs/render-submission-attribution.md): opt-in counters that account for the whole `beginFrame`..`endFrame` block, not just the static pipeline, down to a zero residual.
- [Not re-baking wheels that did not move](docs/wheel-rebake-skip.md): the vehicle wheel batch skips a rig whose inputs did not change, and keeps its `bboxVersion` when the vertices are byte-identical.
- A [physical PS2 timeline](docs/hardware-profiler.md) in the editor and HTML/Perfetto, with hierarchical EE scopes, actual render jobs and explicit observer-cost controls.
- [Frame pipeline flow nodes](docs/frame-pipeline-flow-nodes.md): deferred runtime switching and a requested-state getter, with repeated requests preserving overlap.
- [TyraX2 frame pipeline](docs/tyrax2.md): ordered frame recording and EE/GPU overlap, enabled for new projects with explicit legacy opt-out, [partial geometry reuse](docs/tyrax2-full-throttle.md), [terrain strip refinement](docs/tyrax2-strip-subranges.md) and reproducible hardware controls; [private SPR/CALL trials](docs/tyrax2-spr-call-runtime-2026-10-04.md) preserve measured results and exact prototype sources.
- [On-demand render costs](docs/profiling.md#on-demand-render-cost-178): debugger phase/object timings, sortable by name, cost or delta, with baseline comparison and CSV export on PCSX2 and PS2.
- The [VU framework](docs/vu-framework.md): describe a microprogram in C++,
  generate both sides of it and run it in a host simulator with no PS2 —
  and [compose VU1 programs out of stages](docs/vu-authoring.md), or write a
  VU0 compute kernel, with no assembly.

**Iterating on a running game** — the [devkit](docs/devkit.md) with per-channel
polling/report intervals, and a release build that provably carries none of it

- **Build & Run** in PCSX2 (`F5`), or on a
  [real PS2 over ethernet](docs/ps2link-setup.md) (`F6`).
- [Live Link](docs/live-link.md) (edit the running game),
  [Live Logic](docs/live-logic.md) (hot-patch a flow graph),
  [the Live Debugger](docs/live-debugger.md) (breakpoints, stepping, watches),
  [the script debugger](docs/script-debugger.md) (VS Code / GDB breakpoints in
  your C++ scripts, in PCSX2),
  [the time machine](docs/time-machine.md) (put the game back where it was) and
  [the Remote Pad](docs/remote-pad.md) (hold its controller, no focus needed).
- [The input recorder](docs/input-replay.md) — record a play session and perform
  it again on demand; `--replay` exits 0 when the run reproduced exactly, so a
  bug becomes a regression test.
- VU1 packet capture, self-reporting crashes, stable `TXE` CPU-exception codes
  with null-pointer/invalid-access diagnoses, and
  [logs split by severity](docs/log-panels.md).
- [UI scripting](docs/ui-scripting.md) — the editor drives itself by widget name.

**Team & AI**

- Git-friendly by construction, plus
  [live LAN collaboration sessions](docs/collaboration.md).
- The [AI Assistant](docs/ai-chat.md) (these docs are baked into the exe, and it
  can edit the project), [AI flow-graph generation](docs/ai-flow-graph.md), the
  [AI-agent CLI](docs/ai-tools.md) and
  [AI support files in projects](docs/ai-support.md).
- The [VS Code extension](docs/vscode-extension.md) for `.flownode`/`.screenfx`,
  [interface themes](docs/editor-theme.md), and
  [format versioning and migrations](docs/format-versioning.md).
- [Windows installer, Linux tarball/`.deb`/`.rpm` and a notarized macOS `.dmg`, released on every push](docs/updates.md),
  with an update check the editor makes itself (and one checkbox turns off).
- **New project** (`File > New Project`, `Ctrl+N`) — name, location (defaults to the folder set in `Edit > Preferences > New projects`, otherwise `~/TyraProjects`), the **world scale**, flat terrain size (width × depth in world units, **100 × 100** by default) and one of three **presets**: **FPP (first person)** — a Player entity you walk with the left analog stick and look around with using the right one; **Third person** — the same Player entity with the camera on a boom behind it, its avatar being that object's own animated model (`.glb`/`.fbx`, assigned later in *Properties* — the rig and the movement work without one); or **Empty (no objects)** — an empty scene whose camera does not move on its own: add a player, or drive the camera from your own code, a Camera object or a cutscene. (The camera still circles the terrain in any scene that has no Player object *and* a non-zero `Preferences > Camera > Orbit speed`; the Empty preset just starts that at 0, and projects made before this keep their turntable.) The preset is **fixed for the project's life**: it decides which game-template sources are generated, and those are user-ownable, so switching afterwards would either overwrite your work or leave an owned source no longer matching what the project builds. `Project > Preferences` shows it greyed out and says so; the player's own camera settings (mode, boom distance/height/shoulder, camera style) stay editable on the Player object. Generates a complete Tyra game project: `Makefile`, `docker-compose.yml`, C++ sources rendering the scene (StaticPipeline, no asset files needed) and the single `<name>.tyra` project file. **World scale** — how many world units a real-world meter is ([docs/world-scale.md](docs/world-scale.md)) — is asked here because it is the one setting that is genuinely awkward to change later: it deliberately rescales nothing, so a world built at the wrong scale stays that size. The metric-by-definition defaults follow the choice, so the FPP preset is a 1.8 m player walking 5 m/s whatever you pick. A fresh project is also set up for **authoring** rather than shipping: the **debug** build profile with **Live Link** on (edit the running game; the overlays are one tick away) and **USB keyboard & mouse off**, so a pad game doesn't load drivers it never uses. New projects additionally start with **PAL picture: Full-height 576i** — on a PAL console the region-following interlaced mode boots the true 512-line frame instead of the letterboxed NTSC-size picture, which is what a 50 Hz signal is for; NTSC consoles are unaffected and still get their own 448 lines. All are in `Project > Preferences > Build` — the dialog says so, and the `(?)` next to each line explains why.
- **Open project** (`Ctrl+O`) — pick the project's `<name>.tyra` file.
- **Recent projects** — with no project open, the *Viewport* is a welcome screen: **New project** / **Open project** plus the last ten projects you opened (name over path, most recent first). One click opens one — the common "carry on with yesterday's project" needs no file dialog. An entry whose folder moved or was deleted stays listed but greyed with *(missing)*, and every row has an **x** that drops it from the list (it only forgets the shortcut — nothing on disk is touched). The same list is in **`File > Recent Projects`** while a project *is* open (name in the item, full folder in its tooltip, **Clear list** at the bottom), so switching to another project is two clicks instead of close-then-file-dialog. The list lives in `editor.ini`, so it follows the PC rather than any project.
- **Close project** (`File > Close Project`) — puts the editor back on that welcome screen without quitting it: the project is released, the panels go back to *No project open*, and the recent list is right there to pick the next one. Unsaved edits prompt first (the same Save / Don't Save / Cancel dialog as *Exit*). Anything bound to the project lets go with it — a live collaboration session ends, a running build is cancelled, a phone-camera recording is baked into its cutscene and stopped, a GI bake is cancelled — while a game already running in PCSX2 is left alone. Deliberately **no keyboard shortcut**: `Ctrl+W` sits one slip away from the `W` that flies the viewport camera.
- **Spawn point** — a special scene object (marker with a direction arrow, no geometry in the game). In the FPP template the player starts at the first spawn point, facing its Y rotation.
- **Scene objects** — insert simple 3D primitives (box, sphere, cylinder, cone) via the *Scene* menu or the buttons in the *Project* panel. Each object has a name, position, rotation, scale and color, editable in the *Project* panel and saved to its own `objects/<id>.json` file (one file per object, keyed by a stable id). Objects render both in the editor viewport and on the PS2 (scene data is regenerated into `inc/scene_data.hpp` on every build).
- **Decals** (signs, posters, text on walls, fake shadows) — insert a *Decal*, assign a material whose `map_Kd` PNG has transparency, and it draws as an alpha-cutout image. A flat decal is a simple quad you stick on a flat surface; tick **"Project onto surfaces"** and it instead **wraps onto the receiver geometry** (angled/curved walls, models, terrain) so wall text and fake blob shadows conform to what they cover. The projection is computed entirely on the host at build time and baked to static geometry — it draws through the normal pipeline with **zero extra PS2 CPU cost** (no runtime projection or clipping).
- **Mirror objects** — `+ Add object > 3D Object > Mirror` inserts a rectangle that fakes a real mirror the PS2 way: the game **re-draws a hard list of objects** (picked in *Properties > Mirror*) a second time, reflected across the glass plane — no render-to-texture, no stencil, just a reflection matrix over the same vertex arrays on VU1, so moving objects and even **animated models reflect their live pose** for free. An optional **Reflect player** switch mirrors the third-person avatar (an FPP player has no body — vampire rules). The glass itself is a color-tinted quad with an **opacity** slider that blends over the copies. The copies are *real geometry on the far side of the plane*, so build the mirror into a wall (or give it a backing) — the wall hides the mirror world outside the frame, exactly like the classic PS2/PS1 mirror rooms. The editor viewport previews the whole illusion live.
- **Raytraced reflections (VU0, experimental PoC)** — check *Properties > Mirror > Raytraced* on a Mirror and its reflection is **actually ray-traced on a VU0 microprogram**, per pixel, every frame: listed **static models reflect as real, TEXTURED triangle meshes** (decimated to a 36-triangle budget at build, re-transformed live — rotation included — with the kernel returning barycentrics and the EE sampling the model's texture in RAM), **animated models reflect LIVE** (a fixed medoid-picked vertex-index mesh reads the skinned buffers every frame, so the glass plays the clip), flat objects as axis-aligned slabs, everything else as sphere proxies, against the scene's sky gradient — into a texture the glass samples, re-uploaded over PATH3 each frame at a per-mirror **Reflection resolution** of 32–512 (cost scales with the square — 128 still holds a frame rate, 256/512 are photo modes). The kernel is branchless VU0 microcode (saturation-arithmetic step masks, rational nearest-hit comparisons, per-model bounding-sphere early-outs) fed row-by-row through VU0 data memory by the EE, which mirrors the camera across the plane (Householder), packs the returned texels and textures the triangle hits. Budget one per scene. See [docs/raytraced-reflections.md](docs/raytraced-reflections.md).
- **Live texture feeds (CCTV + mirror streams)** — any surface can show a **live feed** via *Properties > Texture feed*: a Camera entity with **Render to texture** renders its view (sky/terrain + an explicit object list) into a dedicated 128×128 VRAM target every frame — security monitors and billboards, the classic 2002 set piece — or a **raytraced Mirror's traced image streams onto any other object** as an emissive screen. Real second render through the env-map redirect bracket, live camera transform (a flow graph panning the camera pans the feed), one feed camera per scene. See [docs/texture-feeds.md](docs/texture-feeds.md).
- **Portal objects** — `Insert > Gameplay > Portal` inserts a linkable surface: point two portals at each other (*Properties > Portal*, one click makes the pair two-way) and each shows a **live view through to the other end** — a real second render from a virtual camera kept in lockstep with the player camera, drawn **in-place at full resolution** through the normal VU1 pipeline and carved into the scene with the z-buffer (the GS has no stencil), so the opening is pixel-for-pixel as crisp as the world around it — correct parallax, no render-to-texture, no visible seam. **Walking into the front face teleports you to the target with position, view angle and vertical velocity carried through the same mapping** — what you see through the surface is exactly where you arrive, so crossing is seamless: smooth teleporters between distant parts of the map. Physics objects can ride along (per-portal switch). Budgeted the era-honest way: up to four live views per frame (nearest first; the rest draw as tinted energy surfaces) and an explicit per-portal list of objects visible through, like the Mirror's — or the experimental **All objects in view** switch, which submits the whole scene into the through-view and lets the virtual camera's frustum culling + draw distances trim the cost. See [docs/portals.md](docs/portals.md).
- **Transform gizmos** (ImGuizmo) — click an object in the viewport to select it, then drag the gizmo to move / rotate / scale it. Switch tools with the buttons in the viewport corner or the `W` / `E` / `R` keys; `Delete` removes the selected object. Left-drag on empty space or right-drag orbits the camera, wheel zooms.
- **Window layouts** (`Layout` menu) — named docking arrangements saved per project and switched with one click. Five ship built-in: **Default** (Project / Properties / Output + Debug around the Viewport), **Director** (Viewport + the Cutscene Director dopesheet), **Material Designer** (the Material Editor filling the window), **Debugger** (the watched graph plus the Live Debugger's state/watch/timeline column) and **Procedural** (the scatter graph along the bottom with the Viewport above it, so a slider drag and the world it changes are both on screen). Edit any layout by simply rearranging windows; *New layout…* saves the current arrangement under a new name, and *Reset to built-in arrangement*, *Rename…* and *Delete* round out the menu. Even the built-ins can be deleted per project — a project just always keeps at least one.
- **Interface themes & a real UI font** — the editor no longer looks like a debug overlay: it loads the system's own UI font (Segoe UI on Windows, Inter/Noto Sans/DejaVu on Linux — nothing bundled, and ImGui's built-in bitmap font stays as the fallback) and draws itself in one of four themes picked in `View > Theme` or `Edit > Preferences > Appearance`, applied the moment you pick one. Three of them are deliberate PS2 nods — **Face buttons** (the default: neutral graphite with the DualShock's four colours doing the semantic work, cross blue as the accent, triangle green for *running*, circle red for *stopped*), **Boot screen** (the navy the console fades up from, with the logo blue) and **Memory card** (the browser's violet) — plus **ImGui dark** as an escape hatch. A theme is a palette of nine colours; the rounding, padding, hairline borders, trackless scrollbars, accent tab overlines, tree hierarchy lines and the fading toolbar highlights are shared by all four, so the editor reads as one product either way. Status chips ask the theme for a *meaning* (ok / warn / danger / accent) rather than for a colour, which is why they stay legible in the violet one. Machine-global (`editor.ini`), like the interface scale — opening someone else's project never repaints your editor. See [docs/editor-theme.md](docs/editor-theme.md).
- **Project file, window layouts & undo history** — the project is a `<name>.tyra` **manifest** (project-wide settings, HUD, menus, sequences, save data, plus editor-side state — selection, active tool, view mode — and the named window layouts above, so your arrangements are restored per project) alongside an `objects/` folder holding **one file per scene object** (`objects/<id>.json`); the manifest lists each scene's objects by id in order. This layout keeps git merges painless for teams: two people editing different objects touch different files (see **Multi-user collaboration** below). The undo history (up to 100 snapshots) lives in a sidecar `<name>.history` file, so undo/redo survives editor restarts; it is gitignored in generated projects. The `<name>.tyra` + `objects/` are the source of truth — if edited outside the editor, the stored history is discarded automatically. (Projects from older editor versions used a single monolithic `.tyra`; they load unchanged and migrate to the split layout on the next save, or in bulk via `--resave`.)
- **Multi-user collaboration** — each new project is scaffolded for team work: because scene objects are split one-per-file, editing/moving/recoloring *different* objects never conflicts in git. A generated `COLLABORATION.md` explains the workflow, and a `.gitattributes` marks the files that *can't* be auto-merged — terrain heightmaps and imported `res/` assets — as `lockable`, so a team can `git lfs lock` them before editing (it uses only Git LFS's lock registry — no LFS storage or special server — and is inert until `git lfs install`, so it never disturbs a solo/non-LFS workflow).
- **Live collaboration sessions** (`Session` menu) — real-time multi-user editing on top of the git story: one editor **hosts** its open project, others **join over the LAN** with the host's `IP:port` + a 6-digit code, and everyone edits at once — objects, scenes, terrain sculpting, menus, cutscenes, preferences all stream live with per-object last-write-wins (the host orders every edit, so all editors converge). The whole project transfers on the first join; re-joins fetch **only what changed** (a content-hash cache under `%LOCALAPPDATA%\tyra-editor\remote-cache`). You see everyone else's **selections as colored outlines** in the viewport (and dots in the object list), the Session window lists participants (with Kick for the host), and the toolbar shows a SESSION/JOINED chip. The **host is the only one who saves and commits** — a client's Save is disabled (`[joined]` in the title bar) and its synced copy is still a full, real project: local Docker builds, PCSX2 runs and Live Link all work. Full guide: [docs/collaboration.md](docs/collaboration.md).
- **Copy/paste** — duplicate scene objects with `Ctrl+C` / `Ctrl+V`. The copy is not dropped where it lay: it **follows the cursor** across the viewport (outlined, snapped onto whatever is under it) until a **left click** — or a second `Ctrl+V` — puts it down; `Esc` throws it away, and nothing enters the scene (or the undo history) until it lands. A multi-object paste moves as one rigid arrangement. See [docs/object-placement.md](docs/object-placement.md).
- **Surface snapping** — with *Surface snap* on (the viewport tool row, or *View > Placement*), an object that enters the scene **rests on what is under it** instead of sinking into it: the terrain under its footprint, or the top of the object below — insert a box over a table and it lands *on* the table; insert three in one spot and they stack. Rotation and real model bounds are accounted for (a box rolled 45° rests on its corner, a character authored with its feet at the origin stands on the ground, not half-buried); only solid, collision-enabled geometry counts as a surface, so lights, markers and decals never lift anything. Applies to the Add menu, imported models, generated trees and the paste above; **`End`** drops the current selection onto the first surface *below* it as a one-shot. A machine preference (`editor.ini`), not project data. See [docs/object-placement.md](docs/object-placement.md).
- **AI flow-graph generation** — *Flow Graph* window → **Generate with AI...**: describe the logic in plain language and the configured backend (Claude CLI, GitHub Copilot CLI or the OpenAI API — pick the backend, a model from the dropdown (or *Custom...* to type any model id) and a *Thinking* toggle in `Edit > Preferences > AI assistant`) builds the graph. An existing graph is sent along automatically, so "make the timer 5 seconds" or "also play a sound" **edits it in place** — the model returns the complete updated graph, unchanged nodes keep their ids and positions. The reply is validated against the live node registry (including your custom `.flownode` nodes) and applied as one undo step; a spinner + **Cancel** cover the wait. Also headless: `--ai-graph`. [docs/ai-flow-graph.md](docs/ai-flow-graph.md).
- **Boot on an unmodified PS2** (`Project > Export FreeDVDBoot ISO`) — export your game as a disc a **stock** console boots: no modchip, no FreeMcBoot, no ESR, nothing installed. It is a UDF/ISO9660 hybrid whose UDF side carries a `VIDEO_TS` that fires CTurt's [FreeDVDBoot](https://github.com/CTurt/FreeDVDBoot) exploit in the PS2's own DVD Player, which then launches your ELF — while the ISO9660 side is the ordinary disc your game reads its assets from. Because the exploit files carry no licence they are **not** shipped: you download the `Filesystems/<your DVD Player version>/` folder once and point `Edit > Preferences` at it. The exporter reads your ELF's program headers to pick how the disc boots: FreeDVDBoot's loader stays resident, and a Tyra game's BSS runs straight through it (even an empty project reaches `0x38F000`), so the disc comes up in **uLaunchELF** — shipped in that same folder — and you run the game from its browser. An ELF small enough to clear the loader boots directly instead, with no menu. Headless: `--export-fdvdb`. [docs/freedvdboot.md](docs/freedvdboot.md).
- **AI-agent CLI** — the editor exe doubles as a headless toolbox for AI assistants and scripts: `--dump` (project summary), `--list-nodes` (node catalog), `--dump-graph`/`--apply-graph` (validated graph I/O), `--talk` (conversations as text), `--refresh-gen` (regenerate game sources without Docker). [docs/ai-tools.md](docs/ai-tools.md).
- **AI support in projects** — the **New Project** dialog (and later `Project > Preferences > AI support`) can install assistant guidance into the game project: Claude Code skills + `CLAUDE.md` and/or `.github/copilot-instructions.md`, teaching an AI assistant the project structure, the ownership markers, flow graphs, custom scripting and the CLI above. Refreshable with the same delete-the-marker-to-own rule as generated sources. [docs/ai-support.md](docs/ai-support.md).

## Shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl+N` / `Ctrl+O` / `Ctrl+S` | New / open / save project |
| `F5` / `F6` | Build & run in PCSX2 / on a real PS2 |
| `Ctrl+Z` / `Ctrl+Y` | Undo / redo |
| `Ctrl+B` / `Ctrl+Alt+B` | Hide / show the Project panel / the Properties panel |
| `Ctrl+C` / `Ctrl+V` | Copy / paste the selected object (the paste follows the cursor; `Esc` cancels) |
| `1` / `2` / `3` | Move / rotate / scale tool (viewport) |
| `Delete` / `End` | Delete the selection / drop it to the floor (viewport) |
| `Num 5` / `Num 1` / `Num 3` / `Num 7` | Perspective ⇄ ortho / front / right / top view (`Ctrl` = opposite side) |
- **3D terrain preview** — *Viewport* window with a checkerboard terrain grid (matching what the PS2 renders), scene objects with a selection outline, world axes and an orbit camera (mouse drag = rotate, wheel = zoom).
- **Textures (PNG)** — per-object textures (*Set...* in object properties; the object color modulates the texture, white = plain) and a tiled terrain texture (*Preferences > Rendering*). UVs are generated for all primitives, `vt` is read from .obj models. Tyra loads PNG natively: 32/24bpp or palletized 8/4bpp (fastest on the PS2); keep sizes power-of-two.
- **Asset Browser** (*Tools > Asset Browser*, or *Project > Assets > Browse assets...*) — a real file manager over the project's `res/` tree instead of a flat list: **folder tree**, a **thumbnail grid** (static `.obj`, animated `.glb`/`.fbx` and `.mtl` libraries are rendered into a cached 128² preview — a material on a sphere; images are their own thumbnail) or a detail list, **type filter chips carrying the count in the current scope** (`Textures (0)` tells you the folder has none without switching filters), name search, a recursive *Sub-folders* scope, and an inspector with each type's own controls (triangle/clip counts, missing-texture and WAV-format warnings, texture quality, LOD chain, *Add to scene*, *Edit in Material Editor*). What a plain file manager can't do: it knows **who references every asset** — one pass over the project records every stored path (object model/material/sound, terrain materials and painted layers, HUD/menu/splash/loading images, fonts, the audio lists, texture quality, LOD chains, animation edits, audio flow nodes) plus the references living inside `.mtl` files, so the inspector lists the users (with **Select** to jump to the object, switching scenes if needed) and a tile nothing references gets a ring in its corner — the honest answer to "can I delete this?". **Drag files onto a folder to move them and every reference follows in the same edit**; drag a **model onto the viewport** to place it in the scene where the cursor points. Moves respect the one rule the PS2 imposes — a `mtllib` / `map_Kd` reference is a bare sibling name, resolved next to the file that named it — so a move carries the whole dependency group along, **copies** a shared dependency the files left behind still need, and **refuses with the reason** rather than half-applying a move that would break a reference; a rename inside a folder instead rewrites the siblings that name the file (and renames the `.mtl` a model exclusively owns). Paint-layer and UV sidecars travel with their asset, the baked `.tmdl` is dropped for the next build to redo, and a WAV moved between `res/audio` and `res/sfx` switches roles between the Music and Sounds lists. Delete asks once for the whole selection, listing what is still in use. Files the build writes into `res/` (baked menu panels, text sprites, glyph atlases, `.tmdl`) are hidden behind a *Generated* toggle and read-only here. Full guide: [docs/asset-browser.md](docs/asset-browser.md).
- **Material Editor & texture painting** (*Tools > Material Editor*) — authors the `.mtl` materials the whole pipeline consumes (color × brightness + `map_Kd` texture, saved on every change, scene viewport updates live). A **Reflection** section makes a material shiny the way PS2 racers did it: pick a small **sphere map** PNG (a sky gradient with a bright horizon works great) — or **`<dynamic - live sky>`**, which re-renders the scene's sky into the map every frame, GT3-style, so reflections follow script retints — plus a strength, a **Rounded normals** toggle and a project-wide **Reflection probe: aim along the reflected ray** preference (the env camera renders from the point your view ray hits the reflective surface, along the reflected direction — smoothed; what the chrome under your crosshair actually mirrors, instead of the classic level-forward approximation) (flat faces sweep a gradient of the map instead of one uniform sample — the curved-lacquer look for walls and monoliths); the game draws the surface a second time with additive blending, sampling the map by camera-space normals **computed on VU1**, so the highlight slides over the paint as the camera moves at zero EE cost; the viewport and the Material Editor preview mirror the effect live. Stored as the standard `refl` statement in the `.mtl`. Full guide: [docs/reflective-materials.md](docs/reflective-materials.md). A **Glow (emissive)** section makes a material light *itself*: a strength and a glow color (seeded from the material color) become a per-channel **brightness floor** baked into the vertex colors, so the surface keeps its own color in a pitch-black scene — sun, ambient, baked AO and point lights can only make it brighter, never dimmer. A **White-hot core** blows it out toward white the way an overexposed emitter looks on camera (the only way *up* once a colored surface has hit the framebuffer maximum in its own hue), and **Lights up surroundings** turns the emitter into a real lamp: its light is baked into the terrain, walls and props around it — the ambient-occlusion machinery in reverse, sharing its analytic shapes and its once-per-object pruning, and **blocked by solids**, so a wall stops the glow. Because an emitter is an **area** source (a lava plate, a neon strip) that shadow lands with a real **penumbra** that widens with distance from the caster: eight deterministic rays across the emitter's silhouette, the unblocked fraction as visibility — free, because it is baked on the host. It lands **per pixel** on the ground and on static primitives, through the same lightmap images the ambient occlusion ships (`A` = occlusion, `RGB` = light, one texture read twice) — a light pool on the terrain would otherwise be quantised to the ~2-metre vertex grid, gradients and shadow edges alike. Stored as the standard `Ke` statement. Pair it with the bloom **Threshold** and **Spread** (below) for the halo. Full guide: [docs/emissive-materials.md](docs/emissive-materials.md). The preview shows a unit primitive **or any of your `.obj` models** (the open file acts as the model's material override, exactly like in the game; drag orbits, wheel zooms). **Duplicate** copies a material together with its referenced textures (repaint-safe), **Delete...** removes one from the project (confirmed, objects fall back gracefully). **Paint** draws straight onto the preview mesh through its UVs, on a **layer stack** (Background + layers with Normal/Multiply/Add/Overlay blend modes, opacity and visibility; the stack persists in an editor-only sidecar) — with a soft color brush, an eraser, or a **brush image**: project-global PNGs under `res/brushes/` (*Import brush from PNG...*) stamped GIMP-style (the PNG's alpha is the dab shape, its RGB the paint) at a configurable **Spacing** (low = a continuous line, 100%+ = separate stamps), with per-dab **rotation** (a fixed Angle for orienting bricks, or Random for organic scatter), per-dab **opacity variation** (Vary — hand-worn strokes instead of a uniform coat) and a **Live dab** ghost that previews the stamp under the cursor before you click. Every stroke saves the flattened PNG, which is exactly what the PS2 loads (no separate bake; brushes and layer sidecars never ship). The window keeps its own undo: **Ctrl+Z while it's focused** (or the Undo button) steps back through strokes, layer ops and material edits without touching scene undo. *Texture > New paintable texture...* creates a blank pow2 canvas next to the `.mtl` for texturing a model from scratch. The preview also offers **display modes** (wireframe overlay, a generated **UV checker**, and **PS2 CLUT** — the texture palette-quantized live through the exact median-cut quantizer the build ships, with a Floyd–Steinberg/ordered/none **dithering comparison**, the surviving palette as swatches and a **memory budget line** like `128x128 4-bit = 8.0 KB + 64 B palette`), a **UV layout panel** with two-way hover sync (hover a face in 3D → its texture region lights up; hover a UV triangle → it outlines on the mesh), a **Light** combo (bake the preview with the scene's ambience — the default, what actually ships — a **neutral studio** light, or any ambience preset, so a dark scene doesn't hide the material you're authoring), a **UV validator** (overlapping islands, out-of-range/flipped/degenerate triangles, texel-density outliers — findings click-to-highlight in both views) and a one-click **automatic UV unwrap** (smart-project: normal-clustered charts, uniform-density packing, rewrites the `.obj` in place — unwrap before texturing). A **Bake maps** block runs a progressive **raytraced UV-space baker** (BVH + cosine hemisphere sampling, deterministic, multithreaded): ambient occlusion, bent normals, thickness, curvature, position and object-space normal maps in one pass, optional **high-poly cage projection** for baking dense-mesh detail onto game meshes — with a live preview on the mesh while you drag the sliders, one-click **"Bake & add AO layer"** (lands as a multiply paint layer) and a six-map PNG export. On top of the bake sit **smart masks** — procedural layer generators (edge wear and cavity grime from curvature, dirt from occlusion, height streaks, world-space Perlin/Worley that flows across UV seams, bricks) with a remap window and noise breakup, regenerating live as the bake refines — and **material presets** that save a mask stack as a reusable recipe applied to any other asset's own bake. Full guides: [docs/material-painting.md](docs/material-painting.md), [docs/material-baking.md](docs/material-baking.md).
- **Optional terrain** — the ground plane is a per-scene choice, not a fixture. *File > New Project* and *+ Scene* ask **Create terrain** (on by default), and the **Terrain Editor** carries a **Terrain in this scene** checkbox that removes or creates it at any time (one undo step; the heightmap, the paint and the layer list are kept, so turning it back on restores the terrain you had). Removed means **removed**: no ground mesh or grid in the viewport, no terrain chunks and no ground textures in the game (they are not even listed, so they cost no VRAM), no terrain lightmap, no ground light pools — and **no floor**: the player, physics bodies, dropped props and particles rest on the geometry you place and fall through the void anywhere else, which is what an interior, a platformer or a space level wants. The scene's width/depth stays the **world bounds** every walker is clamped to, and a terrain-less scene starts its player at the spawn point's own height. Navigation AI still needs a terrain (the navmesh rasterizes the ground). Headless: `--new ... --no-terrain`. Full guide: [docs/terrain.md](docs/terrain.md).
- **Terraforming** — the *Sculpt (4)* terrain brush: paint the terrain relief with a smooth brush (LMB raises, Shift+LMB lowers, Flatten levels to a target height, RMB orbits). Lives in the **Terrain Editor** window (below) together with the Paint brush; quick radius/strength sliders float in the viewport while the tool is in hand, **`[` / `]`** resize the brush, and the ranges **scale with the map** (a 2000×2000 world sculpts as comfortably as a 64×64 garden). The heightmap is stored in `terrain-<scene>.heights`, compiled into the game, and everything follows the relief: FPP walking, object physics, shading.
- **Terrain painting** (*Tools > Terrain Editor*, or the *Paint (6)* tool) — the terrain no longer wears a single tiled texture: add **terrain layers** (each an existing `.mtl`, so they inherit its texture, tint and tiling, plus a per-layer **Size**) and **paint their blend straight onto the terrain in the viewport** with the shared terrain brush (Shift or the Erase toggle removes). The Terrain Editor hosts both terrain tools — Sculpt and Paint as switchable modes — plus the layer stack (add/rename/pick material/reorder/remove, active-layer radio). The PS2 draws the blend the era-correct way: **two-pass GS splatting** — painted chunks draw one extra alpha-blended pass per layer, weights interpolated from the vertices, so layer textures stay **tiled at full resolution** on any map size, and unpainted chunks cost exactly what they always did. The editor viewport draws the same two passes live. Each layer (and the base) also has a **Stochastic tiling** toggle — build-time texture bombing that bakes a larger non-repeating supertile to break the tell-tale tiled-grid repetition (zero runtime cost, best on organic textures) — and a scene-wide **Variation** control adds large soft light/dark ground patches via world-noise baked into the vertex shade (infinite period, tints base and layers coherently). A scene with no layers is exactly the old single-material terrain. Full guide: [docs/terrain-painting.md](docs/terrain-painting.md).
- **Orthographic & axis views** — the viewport camera also renders **parallel** (no perspective foreshortening — equal sizes read equal anywhere on screen), optionally **locked to a world axis**: Top / Bottom / Front / Back / Right / Left, the floor plan and elevations you want when lining a street of houses up or matching two platform heights. Switch with the **axis gizmo** in the viewport's top-right corner — the three world axes as coloured balls (X red, Y green, Z blue) that turn with the camera: click a ball to snap to the orthographic view from that end of the axis (the active one wears a white ring), click the hub to toggle perspective ⇄ parallel. Or use the `Proj:` button in the opposite corner, *View > Projection*, or the numpad (`Num 5` toggles perspective, `Num 1`/`3`/`7` pick front/right/top, `Ctrl` for the opposite side — the number *row* keeps the transform tools). Orbiting a locked view keeps the parallel projection and returns to free ortho. Picking, the terrain brushes, rubber-band selection, the gizmo and paste placement all follow the projection; the choice is persisted per project. See [docs/orthographic-views.md](docs/orthographic-views.md).
- **PS2 output in the viewport** — the viewport can render the scene the way the console does instead of the way your monitor does: rasterized at the **GS framebuffer size** of *Preferences > Display mode* (512×448 interlaced, 512×224 with true field rendering, 448×448 in 480p…), then point-scaled into the 4:3 / 16:9 picture a television shows — so the resolution, the framing and the non-square GS pixels are all the console's. The engine's own projection aspect comes with it, which means the horizontal stretch a real PS2 outputs (1.167×) is finally visible at the desk. Switch in the viewport's gear or *View > Viewport output*; machine-global, and the game is identical either way. See [docs/ps2-viewport.md](docs/ps2-viewport.md).
- **View modes** — *Solid*, *Wire* (colored wireframe) and *Wire+Solid* (solid shading with a wireframe overlay); buttons in the viewport corner, the choice is persisted in the `<name>.tyra` project file. *View > Preview > Distance fog* toggles the editor's distance-fog preview off/on (handy for seeing distant geometry while authoring) — a viewport-only convenience that doesn't change the scene's fog or the generated game.
- **Scripts** — user C++ scripts live in `src/scripts/` (subfolders welcome — everything under it compiles) and that directory is **exclusively yours**: engine-generated sources live in `src/gen/`, so the *Scripts* list shows only your files and the editor never regenerates them. The primary, Unity-style flavor is the **object script**: a class derives from `ObjectScript` (see the generated `inc/scripts/script.hpp`), overrides `onStart`/`onUpdate`/`onUsed` and registers with `TYRA_OBJECT_SCRIPT(MyScript);` — it runs only when **attached to an object** (*Properties > Scripts*, attach the same class to any number of objects across scenes). Every attachment becomes its own instance at scene load with its own members and a `self` pointer to the object it hangs on — spin `self`, read its color, react to the player using it. Global scripts still exist for game-wide logic: derive from `Script` (`init`/`update`), register with `TYRA_SCRIPT(MyScript);` and they run every frame in every scene. The *Scripts* section in the *Project* panel lists the files, creates new ones from an attachable stub (**New script...**, also available straight from *Properties > Scripts*, which attaches the new class to the selected object) and opens the project in VS Code (**Open in VS Code**) with working IntelliSense — the generated `.vscode/c_cpp_properties.json` points at the bundled Tyra engine headers and the PS2SDK headers exported from the docker toolchain on first build. Each `ScriptContext` gives access to the engine (pad!), player/camera position, scene objects and the sky color, plus helpers like `padVibrate(ctx, big, small, seconds)` for controller rumble. New FPP projects include an example: walk up to the box and press X — the sky changes color and a message lands in the PCSX2 log. Full guide: [docs/object-scripts.md](docs/object-scripts.md).
- **Empty objects** — `+ Add object > Empty` inserts a pure transform (a small sphere marker in the editor, invisible and non-colliding in the game): an anchor to hang object scripts on, a waypoint for flow-graph logic; scripts read its position/rotation/scale/color.
- **Areas (invisible volumes)** — `+ Add object > Gameplay > Area` inserts a box that has **no geometry in the game at all**: a wireframe in the editor, nothing on the console, no collision, no triangles. It exists to replace numbers you would otherwise type blind. Point a **streaming layer's auto zone** at one and the zone becomes that box instead of a center + radius circle — which also means it **bounds height**, so one floor of a building can stream on its own. Set it as a **catch area** on a Mirror, a Portal or a feed Camera and every object inside the box joins that surface's re-draw list, without maintaining the list one name at a time (resolved at build, and the Properties panel shows exactly how many objects it caught — the PS2 cost stays visible instead of growing silently, and caught objects are kept out of static batching like listed ones are). Tick **Update every frame** on that catch area and the volume is re-tested live, so a crate that rolls in front of the mirror — or the player walking in — starts reflecting the moment it crosses the boundary: only objects that can actually move are re-tested (the static rest is still resolved at build), the test is a few dot products against a basis computed once per frame, and "can move" is exactly the set static batching already refuses, so nothing else changes. And the **In Area** flow trigger fires the frame a player enters the volume, with a live "inside right now" bool output for the logic gates (wire it through NOT into On Condition for an exit trigger). Areas are read live, so a flow node that moves an area drags its trigger volume and streaming zone along with it. Sound emitters and point lights deliberately keep their radius — those describe a falloff, not a boundary. Full guide: [docs/areas.md](docs/areas.md).
- **Flow graph** — visual logic (CryEngine-style): wire triggers (On Start, **On Update** (every frame), On Button, Near Object, In Area, Every N Seconds) to actions (Set Sky Color, Set Object Visible, Move/Rotate/Recolor Object, Play/Stop Sequence, Log) in the *Flow Graph* tab; the graph compiles into `src/gen/flow_graph.gen.cpp` on every build. Actions that used to come in show/hide pairs are now single nodes with a labeled exec pin per branch — **Set Object Visible** (show/hide/toggle), **Set HUD Visible**, **Set Text Visible**, **Set Layer Loaded** (load/unload) and **Animation** (play/stop). The **Raycast** node casts a ray from the player's eye along the view direction and outputs the hit position and the hit object — wire its object output into Set Object Visible / Set Object Color / Despawn Object for "what am I looking at" mechanics, its position output into Spawn Object / Set Position for aim-placed effects. **Get Position** doubles as a live position source (consumers read the target's current position) and, with its exec input wired, a **sampler**: the position latches the moment the exec fires and the "after" exec chains on — capture "where was it when X happened". **Control flow is a first-class part of the graph** (the **Flow** category): a node there decides which of its OWN exec outputs continues, so the graph branches instead of just listing what a trigger does. **Branch (If)** is the if/else on a bool value (asked at the moment it runs, unlike *On Condition* which is a rising-edge trigger), **Sequence** fires four outputs in a guaranteed order, **Do Once** / **Do N Times** / **Cooldown** tame a trigger that fires every frame, **Gate** is an open/close valve, **Flip Flop** alternates A/B, **Switch Number** dispatches a state machine kept in an int variable, **Random Branch** picks an output at random, and **For Loop** runs its body N times with the index on its number output. Two of them are timekeepers: **Timer** is a stopwatch whose number output is the elapsed seconds (an on-screen clock is Timer -> Number To Text -> Display Text) and **Tween Value** ramps a number From -> To over N seconds with an ease and fires *finished* when it lands - wire its number output into Set Bloom, Set Music Volume, a save value or a position and that parameter **animates**, with the game doing the interpolation instead of a graph re-entered 50 times a second. **Text formatting and live screen effects** close the set: **Number To Text (formatted)** (decimals + zero-padded width, so a score reads 00420), **Seconds To Clock** (a Timer straight into "1:23.4"), **Join Text** and **Text Equals**; and **Set Screen Effect** finally makes a custom `.screenfx` effect *live* - its `set` pin writes the effect's own named parameters, `on`/`off` switch it, and a wired number drives the first parameter, so a Tween can ramp a tint up. Plus **Value At Most** and **Restart Scene**. **Graphs talk to each other**: **Send Event** broadcasts a name (plus an optional number payload) to every graph in the game and every **On Event** of that name fires - so a pickup can tell the HUD, a switch can tell three doors and a boss can tell the music, without any of them naming the others. Delivery is one frame later and **uniform for every receiver**, whichever object owns it: the bus is double-buffered behind a script registered ahead of every graph, so the order graphs happen to run in can never change the outcome. Before this the only channel between two objects' logic was a global variable polled from *On Update*. **A graph can direct the camera**, and it does so through the very fields the Cutscene Director publishes - so there is no second camera system and a playing cutscene always wins. **Set Camera** takes its eye from a linked position and aims at an object (from *On Start* a fixed room camera, from *On Update* a tracking one); **Camera From Object** cuts to an object's position and its own aim, so a Camera entity placed and pointed in the viewport *is* the shot; **Release Camera** hands it back; **Camera Shake** knocks whatever camera is in force, easing out. **Set Screen Fade** and **Set Letterbox Bars** (cinema 2.39:1 / wide / pillarbox / frame) take a 0..1 amount, so a Tween wired into either is a real fade or slide-in - and the Tween's *finished* output is where you switch scenes at full black. **Set Player Visible** drops the third-person avatar so the camera can fly free, and **On Sequence Finished** fires when a cutscene stops for any reason (ran out, stopped, skipped), which is what lets you chain "play the cutscene, then carry on". **The player and an object's transform are readable**, which a graph could not do at all before: **Player Position** (either player), **Player Look Direction**, **Player Fall Speed**, and on objects **Get Object Scale** / **Get Object Rotation** / **Get Velocity** - all three riding the position plane as 3-vectors, so "turn this thing to face 90 degrees" is Get Object Rotation -> With Y -> Set Object Rotation and nothing else. **Distance To Object** turns "how far away is the player" into a *value* the comparators, Remap Range and a fade can use, where the Near Object trigger only ever answered yes/no at a fixed radius. The writers that were missing came with them: **Set Object Scale**, **Scale Object By**, **Look At** (yaw only, or tilting too), **Set Velocity** (units/second, replacing rather than adding like Apply Impulse), **Stop Motion**, **Set Object Usable** for a door that only works once you have the key, **Is Object Active**, and **Find Nearest** - the runtime counterpart of naming an object, latching the closest one whose name starts with a prefix. **Set Player Input** locks and unlocks the controls for a dialogue or a scripted moment; only input is taken, so a locked player still falls and is still framed, and a scene load always unlocks. **The value plane is a real calculator, and it reaches positions too**: the **Math** category now covers Min / Max / Modulo / Power alongside the four operators, the unary shapers (Absolute, Negate, Sign, Floor, Ceiling, Round, Square Root, Sine, Cosine in degrees, **Clamp**, **Lerp**, **Remap Range** - the one node between "a distance in world units" and "a 0..1 amount"), the comparators (At Least / At Most / Equals with a tolerance / In Range) and three clocks: **Scene Time**, **Frame Time** and **Oscillate**, a sine wave on the scene clock that costs one `sinf` where a pulsing light done by hand costs a graph running every frame. **Roll Random** is deliberately an action rather than a pure node - it latches its roll so two readers see the same number. The new **Vector** category does the same for coordinates: **Position** (a literal), **Offset / Scale / Rotate Around Y**, **With X / With Y / With Z** (the bridge from a computed number to a coordinate), **Snap To Terrain**, plus the readers **Get X/Y/Z**, **Distance To Point** and **Terrain Height At**, and **Roll Point In Area** for scattering inside a placed volume. Chained, they compose - a ring of eight crates on the ground is For Loop -> index x 45 -> Rotate Around Y -> Snap To Terrain -> Spawn Object, with no scripting. **Values a graph computes, not just values you type**: a fifth link kind carries a **number** from a source (**Number**, **Get Int**, **Get Save Value**) through **Add / Subtract / Multiply / Divide** into any node's first numeric param, overriding it the way a position link overrides X/Y/Z - and **Number At Least** / **Number To Text** bridge back to the bool and text planes, so a computed score can gate a trigger and appear on screen. For the common case the graph stays two nodes: **Set Int** has *set* and **add** pins (On Button -> add with Value 1 IS a counter) and **Set Bool** has *set* and *toggle*. **Rotation** comes in the same three shapes position does: **Rotate Object By** (a delta in degrees), **Set Object Rotation** (absolute) and **Spin Object** — the one to reach for when something has to turn *all the time*. Spin Object only sets an angular velocity in degrees per second; the game integrates it in its own object pass and renders the spinner through a per-object matrix instead of re-baking its vertices, so a permanently rotating coin/fan/lighthouse is `On Start -> start` and costs one matrix refresh per frame (start/stop pins, frame-rate independent). Doing the same thing by nudging a transform from On Update pays a full world-space vertex re-bake every frame per object - the node exists precisely so you don't. **Set Depth Of Field** overrides, disables or restores the authored depth-of-field effect (see *Screen effects*). **Vibrate Pad** rumbles the DualShock (heavy-motor strength 0..1 + the on/off buzz motor) with an optional auto-stop after N seconds — impacts, explosions, heartbeat loops. **Every node documents itself, and so does every knob on it**: hover a node (or its add-menu entry) and you get what that node is *for*, then one line per parameter and per exec pin; hover a parameter and you get that parameter alone — what the number means, what 0 or -1 does, which trap belongs to it. All 186 built-in node types carry it, the same text feeds the AI generator's catalog (so it fills parameters in better too), and a custom `.flownode` writes its own with `desc` + `tip0`..`tip3` / `tip_string`. Need an action the editor doesn't have? Define your own **custom node** in a `flow-nodes/*.flownode` text file — no editor rebuild. A quick node is a tiny header + an inline C++ snippet; a `call = fn` node runs a real function you write in `inc/scripts/flow_nodes.hpp` and can have **input and output pins of any kind** (object/position/bool/text) — e.g. a node that picks the object the player looks at and hands it to a built-in *Set Object Visible*. Copy the file (and its function) to reuse a node in other projects: [docs/custom-flow-nodes.md](docs/custom-flow-nodes.md).
- **NavMesh + NPC AI** — NPCs that find their own way: a navigation grid is **baked from the scene on the host at build time** (terrain slope + blocking objects, tunable in *Preferences > AI navigation*, previewed with *View > Nav mesh overlay*) and the PS2 only runs **A\* on the EE** over the finished bitmap — budgeted at one pathfind per frame, with string-pulled paths so NPCs walk straight lines instead of stair-stepping the grid. Four flow nodes make enemies without a line of code: **Patrol Waypoints** (walks the objects named `wp1`, `wp2`, … in order, pausing at each), **Chase Player** (repaths after the moving player, stops at attack range, optionally gives up), **Flee From Player** (runs until safe) and the **On Player Seen** trigger (vision cone + range + terrain line-of-sight; its bool output feeds the logic gates for "lost sight of the player"). One AI state per object — a Chase interrupts a Patrol; **Stop AI Movement** returns to idle. Agents snap to the terrain and turn to face their motion, so a walk clip on an animated model lines up for free. Scenes without AI nodes carry zero nav data or code. See [docs/navigation-ai.md](docs/navigation-ai.md) and [examples/nav-ai](examples/nav-ai).
- **Cutscene Director** (*Tools > Cutscene Director*) — a keyframe **timeline sequencer** for cinematic cutscenes on the PS2, with a dopesheet UI: one lane per animated object plus a camera lane, keyframes as draggable diamonds (click to select, drag to retime, right-click for easing/delete, double-click a lane to drop a key), a click-scrubbed time ruler with zoom (a *Zoom* slider or **Ctrl + mouse wheel** over the sheet), and a playhead that previews the whole scene live in the viewport. A *sequence* poses scene objects (position/rotation/scale/color/visibility) **and the game camera** over time with per-key easing (linear / smooth / step). Every camera key is a *shot* that films from a **Camera entity** (`+ Add object > Gameplay > Camera` — a film-camera marker with an FOV frustum wedge in the viewport): the shot uses the entity's live pose + FOV, so keyframing the entity itself in an object track gives dolly/crane moves, and Step easing between two cameras is a hard cut. (Place and aim the cameras in the scene, then the camera lane just says *which* camera films *when* — no separate "free" camera to keep in sync.) Shot FOV drives the **real PS2 projection** (restored when the cutscene ends), per-shot **camera shake** adds handheld energy, and each sequence can be **skippable (START)**, **fade in/out from black**, **hide the third-person player avatar** for the duration (so the camera flies free without the body in shot) and mask the frame with **widescreen bars** (Cinema 2.39:1, Wide 16:9, Pillarbox, Frame) that composite over the HUD with per-sequence slide-in/out times (0 = they appear/vanish instantly, like the fades). Fire it from the flow graph with the **Play Sequence** / **Stop Sequence** nodes (e.g. On Used → play a cutscene); the camera track takes over the game camera for the duration and hands it back when the sequence ends. Compiles into `src/gen/sequences.gen.cpp` (a runtime player) on every build. Authoring workflow: while paused, **selected objects keep their real transform** (the preview doesn't fight the gizmo — pose, then snapshot), optional **Auto-key** drops a keyframe at the playhead when a gizmo drag ends, *+ Add object track* opens an object picker with **Add selected**, and the viewport can **look through any Camera entity** (*View:* control in the viewport corner, or *Look through* in the camera's Properties) with one click back to the free camera — the camera you look through hides its own model so it doesn't fill the frame. Turning **Preview in viewport** off still animates the scene (a Camera entity dollies along its track) but leaves the viewport on the free camera, so you can watch the move from outside. **Space** toggles play/stop while the window is focused.
- **Phone camera takes** (*Cutscene Director > Import take...*) — record a real 6DoF camera move on a phone (ARKit world tracking, e.g. the [CamTrackAR](https://fxhome.com/product/camtrackar) iPhone app) and import it **into a chosen Camera entity** — its transform track + FOV are baked from the recording, so the camera dollies along the path (two cameras in one scene each get their own move): "walk around a room looking around" becomes a PS2 cutscene camera move. Reads CamTrackAR `.hfcs` exports and an app-agnostic CSV (spec in [docs/camera-takes.md](docs/camera-takes.md)); the import modal maps the take into the scene (scale "1 m = N units", extra yaw, origin placement at the preview camera, start-at-playhead) and **decimates** the 60 Hz recording with an error-bounded tolerance slider (a 6.6 s take → ~12 keys) so the compiled PS2 keyframe table stays small. After importing, the whole path can be re-positioned and re-oriented (start point + start yaw) without re-importing. Imported shots are ordinary editable keys — scrub, retime or delete them like hand-authored ones.
- **Phone camera — the phone as a live viewfinder** (*Tools > Phone Camera*) — the editor hosts a link on your LAN, a companion iOS app ([doctorspider42/tyrax-cam](https://github.com/doctorspider42/tyrax-cam) — ARKit, sideloaded, no App Store; its own repo because it is a different toolchain entirely) connects with a 6-digit code, and from then on **the phone screen shows a live stream of the editor viewport while the phone's 6DoF motion drives that camera**: walk around the room and the game camera walks with you. Then, in the *Cutscene Director*, hit **Record** and the move is written into camera keyframes as you move — at a **configurable keyframe density** (a custom keys-per-second rate, one key per game frame in sync with the project's 60 Hz NTSC / 50 Hz PAL frame rate, or the error-bounded decimator that keeps the compiled table tiny) — with the dopesheet filling in live and a REC badge, elapsed time and key count on the phone. The phone is **landscape-only** and its **tilt about the lens axis is part of the shot** - a real Dutch angle, recorded as a roll channel (free shots) or folded into a Camera entity's rotation track, with a *Tilt* slider to damp it from "as held" to "horizon pinned level". *Record / Stop / Recentre* are on the phone too, so you never reach for the keyboard while holding the camera; **Recentre** re-anchors the whole thing on the editor's own viewpoint and aims it where the viewport is looking. The phone sees the editor's actual rendered frame (colour grading included), not a second render, and the live view and the baked keys run through identical math — so what you frame is what the console plays. The recording ends as ordinary editable `SeqCameraKey`s: nothing in the generated game, the codegen or the project format knows this exists. **No phone at hand?** The link's port also serves a self-contained **browser test client** (`http://<editor-ip>:7798`) that shows the same stream and fakes a pose with mouse and WASD. Full guide: [docs/phone-camera.md](docs/phone-camera.md).
- **World scale** (*Preferences > World*) — one number, **units per meter**, that says how big a real-world metre is in your project, so everything imported from reality lands at the size your own content already uses. A model import asks what the file is authored in (meters / centimeters / inches, or "this is 1.8 m tall") and records that **per asset**; objects made from it are inserted at the scale that implies — a Mixamo character stops arriving knee-high in a world built five times larger than metric. A phone camera take seeds its "units per metre" mapping (and its decimation tolerance) from the same number instead of assuming 1, and the modal shows the recording both ways ("4.80 m walked → 24.0 units"). The setting is authoring metadata only: it never reaches the game and never moves anything already placed. It also restates the FPP player in metric (eye height, walk speed, gravity), which is usually how you find out what scale your world is at — and **walk speed is now edited in units per second** (with the m/s equivalent next to it) instead of the engine's per-1/50 s step, where every sane value was a fraction in the first few percent of the field. Its default came down with it, from 20 units/s (72 km/h for a person-sized player, which is what quietly pushed projects into being built several times larger than metric) to a brisk 5 units/s — for **new projects only**; anything already saved keeps the speed it was tuned at. Two readouts tell you how big anything actually is, in units **and** metres: a **Size** row under Scale in the Properties panel (primitives are unit shapes, so a stock box is 1×1×1 units — one metre in a metric project, 20 cm in a 5-units-per-metre one), and a **measuring tape** in the viewport (*Measure (7)*) — click two points and read the distance plus its per-axis split, with the end following the cursor until the second click. See [docs/world-scale.md](docs/world-scale.md).
- **Physics** — rigid-body objects (*Physics* checkbox + per-object Mass/Bounciness/Friction/Tumble/Sleep-after): full 3D velocity, restitution bounces off terrain slopes (real heightfield normals), friction slides, tumbling, body-vs-body momentum exchange, resting on / bouncing off static solids, and player shoves. A thrown body **wakes the sleeping bodies it hits** (the impulse pass trades momentum, so crates knock crates around); tumbling boxes and models **contact the ground through their rotated bound** (they ride on their corners instead of sinking in like spheres) and **settle flat onto their nearest face** as they come to rest. Near-rest bodies sleep after a per-object **Sleep after** delay (default 3 s), so a settled scene costs nothing; the solver's vector math runs on VU0 (`Tyra::Vec4` macro-mode ops) and **moving bodies render through a per-object model matrix on VU1** — geometry bakes once in local space and flies/tumbles with zero per-frame EE rebuild cost (a 28-body scene went 14 → 156 FPS in the vsync-off bench). Scripts get `velocityX/Y/Z` + `spin`, the flow graph gets an *Apply Impulse* node. Plus FPP player physics: gravity, jumping on X, collision with scene objects (a rotated primitive blocks along its real, rotated faces — box collision honors the object's yaw; mesh-collision models block in any orientation — wall steepness is judged in world space, so a physics model resting on its side still has solid walls — and fast steps can't tunnel through into the mesh), walking on top of them.
- **Player entity** (`+ Add object > Gameplay > Player`) — a controllable player that becomes the game camera, in one of three **modes**: **Walk (FPP)** (first-person, gravity + jump + collision), **Noclip (fly)** (free 6DoF, X up / Square down) and **Third person** — an orbit camera that rides a boom behind a **visible avatar**. The avatar is simply the Player's own **animated `.glb` model**: it renders through the exact same skeletal pipeline as NPC animated models, so no new asset workflow. Its clips map to locomotion states — pick an **idle**, **walk** and (optionally) **run**/**jump** clip and the runtime auto-selects and cross-fades them from the player's *actual* planar speed, scaling playback from each clip's baked ankle sweep rather than assuming every walk was authored for the project's maximum speed, so changing player speed or model scale does not turn the feet into conveyor belts. Drop in a model, name three clips, and you have a fully animated character walking/running/idling — **zero scripting**. **Directional locomotion** stacks on top: turn on **Face camera (strafe)** and the avatar keeps facing the camera while moving, with optional **back** and **strafe left/right** clips auto-selected from the movement direction relative to the facing (any unmapped direction falls back to walk). The escape hatch keeps it flexible: a script or flow-graph **Play Animation** on the Player fires any one-shot (wave, attack) that plays to the end before locomotion resumes, and attached scripts see the avatar as `self`. The third-person camera rides a **spring arm**: the boom is raycast every frame and the camera stops at the first wall/prop/terrain in the way, with side **whisker casts** that see walls coming and ease the boom in ahead of the hit (a hard clamp still guarantees it never clips through; it eases back out when clear), so approaching cover reads as a smooth dolly-in, not a snap. Per-mode tunables (walk/look speed, jump, eye/body height) plus the third-person camera rig live in *Properties*: **distance** (back), **height** (up) and **shoulder** (sideways) are the rig offset in the camera's own frame — set *shoulder* to ~0.6 for a classic **over-the-shoulder** shot (negative = left shoulder; the avatar slides off-center as eye and aim point shift together), plus a **turn rate** for how fast the avatar turns to face its movement. A **camera style** picker widens third person beyond the chase cam: **Orbit (behind)** is the classic free-look rig, while **Top-down**, **Isometric** and **Fixed angle** pin the camera to a set **angle** (elevation above the horizon) and **direction** (world heading = which way is "up" on screen) for camera-locked games — Zelda-style top-down, Diablo-style isometric. Top-down and Isometric are just presets of Fixed angle (picking them seeds the angles, which stay fully editable), the left stick keeps moving the avatar relative to the camera heading, the spring arm still keeps the boom out of geometry, and an optional **Right stick rotates** switch lets the player orbit the pinned view (the elevation stays locked). The Player also carries the camera **Flashlight** (additive spot cone, optional toggle button, flippable from the flow graph). The first Player in a scene drives the camera.
- **Two-player games** (*Preferences > Multiplayer*) — local co-op on one console: **shared screen** (one camera frames both avatars, boom stretching with their separation) or **split screen** (P1 top / P2 bottom, each player's own camera — no projection tricks, a per-half raster bracket in the engine fork). Player 2 is simply the scene's **second Player object** (own spawn, speeds, avatar); they can **join and leave mid-game** — Start on pad 2 (hot-plug friendly) or a ready-made **Player count (1P/2P)** menu option block, both kept in sync. Full guide: [docs/multiplayer.md](docs/multiplayer.md).
- **Configurable buttons & keys** (*Tools > Input Map*) — every gameplay button in a generated game goes through a named **action** (`jump`, `sprint`, `use`, menu navigation, or your own custom ones) instead of a hardcoded pad button. Bind each action to a pad button **and/or** a keyboard key **and/or** a mouse button, keep several named **presets** per project (switch them from a menu row or the *Set Input Preset* node), and let the **player rebind them in-game**: a *Menu Editor* **Rebind key** row arms capture mode ("PRESS..."), the next button or key pressed becomes the binding, and the override persists in a save value on the memory card (0 = back to the project's preset). One click scaffolds the whole controls page (*+ Option block > Key bindings*, also included in *+ Options menu*). In the flow graph, **On Action** fires for "whatever jump is bound to right now" and **On Key** for a fixed debug key. Ships with a configurable **sprint** (pad R2 / Left Shift, *Sprint speed* multiplier — a third-person avatar crosses its run threshold and plays the run clip for free). Existing projects keep their exact old bindings. Full guide: [docs/input-bindings.md](docs/input-bindings.md).
- **Text icons (button glyphs)** (*Tools > UI Editor > Button icons*) — write `{{cross}}` in any text and the game draws the ✕ button glyph there: HUD texts, menu titles and labels, option labels, loading screens and *Display Text* nodes all understand it. `{{action:jump}}` draws whatever that action is **currently bound to**, so a prompt stays correct after the player rebinds. Every project is seeded with the full pad set (drawn by the editor in the DualShock colors — blue ✕, red ○, pink □, green △, plus plates for L1-R3/Start/Select and arrows for the d-pad); override one by replacing its PNG, or add your own `{{coin}}`. Baked text gets the icon composited into its sprite (free at runtime); runtime text blits it from one shared sheet that only reaches VRAM if something actually draws an icon. Full guide: [docs/text-icons.md](docs/text-icons.md).
- **Keyboard & mouse controls** — generated games are playable with a USB keyboard and mouse: WASD walks, the mouse looks around (FPS-style), `E` uses, `Space` jumps, `Esc` opens the pause menu, arrows + `Enter` drive menus. Off in new projects — tick *Project > Preferences > Build > Keyboard & mouse controls* for a keyboard/mouse game and a pad game never loads drivers it doesn't poll; then the game loads the PS2SDK `usbd`/`ps2kbd`/`ps2mouse` drivers and maps keys onto a **virtual pad**, so menus, flow-graph *On Button* triggers and scripts react without any changes — pad and keyboard work at the same time. In PCSX2 the editor configures the emulated USB ports automatically (USB1 = HID keyboard, USB2 = HID mouse); on a real console boot from a disc/USB/exported ISO and plug USB devices into the front ports, or use the F6 "Run on PS2" network deploy — the [TyraX ps2link](tools/ps2link/README.md) it boots bakes the USB stack into itself, and *Also over ps2link* is on by default so the game reuses it. Note the console only speaks the USB HID **boot protocol** — plenty of wireless/gaming keyboards and mice are invisible to it (and to other PS2 homebrew); the hardware path is verified only as far as the drivers reporting ready. All bindings (USB HID key codes → pad buttons, mouse buttons, sensitivity) live in the generated `inc/controls.hpp` — user-ownable per project. See [docs/keyboard-mouse.md](docs/keyboard-mouse.md).
- **Custom .obj models** — `+ Model` imports a mesh into `res/models/`; it renders in the viewport and is compiled into the game. Models behave like any scene object (gizmos, physics, scripts, lighting). You keep authoring `.obj`, but the game never parses text: the build compiles each model into a binary **`.tmdl`** with the triangulation, flat normals, material assignment, atlas UV rects and texture paths already resolved, so loading a 9 216-vertex model on the PS2 dropped from **306 ms to 59 ms** — the difference between a visible hitch and none inside a [streaming layer](docs/streaming-layers.md)'s one-asset-per-frame job. The same format carries **distance mesh LOD** for static geometry (12 copies of that model: a hard 25 FPS → a steady 50), either build-decimated or from **your own LOD meshes** assigned per model. Full guide: [docs/model-pipeline.md](docs/model-pipeline.md).
- **Tree Generator** (*Tools > Tree Generator*) — procedural low-poly trees, so you stop hunting for tree models: dial one in against a **live turntable preview** (drag orbits, wheel zooms, *Wireframe* shows the tessellation) and **Add to scene** bakes `.obj` + `.mtl` + a tileable bark PNG + an alpha-cutout leaf card into `res/models/trees/` and drops an ordinary **Model** object in. Nothing new reaches the PS2 — a generated tree is just a static mesh with two materials, so leaves ride the alpha test the static pipeline already does. Presets (**Oak / Birch / Spruce / Poplar / Dead tree / Bush**) plus knobs for trunk (height, thickness, flare, taper, gnarliness), branching (1–4 levels, children per level, tilt, ratios), leaves (count, size, foliage style: broadleaf / needles / single blade), bark style and colors. Two **crown architectures**: *Spread* grows the branching recursion a broadleaf needs, *Conical* gives the trunk an unbroken leader with **whorls** of boughs that shorten toward the apex — the conifer habit, which the spread rules cannot approximate (their falloff is a per-generation ratio, not a profile along the trunk). **Height is the tree's size**, not just its trunk length: thickness and leaf card are shares of it, so the slider scales the tree instead of thinning it. Everything is **deterministic in the seed**, and each branch draws from its own stream, so nudging a slider adjusts the tree instead of reshuffling it — "five oak variants" is five seeds, not a mesh library (**Roll** re-seeds; a preset keeps your seed). Explicit **poly-budget** levers interpolate detail from trunk to twig, with a live triangle count (the presets land at 437–1440 tris, the conifer the heaviest); the practical limit is instance count, since models don't join static batching. Full guide: [docs/tree-generator.md](docs/tree-generator.md).
- **Procedural generation** (*Tools > Procedural*, *+ Add object > Procedural volume*) — a **node graph that fills a region with instances**: forests with clearings, rock fields, orchards, fence posts along a curve, a colonnade around a plaza. A **Procedural volume** carries the graph and IS the region (its box is the area; the ordinary gizmo moves and resizes it). Nodes pass typed data — point clouds, 2D masks, curves — through sources (surface / grid / volume / along-a-curve, or a **single placed point**), **noise and terrain masks** (Perlin/ridged/Worley, height / slope / curvature / painted terrain layer), **filters** (attribute range with a soft edge so the forest thins instead of ending on a line, mask thinning, minimum distance, keep-away-from an object or a curve, merge, limit), **exact repetition** (*Array* steps every point along a line — a stack, a row, a spiral with per-copy yaw and taper; *Radial Array* rings them around their own position — twelve columns around a circle, evenly over a full turn or an arc), a **weighted asset pool** and **transform variation** (yaw, scale range, tilt, align-to-normal). An **Object Settings** node states properties once for **everything the volume bakes** — mesh LOD distance (which is also what makes the build bake the decimated tiers for those meshes), baked lighting, reflections — because a generated chunk is rebuilt by every bake and cannot be hand-edited into shape. The viewport previews the result live, with a **triangle budget** readout because that is the real PS2 constraint. **Every build bakes** the result into ordinary static chunk meshes — instances of one asset inside one world chunk merge into one mesh, so the console draws a handful of models and never evaluates anything (on real hardware each submit costs ~1 ms flat, so per-instance drawing is not an option). The evaluator is **deterministic** (`hash(seed, node, point)` — adding an unrelated node cannot reshuffle the forest), **prefix-stable** (raising density adds points between the existing ones instead of relayouting) and **cached per node** (a slider at the end of a 20-node graph re-runs one node). Hand edits survive: move, rotate, rescale or delete a single instance and the edit sticks to that point's stable identity through every later re-evaluation. Full guide: [docs/procedural-generation.md](docs/procedural-generation.md).
- **Runtime procedural generation** (*Tools > Procedural*, the mode combo) — the same graph, **compiled into the game and evaluated on the EE** instead of baked: a world that is different every boot and takes no disc space at all. Costs load time, RAM and a much smaller node vocabulary, and the window says which nodes this graph cannot run *before* you build rather than after. Generation reports into the loading screen's progress bar; a **Generate Volume** flow node re-runs a volume at any time with a fresh seed, which is where the variety a player can actually feel comes from (a button press has entropy; a boot clock barely does). Instances merge into per-chunk vertex bags the game builds itself, so the frame draws a handful of bags — and merged geometry with collision contributes world boxes the walker tests, so generated architecture is solid. A **Blocks Fill** node adds the block-world source: it fills the volume with columns of cubes from layered noise and emits only the blocks with a **visible face**, each carrying a 6-bit mask of *which* faces to draw (a flat plain costs two triangles per block instead of twelve), plus `depth` and `height` attributes so grass/dirt/stone is the ordinary filter+pick vocabulary and not a special node — and its solid field is published as the world's **collision**, one 32-bit word per column, so the player walks on the cubes. Full guide: [docs/procedural-runtime.md](docs/procedural-runtime.md).
- **Prefabs** (*Tools > Prefabs*) — build a hut out of primitives, select it, **Create from selection**; from then on it is one thing with a name that you stamp into the world by hand, scatter with a procedural graph (**Pick Prefab**) or spawn while the game runs (**Spawn Prefab**). Members are ordinary scene objects with their flow graphs, stored in the prefab's own local frame, so everything the editor and the runtime already do with an object keeps working. The part that makes it affordable on this machine is the **split**: plain static members are merged into ONE geometry bag (a PS2 submit costs ~1 ms flat, so 20 wall slabs as 20 objects is a third of a frame — as one bag it is nothing), while members that need an identity — a graph, a script, physics, a light — are spawned as real objects out of the clone pool. The Prefabs window states that split per prefab (*"20 merged into 1 draw call, 1 spawned object"*) and marks which member is which, because the second number is the one that runs out. Merged geometry still **collides** (conservative world boxes the walker tests), and a prefab scattered by a procedural volume merges into the *volume's* chunks — which is why 27 rooms cost four draw calls. Full guide: [docs/prefabs.md](docs/prefabs.md).
- **Drone Generator** (*Tools > Drone Generator*) — an ambient/drone music generator, so a level can have a background bed without a DAW: dial a patch in against **live playback** (the sound card plays the patch as you turn the knobs) and **Render** writes `res/audio/<name>.wav` + a re-editable `<name>.drone` patch and adds the track to the Music list — play it with *On Start > Play Music* (Loop on). Nothing new reaches the PS2: the output is the plain 16-bit 22050 Hz stereo WAV `AudioSong` already streams. The synth is a real one, with a **VST-style rotary** for every parameter: **four oscillator layers** (sine/triangle/saw/square/pulse/FM/organ, PolyBLEP band-limited, up to 5-voice unison with detune, stereo spread and slow per-voice **drift** so a held chord never sounds frozen; each layer picks which chord degrees it plays, so one is a sub and another a pad), a **chord progression** of up to 8 steps that **glides** between chords, a filtered **air bed**, sparse **bells** (FM / plucked string / glass, on the beat or free, drawn from the chord or the scale), a resonant SVF **filter**, **three LFOs + a five-point arc envelope over the whole piece routed through a 6-row modulation matrix** (cutoff, resonance, pitch, layer levels, bell density, delay/reverb mix, shimmer, drive, width) — which is what turns a static patch into a piece — and an FX rack: drive, ensemble chorus, tape wow/flutter/hiss, ping-pong delay on musical divisions, an **8-line FDN reverb** with up to a 40-second tail plus **shimmer** (pitch-shifted feedback — the sound everyone means by "ambient reverb"), tilt EQ, stereo width with mono bass, limiter and dither. Background music loops, so **Seamless loop** renders past the end and *adds* that tail over the beginning — what a looping player literally hears — instead of crossfading: measured on *Deep Space Hum*, RMS across the wrap goes 0.1545 → 0.1530 (inaudible) where the un-looped render jumps 0.1688 → 0.0351. The fold is **windowed to zero at its end** (unity, then a raised cosine), because adding a tail and simply stopping leaves a step one *Loop tail* into the file — a tick measured at 0.37 against a 0.11 p99 neighbour jump, now 13× smaller and below the local noise; *Match decay* sizes the tail to the reverb so the wrap keeps its room. A **timeline** turns a patch into a piece: hit **Rec** and turning any knob drops a keyframe at the playhead — a lane appears for that parameter and an amber dot marks the knob as automated (Read/Write behaves like a DAW: with Write off an automated knob shows what the timeline is playing and moving it does not stick). All **137 saveable parameters** are automatable, because the lane list is derived from the same field walk that writes the patch file; a knob dragged for seconds merges into a couple of keyframes instead of a smear; lanes are edited by dragging points (double-click adds, right-click deletes) and automation sets the base value that the LFOs and arc still modulate on top of. The transport has two modes — **Generate** (free-running, for dialling a sound in) and **Record** (**stops at the end of the piece**, and *Rec* writes keyframes while it runs) — and both play from the playhead, because "let me hear how it ends" is a transport need, not a mode. Seeking **settles** the synth rather than just moving the clock: notes snap to the chord and to the level an attack running since that chord began would have reached, the periodic LFOs jump to their analytic phase, and a 1–3 s pre-roll (scaled by the reverb tail) fills the delay and reverb lines — otherwise jumping to 0:50 drops you into the opening fade-in, which is what makes a fragment sound wrong. The strip above the tabs is a foobar-style position bar — ticks, elapsed fill, a triangle per keyframe, `0:27.0 / 1:00` — and clicking it **seeks live playback**, so the timeline drives playback instead of just reporting it. Ten presets (*Deep Space Hum*, *Cathedral Pad*, *Glacial Shimmer*, *Rust Wind*, *Dark Cave*, *Underwater*, *Ritual Bells*, *Machine Room*, *Neon Dusk*), a waveform/scope + spectrum + peak meters display, and everything **deterministic in the seed** — a re-render is byte-identical, so a track is a file you can regenerate rather than a take you must keep. A patch is a **project asset**, not a scratch file: the bottom bar is a document bar (New / Open... / Save, the open path, a `*` for unsaved edits), the Asset Browser gives `.drone` its own kind — *audio project*, with an inspector that reads the patch and says how long it is, how many layers and automation lanes it has and whether it has been rendered — and a track in *Project > Music* that has a patch grows an **Edit** button. **Render WAV asks before replacing an existing track** (it writes two files from a typed name, and the patch is the only copy of the work). Full guide: [docs/drone-generator.md](docs/drone-generator.md).
- **Animated models (.glb, .fbx)** — import a skinned/rigged model (*Project > Assets > Import model...*, then *+ Add object > Model > your file `(animated)`*): **glTF Binary** from Blender, or **FBX** straight from Blender/Maya/3ds Max (read by the vendored [ufbx](https://github.com/ufbx/ufbx); axes/units auto-normalized, so a centimeter Maya rig imports at the right size; FBX animation curves are resampled and keyframe-reduced into the same runtime data, take names like `Armature|Walk` shorten to `Walk`, and textures referenced as separate files are copied into the project on import). A real skeletal runtime plays named clips on the PS2 — EE pose evaluation, VU0 macro-mode skinning, rendered through the same static pipeline as everything else — with crossfade blending between clips and per-object *start clip / autoplay / loop / speed / color / box collision*, plus an optional **`.mtl` material override** (on top of the file's built-in materials, resolved by part name and baked into the model — the same override a static `.obj` takes; the Material picker's **+ New material from this model** extracts the model's own materials into an editable `.mtl` you then edit/paint in the **Material Editor** previewed on the model itself). Trigger clips from the flow graph (the **Animation** node's play/stop pins, **On Animation Finished**) or from scripts (`playAnimation` / `stopAnimation` / `animationFinished`). Clip length is nearly free (~150 KB for a 1500-vertex character with three clips); three stacking LOD levers keep crowds under the frame budget — per-object **draw distance**, project-wide **animation LOD** (distant instances re-pose every 2nd/4th frame) and **mesh LOD** (build-baked decimated variants, static models included). Full guide: [docs/animated-models.md](docs/animated-models.md).
- **Animation editor** — *Tools > Animation Editor*: **non-destructive** per-clip editing with a live preview. Retime a clip (**Time scale**), **trim** it to a range of the source animation (rebased to 0, with interpolated boundary poses), **rename** it to the name scripts and flow nodes use (existing references are retargeted), and set its default **Loop**. The `.glb`/`.fbx` is never rewritten — the edits are folded into the `.tskl` at build time, so the console pays nothing, and the scene viewport applies the same numbers, so what you scrub is what ships. Alongside it, *Project > Preferences > Rendering >* **Animation fps** fixes the classic whole-export mismatch in one place: glTF/FBX store keyframe times in seconds and no frame rate, so a clip animated for 30 fps but exported from a 24 fps Blender scene plays 25% too slow — state the exported fps and the intended fps and every clip is scaled to match. A **Light** combo picks what the preview bakes with — the scene's ambience (the default: what actually ships), a **neutral studio** light, or any of the project's ambience presets — so a deliberately dark scene no longer means a preview you can't read.
- **Texture atlasing** (*Preferences > Build > Texture atlasing*, off by default) — small clamp-safe material textures pack into shared **256×256 pages** at build: one GS VRAM allocation (+~8 KB overhead) per page instead of per texture, fewer texture switches. Conservative eligibility (model UVs checked against the real mesh; tiled terrain, emitters, decals, sphere maps and quality-pinned textures keep their own files); model UVs remap through a `# tyra-uvrect` hint in the baked `.mtl`, primitives remap in the generated builders — sources in `res/` are never touched. Palettized projects share one 256-color CLUT per page, the era-authentic trade. The boot log prints what was packed. Full guide: [docs/texture-atlasing.md](docs/texture-atlasing.md).
- **Static batching** (*Preferences > Rendering > Static object batching*, on by default) — the generated game merges non-moving primitive objects that share a material into combined draw bags at scene load. On real hardware every separate object costs ~1 ms of fixed per-submit EE overhead regardless of size (PCSX2's fast EE hides it), so a map decorated with dozens of small boxes/pillars pays for its object *count* — batched, a cluster pays once. Objects with physics, scripts, flow-graph references, mirror/portal view-list references, save-state or a streaming layer stay individual, and a batched object edited at runtime (Live Link, Raycast-driven actions, scripts) drops back to its own bag automatically — batching is a pure optimization, never a behavior change. The boot log prints `Static batching: N objects in M batches`.
- **Directional lighting** — light direction + ambient/diffuse in preferences, baked into vertex colors; identical shading in the viewport and on the PS2.
- **Point lights** (`+ Add object > Point Light`) — colored pools of light with radius/brightness. By default they bake into nearby vertex colors at build (static, zero runtime cost). Tick **Dynamic (live)** and the light instead registers with the engine every frame: it can **flicker** (torch-like wobble slider), move with its object (Move Object moves the pool of light), hide with Show/Hide Object, and be switched or dimmed at runtime by the **Set Light** flow node (On + Intensity). Dynamic lights light **objects** through the same VU1 per-vertex path as the flashlight — the engine picks the strongest light per mesh, so up to 8 dynamic lights per scene cost virtually nothing over the flashlight alone. On the **terrain** each dynamic light paints a smooth additive ground pool instead (terrain draws in chunks, and a per-chunk pick would cut a pool into rectangles at chunk borders). The camera flashlight gets the same treatment — its pool follows where you aim, so you can light the ground at your own feet, which per-vertex lighting alone cannot do (the beam's footprint there is smaller than a terrain cell). That pool's sprite is swappable (*Player > Flashlight > Pool texture*), which makes it the beam's **shape** knob — drop in a gobo, a cross or a cracked-lens blob (additive, so the shape goes in the RGB channels). Dynamic lights (and the flashlight) also reach **animated .glb models**: their contribution is sampled once per model per frame into the ambient term, so a character walking into a torch's pool of light brightens with it.
- **Light beams** (*Point Light > Beam*) — draw the light source itself: an additive camera-facing **glow corona**, optionally with a **cone shaft** pointing down (street-lamp / stage-light look, vertex colors fading to nothing at the rim). Beams follow the light's runtime state — flicker, Set Light, Show/Hide Object — on dynamic lights, and glow steadily on baked ones. Depth-tested against the finished scene (no z-writes), so walls occlude them correctly.
- **Blob shadows** (*Project > Preferences > Shadows*) — a soft dark terrain-conforming quad under every moving thing (the third-person avatar, animated models, physics objects), fading out as the object rises. One quad per object through the flare's soft-glow sprite as an alpha mask — the classic PS2 trick that visually grounds characters and props for almost nothing.
- **Projected shadows** (*Properties > Projected shadow (live)*, not to be confused with the baked-AO *Cast shadow* next to it) — the real thing, per-object opt-in: the object's geometry renders a second time each frame into a small VRAM target (64×64) from a camera at the light, and the resulting **silhouette** is projected onto a terrain patch under it — the actual shape of the object, following its animation and movement. **Each caster picks its own light**: the point light (baked or dynamic) that lights it most strongly wins, so a prop walking past a torch swings its shadow around and grows it as it closes in — a real diverging point-light shadow, not a parallel one. The scene sun competes on the same footing and wins in daylight; in a night scene lit only by torches it scores nothing and stays out of the way. A dynamic light's shadow breathes with its flicker, stops when *Set Light* switches it off, and dissolves over the outer quarter of the light's radius instead of popping. The engine keeps 4 shadow slots (VRAM allocated only in projects that use the feature); the 4 casters nearest the camera are active and fade out with distance, so slot handoffs never pop. Mark hero objects — each caster costs one extra small render — and keep the cheap blob shadows for the crowd. The shadow lands on whatever **solid surface is under the caster** — the terrain, or geometry: an indoor level's real floor is boxes metres above the heightfield, and the receiver patch follows it up there (extents are the same box the walker stands on, so the shadow lands exactly where the feet do). The patch lies on whatever the surface under its CENTRE is - terrain (following the relief) or a piece of geometry (flat, the way a floor is) - so a prop standing inside the patch can no longer fold it into the air. One placement rule remains: put the light *above* the caster — a light level with a wall's middle throws a shadow with no far edge, and the patch is clamped rather than run to the horizon.
- **Sun lens flare** (*Tools > UI Editor > `[ Lens flare ]`*) — additive flare ghosts along the sun-to-screen-center axis (the sun sits infinitely far along the lighting direction, tinted by the light color). Occlusion is one ray cast per frame against objects + terrain, so the flare eases out when the sun hides behind geometry and eases back in the open — no pixel readbacks, PS2-style. The sprites are procedural (baked at build into `res/hud/flare-*.png`), drawn under the whole HUD. Per-scene brightness in *Scene > Preferences > Post effects*; the **Set Lens Flare** flow node changes it at runtime.
- **God rays** (*Tools > UI Editor > `[ God rays ]`*) — sun light shafts: the frame is bright-passed and iteratively zoomed toward the sun's screen position on the GS (reusing the bloom blur buffers — a few quarter-res blits, zero EE/VU cost), then composited back additively. Sky seen through doorways, trees or fog streaks toward the camera, ICO-style. Works with the sun on screen or just past the edge; per-scene strength + the **Set God Rays** flow node.
- **Baked global illumination + light probes** — the sun gets shadows, the sky becomes a light, and light **bounces**: a red wall tints the floor beside it. A host-side ray tracer walks the scene's *real triangles* (not the analytic boxes the contact shadows use, so a cylinder casts a round shadow) and folds sky, sun, emissive materials and baked point lights into one integrator with interreflection. Static untextured geometry takes it **per pixel**, through the RGB channel of the lightmap the ambient occlusion already ships — no new texture, no new pass, no extra VRAM. Everything else — the player, NPCs, animated models, physics bodies, imported models, textured surfaces — reads an **L1 spherical-harmonic probe grid** (12 bytes a probe), so a character walking from sunlight into a doorway darkens and picks up the interior's colour. The console pays **nothing**: 50 FPS with GI on and off alike. Anything that can move is kept off the lightmap automatically (a lightmap glues the light to the surface — tip a lightmapped crate over and it carries a shadow that matches nothing), with *Properties > Baked lighting* as the manual override. The bake is explicit (*Tools > Ambience Editor > Global illumination*, worker thread + progress, or `--bake-gi`) and cached in `.res-baked/gi/` — a build never re-bakes, and a stale bake is *visible* instead of silently shipped. Previewed live in the viewport. See [docs/global-illumination.md](docs/global-illumination.md).
- **Baked ambient occlusion (contact shadows)** — soft shadows where geometry meets: terrain self-shadowing (ravines, foot of hills) and darkening where objects touch the ground and each other. Baked at build into **per-pixel AO textures** (a terrain map + a per-scene primitive lightmap atlas) drawn as extra blended passes — smooth, no visible triangle edges. Scene-wide strength/radius live in *Tools > Ambience Editor* (enabled by default for new projects); **which objects cast is per object** — *Properties > Cast shadow*. Previewed live in the viewport. Imported/animated models cast but don't receive (their per-vertex bake read as triangulated shading — parked until a lightmap unwrap exists). See [docs/ambient-occlusion.md](docs/ambient-occlusion.md).
- **Sky** — gradient dome (horizon/zenith colors) or flat clear color; scripts can retint it at runtime.
- **HUD from images** — `+ Image (PNG)` imports into `res/hud/`; position/size editable with a live preview over the viewport; rendered in-game as 2D sprites. The built-in **USE prompt** is a pinned entry in *Tools > UI Editor*: reposition/resize it or replace its sprite with a custom PNG (reset to the built-in anytime).
- **Fonts** — *Tools > Font Manager*: the project's typefaces, each an entry (name + a TTF imported into the project or a stock system font). Everything that draws text — HUD texts, menus, loading screens, *Display Text* nodes — picks one **by name**, so restyling a project is one edit here. The first entry is the default every unset reference falls back to; replace it to restyle everything at once. No TTF ever reaches the PS2: static text is rasterized to sprites at build, and only a font a *Display Text* node uses additionally bakes a glyph atlas.
- **On-screen texts** — *Tools > UI Editor > Texts*: named texts (font, size, color, multi-line, drop shadow) baked to sprites at build — the PS2 engine has no font. The *Set Text Visible* flow node's show/hide pins trigger them at runtime, with an optional auto-hide after N seconds: subtitles, tutorial hints, pickup toasts. The string is frozen at build.
- **Runtime text** — the **Display Text** flow node draws a string that is only known while the game runs (a score, a save value, a timer), so it cannot be a pre-baked sprite. Wire any text source into it (*Get Save Text*, *Get Int As Text*, *Position To Text*, ...), give it a font, screen position and size, and drive its **show** and **hide** pins; a static prefix ("Score: ") sits in front of the wired value. It draws glyph by glyph from the font's baked atlas, and that atlas only reaches VRAM the first time the text is actually on screen — a font nobody displays costs nothing.
- **Screen effects** — *Tools > UI Editor* composites the whole screen as one reorderable **screen stack**: the built-in **bloom** (+ color grading) and **film grain** effects and the HUD sprites, dragged into the order they draw (e.g. bloom under the HUD so it doesn't blur the crosshair, grain over everything). Bloom carries a **Threshold** (bright pass) and a **Spread**: at threshold 0 the whole frame glows (soft focus), raised it collapses the halo onto the pixels brighter than the cut — which is what turns an [emissive material](docs/emissive-materials.md) into a glowing object instead of a veil over the picture — while Spread adds blur rounds with doubled tap offsets to grow a tight fringe into a real corona. Bloom itself goes to **2×** (the GS blend factor is a whole byte, so the blur can be over-added for a blown-out glow). Cost: one extra quarter-res GS sprite for the bright pass, four per spread round, no EE time. A **depth of field** effect blurs the image past a focus distance — per-pixel, following real scene depth (the blurred frame is composited back through z-tested sprites). It is authored as its own pinned stack entry (*Amount* / *Focus* / *Range*, per-scene overridable in *Scene > Preferences > Post effects*) that always composites right after the 3D scene, under the whole HUD — sprites stamp depth across their full rectangle, so compositing DoF above them would punch sharp boxes into the blur; pinned underneath, the HUD always stays crisp. At runtime the *Set Depth Of Field* flow node overrides it (custom focus / range / amount, or wire a position to keep an object in focus), switches it off, or restores the scene's authored values (*Scene setting* mode). Need an effect the editor doesn't have? Define your own **custom screen effect** in a `screen-effects/*.screenfx` text file — no editor rebuild. There are no pixel shaders on the PS2, so an effect is written **low-level** (a small manifest + raw GS-blit C++, the same way bloom/grain are built); it appears as a positionable stack entry with numeric parameters. Copy the file to reuse it in other projects: [docs/custom-screen-effects.md](docs/custom-screen-effects.md).
- **Game menus** — *Project* panel, *Menus*: panels baked to sprites at build (title, entry rows, fonts, images, accent) and driven by the dpad in-game. Entry actions: close, switch scene, open the save menu, open a submenu, set/add a save value, fire a flow event — plus stateful **Toggle** and **Choice** rows bound to a save value (the current option label renders right-aligned on the row; Cross / dpad left/right cycle it, flow graphs react via *Value At Least* → *On Condition*).
- **Options menus** — the Menu Editor scaffolds settings screens: **+ Options menu** builds an *OPTIONS* root that opens *AUDIO* / *CONTROLS* / *DISPLAY* submenus (categories are plain submenus, so all styling applies), and **+ Option block** drops a ready-made row bound to a built-in engine setting — music / sound volume, controller deadzone, aim response curve, display mode (480i/480p/1080i/480i field rendering/full-height PAL 576i) and widescreen (4:3/16:9). Each block is a normal Toggle/Choice row you can restyle and relabel; the generated game applies the chosen option to the engine every frame, no flow wiring needed (persisted in the save value like any stateful row). The display-mode row's options are picked from a **dropdown of the engine's scan modes** (offer any subset, in any order, with a free-text label), including a **Default (project)** entry that maps to whatever mode the game booted in on the player's console (the region + PAL-picture default, or the project's fixed mode) — so a typical row is DEFAULT / 480p / 1080i and "default" always means the right thing per region, and an **Apply video mode** row makes it stage-then-commit: while one exists anywhere in the project, cycling the display option only stages the choice and the screen switches when the player picks APPLY (with the keep-or-revert prompt); without one the row keeps the classic switch-on-change behavior. The scaffolded *DISPLAY* submenu includes the APPLY row.
- **Boot splash screens** — *Tools > Loading Screens > Boot splash screens*: images (studio / publisher / "presents" cards) shown in order at startup, after the animated TyraX logo (which can be switched off) and before the loading screen, each for a configurable duration, with fades. Stills or animated logos with sound.
- **Loading screens** — *Tools > Loading Screens*: define named loading screens shown while a scene loads (also at boot). Each has a background color, image and text elements (baked like the HUD) and **progress bars** — *continuous* (a track with a fill that grows) or *quantized* (N segments that light up one per 1/N of progress; segments are colored rects or an optional PNG tinted on/off). The bar reflects **real** load progress: the game counts the work (streamed assets + objects + terrain chunks) and presents the screen every few units. Assign a screen per scene in *Scene > Preferences*, mark one the project default, or leave a scene unset to use the default; with none defined, the built-in `loading.png`-on-black is shown. The master toggle stays *Project > Preferences > "Loading screen between scenes"*. See [docs/loading-screens.md](docs/loading-screens.md).
- **Credits rolls** — *Tools > Credits Editor*: end credits as project-wide data, started by a menu row (action **Play credits** — a title screen's `CREDITS` row) or the *Play Credits* flow node. A roll is a vertical flow of blocks — **headings**, **role/name rows** (the classic two-column credit, several names per role), **wrapped lines**, **images** and **page breaks** — each free to override the roll's size, typeface and color, so restyling a whole roll stays one edit at the top. It **scrolls up** at a chosen speed or plays as **cards** (one screenful at a time, cross-fading — title cards, dedications), over a **music track** it starts (and stops) itself, with a fade in/out, a start delay and an end hold, an optional still **backdrop** image, and a **skip** that accepts the menu confirm action (or one you name) after a short deadline plus a baked `PRESS {{cross}} TO SKIP` hint. A roll **owns the screen and the pad** while it plays — nothing is simulated behind it — and then runs its own **finish action**: resume the game, switch scene, open a menu, fire a flow event (caught by *On Menu Event*), or hold the last frame; a skip runs it too, so a player who skips lands where a player who watched lands. *On Credits Finished* fires either way. Long rolls belong in a text editor, so **Import text...** reads a plain-text format (`# SECTION`, `Role: Name`, `> centered`, `[image ... 0.5]`, `---` for a page break) and *Re-import* picks the file up again after an edit. On the console the roll is a **strip of baked page textures** the runtime scrolls — two sprites a frame whatever its length — and because the GS pins every texture it draws, the editor prints the page count, the running time and the VRAM estimate under a preview that draws **the same baked pages the console gets**. Full guide: [docs/credits.md](docs/credits.md).
- **Runtime scene** — scripts receive mutable `RuntimeObject`s (move/hide/recolor objects every frame); geometry rebuilds automatically.
- **Project preferences** (`Project > Preferences`, `Ctrl+,`) — the project's preset (read-only: it is picked once in *New Project* and fixed for the project's life, since it decides which user-ownable game sources are generated), terrain size and detail (max grid cells), **video output** (target system NTSC/PAL/auto plus the scan mode: stock interlaced 480i/576i, interlaced with **true field rendering** — a fresh half-height 512x224 image every field, i.e. 50/60 distinct pictures per second at full speed for about half the fill and VRAM cost of whole frames, the classic PS2-era recipe — flicker-free **progressive 480p**, pillarboxed **1080i** — the two DTV modes need component cables on a real console and always run at 60 Hz — or full-height **PAL 576i**: a true 512-line PAL frame (the "full PAL" of European retail releases, ~14% more picture than the NTSC-sized modes), always a 50 Hz PAL signal regardless of the target system, at the cost of ~380 KB of GS VRAM. The region-following interlaced mode additionally has a **PAL picture** choice — *Letterbox* keeps the classic NTSC-size 448-line picture on PAL consoles, *Full-height 576i* promotes them to the true 512-line frame at boot (NTSC consoles always get 480i), so one build serves both regions the way the author intends; PCSX2 shows every mode — and a **Widescreen (16:9)** switch that widens the projection anamorphically for widescreen TVs), **triangle handling** (*Precise clipping on VU1* — the default: no holes at screen edges and no EE cost, triangles are clipped by the VU1 microprograms; *Precise clipping on EE* — the legacy CPU clipper, kept for comparison/fallback (projects saved before the VU1 default keep it automatically); *Fast culling* — fastest, large near triangles may vanish), sky color, the player camera defaults (eye/body height, walk/look speed) for the two player presets or, for the empty one, the orbit speed — how fast the camera circles the terrain when no Player object owns it, 0 (the Empty preset's default) parking it at a fixed vantage point. The scan mode and widescreen can also be changed at runtime from the flow graph (**Set Display Mode** / **Set Widescreen**): Set Display Mode optionally shows a "keep video mode?" prompt that reverts automatically unless the player confirms with X in time — so a mode the TV can't display never strands anyone on a black screen. Stored in the `<name>.tyra` project file and baked into the generated `terrain_config.hpp` on every build; the viewport reflects sky color and terrain detail immediately. A **debug** build profile also enables on-screen overlays (*Show FPS*, *Show memory usage*, a per-phase EE-time **frame profiler** — whole frame / scene / usable-highlight / particles; see [docs/profiling.md](docs/profiling.md) — and *Show areas*, which draws Area objects in the game as wireframe boxes so an invisible volume stops being invisible when you are debugging why a zone did not unload), all stripped from release builds.
- **Pickable objects** — check **Pickable** on any solid object and the player can press **USE** on it to pick it up (the on-screen prompt says **PICK UP** instead of USE — built-in `res/hud/pickup.png`, replace to customize): it hovers a short reach in front of the face and is **swept against the world every frame**, so it keeps colliding with walls and props — you can neither push it through geometry nor park it behind something. The carry reach follows the third-person spring arm's policy: a blocked reach **snaps in** (the object comes closer to the face, never into the wall) and eases back out when the wall clears; a **carry whisker** in the walker pushes the carrying player back from geometry the object no longer fits in front of, so you can't press face-first into a wall while holding something. It stops colliding only with its *carrier* (it can't wedge the player, and the third-person spring arm ignores it). USE again drops it exactly where it hovers — always a legal spot; give the object **Physics** and it's handed straight back to the rigid-body sim on release (it wakes, falls, bounces and rolls with its own mass/bounce/friction/tumble), while a non-physics object simply stays where you left it. An experimental **Can throw** option launches the carried object with **Circle** (`BTN_THROW`): a physics object is thrown *by the sim* — it arcs, bounces off walls and tumbles to a stop — and a non-physics one flies a simple swept arc that stops on the first hit. Reach, throw speed and the button live in `inc/controls.hpp`. A pickable object can also be *Usable* — the same press fires **On Used** (wire a grab sound) and picks it up; while your hands are full there is no use-targeting, USE means "drop".
- **Usable-object highlight** — objects marked *Usable* glow while the player is within a proximity distance (color / rim width / blur steps / opacity in *Preferences > Usable objects*, per-scene overridable). Drawn cheaply on VU1 as grown silhouette shells; opacity sets the strongest shell's transparency (the rest fade from it), and an experimental **Draw over object** toggle paints the glow *on* the surface instead of only a rim behind it.
- **Build & Run in PCSX2** (`F5`) — builds the ELF inside a Docker container (the `h4570/tyra` image with the PS2DEV toolchain) and launches it in PCSX2. Build logs stream into the *Output* window.
- **The run toolbar** — the menu bar carries the whole build/run loop as icons: **Save**, **Build** (no run), then **Play**, its caret dropdown, **Debug** and **Stop**. The dropdown picks the **target** — *Emulator (PCSX2)* or *PlayStation 2 (ps2link)* — and both triangles are colored by it, **green for the emulator, blue for the console**, so you can see where the next run goes without opening anything. Under the target sit the run variants for it: **Run**, **Run without build** and **Debug**. **Debug** (also its own button, a play triangle wearing a breakpoint dot) builds & runs and opens the *Debugger* panel; it stays on the bar always but greys out outside the *Debug* build profile, because Live Link, the Live Debugger and Live Logic only exist in debug builds. **Stop** cancels a running build, and otherwise closes PCSX2 or stops the game on the console, following the same target. The target choice is machine-global (`editor.ini`), not project data; `F5`/`Ctrl+F5` (emulator) and `F6`/`Ctrl+F6` (console) stay target-explicit and ignore it. The live chips (LIVE / DBG / LOGIC / SESSION) follow to the right.
- **Live Link** — edit the **running** game: with the *debug* build profile, moving / rotating / scaling / recoloring objects streams into the game live (a gizmo drag moves the object on screen as you drag), and **adding / deleting objects works too** — new objects are instantiated through the game's runtime spawn pool (cloning a same-recipe authored object), deleted ones are hidden, undo restores them. Works in PCSX2 **and on a real PS2** — the snapshots travel over the same host filesystem the game loads assets from, so no extra transport exists. The toolbar **LIVE chip** shows the state (green streaming / amber "rebuild" when an edit can't be applied live — recipes changed, no template to clone, baked lights/decals/mirrors…) and **clicking it toggles Live Link per project** (also *Build > Live Link* and *Project > Preferences > Build*); off = the game is built without the poller, and release builds never carry it. **Texture hot reload** rides the same channel: repaint a texture in the Material Editor (or re-bake its AO layer) and the running game **re-uploads the pixels into the texture's existing GS VRAM allocation** within a fraction of a second — paint in the editor, watch it change on the console, no rebuild. See [docs/live-link.md](docs/live-link.md).
- **The frame's vital signs** — *Debugger > Stats*: FPS, what went to VU1 this frame (bag flushes, quadwords, vertices), **GS VRAM** free with its low-water mark, resident textures, uploads and evictions, free **EE RAM** on request, and the scene's object counts. Plus a **flush map** — every draw of the last frame with its vertex count, fattest highlighted, **click one to capture it**. None of it is newly measured: the engine and the VU1 tap already counted all of it on the console, and it was simply never carried across. See [docs/devkit.md](docs/devkit.md).
- **See what VU1 was fed** — VU1 debugging is blind (no printf, output straight to the GS), so the devkit taps the one thing that *is* ours: the DMA chain the EE builds for every draw. One click captures the next packet and the editor decodes it — DMA tags, VIF `UNPACK`s with their VU1 addresses, the `MSCAL` that names the microprogram — plus a **wireframe of the exact vertex stream** that went across (orbit it with the mouse). A frame sends one chain per bag flush, so **each click walks to the next draw** (or pin one and watch it over time), and one flush holds a position stream per mesh — a slider picks which the wireframe draws. Above it the panel prints **what looks wrong**: a staged packet that misses the drawing window, triangles spanning the whole GS plane, degenerate or fully transparent geometry. Headless: `--dump-vucap`. See [docs/devkit.md](docs/devkit.md).
- **Crashes report themselves** — a failed assertion or a recovered asset error prints a delimited **TYRAX** block that the editor pops in a copyable dialog; a game that simply *stops* is caught by the devkit's heartbeat ("stopped reporting at frame 1487") and shown next to **what the graphs were doing in the seconds before**; and with the *EE crash handler* on, a real CPU exception says so **on the TV** and writes a register dump plus backtrace that the editor resolves to **function names and source lines** through the PS2 toolchain (`--symbolize` headlessly), with a **Run again** button next to it. See [docs/devkit.md](docs/devkit.md).
- **A real devkit, with a receipt** — Live Link, the Live Debugger, Live Logic, the time machine and the Remote Pad form one development kit for the console (all of them over the same host filesystem, PCSX2 **and** real PS2). The part that matters for shipping: **a release build carries none of it** — the generated runtimes become empty translation units, the predicates become compile-time `false` so the calls fold away, and the instrumentation is never emitted. That claim is *checked*, not asserted: every release build runs an **audit of its own ELF** (`--audit-release`) that scans for deliberate devkit markers and the channel file names, and prints the verdict with the numbers. Measured on one project: debug carries ~18 KiB of extra code and ~145 KiB of `.bss`; release comes back **clean**. See [docs/devkit.md](docs/devkit.md).
- **The time machine** — the running game captures everything it mutates (object transforms and physics, animation, flow variables, save values, where the player stands) a few times a second into one small fixed-size file next to the ELF; the editor keeps a history of those captures **in memory** and the Debugger's *Rewind* tab pushes any of them back, so the PlayStation 2 snaps into the state it was in seconds ago and keeps running from there — no rebuild, no reboot. Together with Live Logic that is the whole loop: rewind a few seconds, fix the graph on the running game, and watch the fix play out on the situation that just broke. The history is bounded by a RAM budget (`Edit > Preferences`, 128 MB by default) and never grows on disk; a release build carries none of it. See [docs/time-machine.md](docs/time-machine.md).
- **Live Logic** — **edit a flow graph and the running game changes, with no rebuild.** Graphs normally compile to C++ (that is why editing one meant a Docker build); with the *debug* profile the editor **compiles the graph itself** into a pre-resolved instruction list, drops it next to the ELF on the same host filesystem, and a small interpreter in the game runs it while the natively compiled script for that graph stands down. Change a timer, a color, a radius, rewire the exec chain — it takes effect in a fraction of a second, on PCSX2 **and on a real PS2**. Triggers, object/scene/HUD/variable/save actions, delays, logic gates and conditions are covered; graphs using audio, AI, animation, spawning or runtime text are named in the *Debugger > Logic* tab and still need a build (the **LOGIC** chip goes amber). A patched graph shares variables, save values and Live-Debugger node keys with the compiled ones, so breakpoints and node highlighting keep working. See [docs/live-logic.md](docs/live-logic.md).
- **Live Debugger** — the other direction of Live Link: **step through your game's logic while it runs on the PS2**. A debug build reports every flow-graph node it fires, so the *Flow Graph* window becomes a live instrument — node titles glow as they run, the exec links behind them light up, hit counters tick in the corners. Set a **breakpoint** on a node (right-click it) and the game **stops** — world frozen, picture still up — then **Continue** (F10), **Step frame** (F11) or **Step node** (run until anything fires). The *Debugger* panel (F9, plus a built-in **Debugger** window layout) watches every flow variable and save value live, lists breakpoints, and keeps a **rewindable timeline**: scrub back through the last ~900 frames and the graph replays what fired on each one. You can even **fire a trigger from the editor** to test a branch without walking to it. Same host-filesystem channel as Live Link, so PCSX2 and a real console over ps2link work identically; the toolbar **DBG chip** shows fps / halted / rebuild-needed. Release builds carry none of it (the hooks compile to nothing). See [docs/live-debugger.md](docs/live-debugger.md).
- **UI scripting** — **the editor can drive itself.** `tyrax-editor --ui-script <project> "click Tools; click 'Remote Pad'; hold 'Remote Pad/Cross' 2; shot pad.png"` runs the real editor and holds its own mouse and keyboard, naming **widgets** instead of pixels — so a script does not care about DPI, UI scale, or where a panel is docked, and **no window needs the keyboard focus**. It falls out of two things Dear ImGui already does: it announces every widget it submits (label, rectangle, checked/open state) through hook functions meant for a test engine, and its input is a queue anyone can push to. `dump` prints every widget on screen with its state, which is how you find out what a dialog's button is called; `expect` / `expect-checked` turn that into assertions, and the exit code gates a shell script. The `imgui_test_engine` library is *not* vendored — none of it is needed. See [docs/ui-scripting.md](docs/ui-scripting.md).
- **Remote Pad** — **hold the running game's controller from the editor.** *Tools > Remote Pad* draws a DualShock you can click (and a keyboard mode: WASD/arrows on the left stick, IJKL on the right, Space = Cross…), and the game overlays that state on its physical pad. The point is that **nothing needs the window focus**: PCSX2 can sit behind the editor or on the other monitor and still be driven — so testing a pad-driven feature no longer means clicking into the emulator first. The same channel is **scriptable**: `tyrax-editor --pad <project> "stick l 0 -127; wait 2; press cross"` drives a running game from a command line, which is what makes an unattended input test (drive, then screenshot) possible at all. Works in PCSX2 **and on a real PS2** over the same host filesystem, drives both connectors (so a two-player hot-join is testable with no second controller), and a driver that stops refreshing the state has it dropped rather than leaving a direction held. Release builds carry none of it. See [docs/remote-pad.md](docs/remote-pad.md).
- **IOP compute** — **run your own code on the PS2's other CPU.** Every PS2 carries an R3000A that exists so the console can be a PS1 — in a fat unit it literally *is* the PlayStation's processor — and Sony's documentation reserves it for I/O. Turn *IOP compute* on and the project builds **its own IRX module from its own C** (`iop/user_jobs.c`), embedded in the game's ELF; the EE hands it integer jobs over SIF RPC and carries on with the frame, calling them from a script (`txiop::submit` / `txiop::poll`) or from the **Run IOP Job** flow node, which has a `no IOP` exec output so the fallback is part of the graph. The gate is the interesting part: there is **no "am I a fat PS2" check**, because console identity cannot be read honestly (`rom0:ROMVER` reports the BIOS, which says nothing under an emulator). Instead the boot loads the module, binds its RPC and makes the IOP compute a known hash **against the EE computing the same hash** — `txiop::available()` is true only if that comes back correct, so the same code runs everywhere and simply takes the EE path where it must. Measured in PCSX2: 145-200 µs per round trip in a real game (~110 µs on an otherwise bare IOP), the IOP ~6.3× slower than the EE at the same integer loop, and 1.40 MB of IOP RAM free once audsrv and the pad have taken theirs — which says exactly what this is for (chunky integer work whose answer can wait a few frames) and what it is not (anything per-frame, and anything with a float: the IOP has no FPU). Unlike the devkit layers it **ships in release**. See [docs/iop-compute.md](docs/iop-compute.md).
- **Graceful errors** — engine errors in the running game no longer take over the console screen. **Missing assets degrade instead of crashing**: a missing/broken texture shows an obvious magenta placeholder, a missing model/sound/animation is skipped, and the game keeps running. Genuinely fatal errors (a real assertion) halt the game with the last frame left on screen. Either way the editor tails the game log and pops the error in a **copyable** dialog (worded "kept running" vs "stopped"), flashing the editor window for attention. The same text is in the *Debug* window (*Game log*). Turn the popup off with *Pop up on errors* there (or in the dialog) to let errors go only to the console — the setting lives in `editor.ini`.

## Requirements

- **Windows or Linux.**
- [Docker](https://www.docker.com/products/docker-desktop/) running (Docker Desktop on Windows, `docker` + the compose plugin on Linux) — the generated game is compiled inside the `h4570/tyra` container.
- [PCSX2](https://pcsx2.net/) with a BIOS configured. Auto-detected in `Program Files\PCSX2` on Windows, and on PATH / as a flatpak / as an AppImage under `~/Applications` or `~/Downloads` on Linux. Any other location can be pointed at under `Edit > Preferences`.
- To build the editor:
  - Windows: CMake, Ninja, GCC/MinGW (e.g. `scoop install mingw cmake ninja`). **MinGW only** — MSVC cannot compile `src/templates.cpp` (see the Quickstart note).
  - Linux: CMake, Ninja, GCC and the X11/Wayland/GL development headers — `./setup.sh --deps` installs them for apt / dnf / pacman / zypper. `zenity` (or `kdialog`) provides the native file dialogs; without one the editor still builds and runs, but the Open/Import buttons have nothing to open (`build.sh` warns).
- **Keep the project path short.** PCSX2's `host:` loader silently refuses an ELF path longer than about 145 characters — it loads the ELF and the game never starts, with a black window and nothing in the log. The editor warns in the *Output* panel when a project is past the limit; move it somewhere shorter. (Easy to hit on Linux: a home directory plus a deep tree adds up fast.)

## CLI

Projects can also be created and built headlessly:

```bash
tyrax-editor --new <name> <parentDir> [width] [depth] [empty|fpp|thirdperson] [unitsPerMeter] [--no-terrain]
tyrax-editor --build <projectDir> [--run] [--rebuild]   # --rebuild = from scratch
tyrax-editor --export-fdvdb <projectDir> [--fdvdb-dir <dir>]   # disc that boots on a STOCK PS2
tyrax-editor --resave <projectDir>        # load + save (runs format migrations)
tyrax-editor --refresh-gen <projectDir>   # regenerate game sources (no Docker)
tyrax-editor --debug-state [dir]          # which project is being debugged, and how fresh its devkit files are
tyrax-editor <projectDir|project.tyra>    # open GUI with a project loaded
```

(`build\tyrax-editor.exe` on Windows, `build/tyrax-editor` on Linux.)

`--resave` loads a project and writes it straight back out, running every
on-disk format migration in the process (e.g. stamping stable object ids on
older projects). Use it to batch-migrate existing projects to the current
format without opening the GUI.

`--new` takes the same defaults as the dialog: `100 100` terrain, the `empty`
preset and `unitsPerMeter` = 1 when omitted, the **debug** profile with Live
Link on and USB keyboard & mouse off. It prints the terrain size and the world
scale it used. The preset argument takes the same three values the dialog
offers (`fpp`, `thirdperson`, `empty`); anything else is treated as `empty`.

`--export-fdvdb` is export-only, like the rest of the disc tooling: it writes the
image from whatever is in `bin/`, so run `--build` first (that keeps it
Docker-free and scriptable). Without `--fdvdb-dir` the FreeDVDBoot folder comes
from `editor.ini`. See [docs/freedvdboot.md](docs/freedvdboot.md).

A second family of commands targets AI assistants working inside a generated
project — `--dump`, `--list-nodes`, `--dump-graph`, `--apply-graph`,
`--ai-graph`, `--add-ai-support` — see [docs/ai-tools.md](docs/ai-tools.md).

## How Build & Run works

1. `docker compose up -d` in the project directory (the first run downloads the `h4570/tyra` image). Each project gets its own container (`<name>-compiler-1`) straight from that image — there is no per-project image to build.
2. The Tyra engine sources live **in this repo** (`vendor/tyra`, bind-mounted read-only at `/engine-src`). The Runner syncs them into the shared build volume (`tyra-engine-<hash of the engine path>`, mounted at `/tyra`) with a checksum `rsync`; when anything changed, `libtyra` is rebuilt once and every game relinks against it — all projects built from the same checkout share the result. The VU1 microprograms sit outside `make`'s dependency tracking and are force-rebuilt, but only when a VU source (`.vclpp`/`.vcl`/`.vsm`/`.i`/`.h`) actually changed — editing engine C++ costs seconds, not the two minutes `vcl` needs for the whole set.
3. `rsync` project sources into the container volume (`/host` → `/src`).
4. `make -j` inside the container (`mips64r5900el-ps2-elf-g++` compiler).
5. `rsync` the `bin/` directory back to the host.
6. Launch `pcsx2-qt -elf <project>/bin/<name>.elf`.

Every step is incremental, and that includes the code generation: a generated
file whose content did not change is not rewritten, so `make` sees the same
timestamps it left behind and a build with nothing to do finishes in seconds.
When something goes wrong in a way an incremental build cannot see, **Build >
Rebuild** (`--build <projectDir> --rebuild`) drops all of it — the container,
the game objects, the compiled engine — and builds from source. *Clean* is the
neighbouring hammer: it also wipes `bin\` on this machine.

## Run on a real PS2 (network deploy)

With a PS2 connected to the LAN and running the **TyraX ps2link**,
**Build > Build && Run on PS2** (`F6`) boots the
game on the console over ethernet: the ELF and every asset are served straight
from the project's `bin\` on this PC (no ISO, no SMB), and the console's log
streams live into the *Output* window as `[ps2]` lines. Set the console's IP
under `Edit > Preferences > Real PS2` (a machine-global editor setting, shared
by every project); headless: `--build <projectDir>
--run-ps2 [ip]`. The editor drives the console with a patched
[ps2client](https://github.com/ps2dev/ps2client) shipped in `tools/ps2client`
(see the README there — the patch fixes a Nagle/delayed-ACK stall that made
file serving ~100x slower).

The console side is **always our own [ps2link](https://github.com/ps2dev/ps2link)**:
a pinned upstream plus this repo's patch, built in Docker by
[`tools/ps2link/build.ps1`](tools/ps2link/README.md) (`build.sh` on Linux) and
flashed onto the memory card once — nothing downloads a ps2link for you, and
stock ps2link is not a supported target: ours bakes in the USB keyboard/mouse
stack, and **fixes the hangs that made a network session need a console reset**
(upstream's `host:` receive loop spun forever when the PC closed the socket, its
reply parser desynced permanently on any unexpected packet, its IOP exception
handler faulted before it could report a crash, and its IOP reset waited on an
inverted condition). It also **silences the SPU2 on reset**, so a redeploy no
longer leaves the dead game's voices looping — the chip keeps its registers
across an IOP reset, which is why that used to need a separate silencer ELF
deployed after every Stop. The boot banner carries an `r<n>` revision so you can
tell which fixes a flashed card has. The one-time console setup — hardware, flashing,
`IPCONFIG.DAT`, firewall ports, what every failure message means — is
**[docs/ps2link-setup.md](docs/ps2link-setup.md)**.

## The in-tree Tyra engine

`vendor/tyra/engine` is a fork of the [Tyra engine](https://github.com/h4570/tyra) (Apache License 2.0, forked at `9273416`; license text in [`vendor/tyra/LICENSE`](vendor/tyra/LICENSE)), maintained directly in this repo — edit it and the next Build & Run picks the change up automatically. The editor's modifications over upstream (marked `Modified by TyraX` / `TyraX guard band` in the sources):

- `planes_clip_algorithm.cpp` — Cohen–Sutherland outcodes: fully-visible triangles skip the 6-plane clipper, fully-outside ones are rejected instantly.
- `stapip_clipper.cpp`, `stapip_qbuffer.cpp` — static pools instead of per-call heap allocations.
- `render_bbox.cpp` — guard-band frustum margins; only near-plane-crossing geometry goes to the EE clipper, side overflow is left to the GS scissor.
- `vcl_sml.i` (`PerformClipCheck`) — VU1 guard band: XY accepted up to 3× outside the clip volume (the GS scissor trims pixels), with an explicit w ≤ 0 test for behind-the-camera vertices.
- `audio_song.cpp` — the song player reads the WAV header (PCM 8/16-bit, mono/stereo, standard rates, arbitrary chunk layout) instead of assuming 16-bit/22050 Hz/stereo with samples at a fixed offset.
- `pad.cpp` — `Pad::setActuators()`: runtime DualShock vibration control (the on/off buzz motor + the 0–255 heavy motor), driven by the *Vibrate Pad* flow node and the `padVibrate()` script helper.

Generated games additionally enable the real per-triangle clipper (`fullClipChecks` + `Precise` culling) and correct `PlanesClipAlgorithm::clipMargin` (the upstream default pushes the near clip plane ~10 units away from the camera).

Before each build the editor refreshes its generated files: `docker-compose.yml`, `inc/terrain_config.hpp` and `inc/scene_data.hpp` are always rewritten from project data; `src/terrain_game.cpp` and `inc/terrain_game.hpp` are rewritten only while their first line still contains the `Generated by TyraX` marker — delete that line to take ownership of a file (scene objects will then stop syncing into the game code automatically).


## Example projects

Every project under [examples/](examples) opens with `File > Open Project` and
has its own README saying what to look at and how it is wired.

Fair warning: the examples are work in progress. They were built to prove their
feature, not to be pretty — expect programmer art and rough edges while they
wait for their polish pass.

| Example | What it shows |
| --- | --- |
| [impostor-grove](examples/impostor-grove) | A walkable wooded ruin with generated trees and configurable 4/8/16-view, two-triangle distant impostors and a universal-baked waystone |
| [showcase](examples/showcase) | **Start here.** **Aster — The Tide Observatory**: a playable coastal garden with precision-built arcades, a moving planetarium, CC0 props, cinematics, skeletal animation, a portal-linked vaulted cellar, optical experiments and collectible lenses |
| [script-cookbook](examples/script-cookbook) | Everything about C++ scripts as a walkable level: easing, raycasts, physics, spawning, input, sound, saves, HUD, World Facts, events to and from graphs, callbacks, and script extensions (the **Essentials** library, and **Checkpoints**, written in the project as a how-to) - one station per topic, each configured through public fields, with [the cookbook](docs/script-cookbook.md) beside it |
| [layer-streaming](examples/layer-streaming) | Two buildings, one corridor — and the building behind you quietly stops existing, GTA3-style; its ambience and a corridor sound bank stream with it |
| [large-terrain](examples/large-terrain) | A 2048×2048 world that could never fit in 32 MB of RAM. It doesn't have to |
| [deep-forest](examples/deep-forest) | A 2048×2048 daylight map with 7,000 instanced broadleaf trees and Blender rocks, cheap far models and a reproducible physical-PS2 density/LOD sweep |
| [night-walk](examples/night-walk) | A dark backlot and a torch that projects, lands on real walls, and carves shadows — every flashlight feature in one yard |
| [cutscene-demo](examples/cutscene-demo) | 14 seconds of dolly, hard cut, shake, FOV ramp and cinema bars. Skippable, of course |
| [conversations](examples/conversations) | A small village where people talk, sell apples, open a gate for one and remember you: [conversations](docs/conversations.md) on PS2, Xbox and PC |
| [plugin-lab](examples/plugin-lab) | A village square brought to life by five [plugins](docs/plugins-for-games.md) on PC: conversations, cameras, characters with minds, treasures with their own models and sounds, and a command window. Change a line while it runs |
| [nav-ai](examples/nav-ai) | A guard that patrols, spots you, and chases you around the wall instead of into it. The rabbit just runs |
| [particle-lab](examples/particle-lab) | A campfire, its smoke, a chimney reusing the same smoke, torch sparks and magic motes - all from the particle library with generated textures |
| [physics-playground](examples/physics-playground) | 28 hyperactive bodies and imported furniture (stools, barriers, chairs, a table) rain onto a terraced slope. Doubles as the physics benchmark |
| [object-spawning](examples/object-spawning) | GTA-style traffic conjured and dismissed by two flow-graph nodes |
| [portals](examples/portals) | A cube falls through a portal pair forever. You get to walk through instead |
| [mirror-room](examples/mirror-room) | The classic PS2 mirror trick, shown from backstage — your reflection included |
| [raytraced-mirror](examples/raytraced-mirror) | Reflections ray-traced per pixel on VU0. On a PS2. There's a resolution knob |
| [reflections](examples/reflections) | Static sphere maps vs the live `@sky` mode — with a sky cycler so you can catch the difference |
| [probe-aim](examples/probe-aim) | A chrome ball that shows what's behind you: probes aimed along the reflected ray |
| [texture-atlas-filtering](examples/texture-atlas-filtering) | Thirty crates, thirty tiny textures, one shared GS page - 65 KB of VRAM back, measured both ways - with Smooth, Pixel and Pixel close-up rows on that same page |
| [texture-feeds](examples/texture-feeds) | Two monitors on a wall — one plays live CCTV, the other a raytraced mirror |
| [lighting](examples/lighting) | One night plaza wearing everything at once: flickering torches, a street lamp carving shadow volumes, a moon, fog and a held-off-the-eye flashlight |
| [glow](examples/glow) | A midnight walk through four stations of things that glow |
| [global-illumination](examples/global-illumination) | One red wall, one green wall — every other tint in the room is bounce |
| [gi-showcase](examples/gi-showcase) | The guided GI tour, ending in a room lit by nothing but bounce |
| [probe-lighting](examples/probe-lighting) | Full RGB SH L1 lights an animated CC0 humanoid while walking indoors |
| [day-night](examples/day-night) | The same place at dawn, noon, dusk and night — plus one scene where the clock actually runs |
| [material-lab](examples/material-lab) | The material pipeline on a single pedestal: baked AO, smart masks, atlasing, live reload |
| [procedural](examples/procedural) | Every node in the scatter library at work in six volumes, baked down to 17 chunk meshes |
| [ambient-occlusion](examples/ambient-occlusion) | A village on sculpted ground: contact shadows, a ravine that darkens and a bare bank that does not |
| [baked-shadows](examples/baked-shadows) | A late-afternoon yard where ten casters throw long shadows for ONE draw call — onto a textured brick wall, which is the one thing a lightmap cannot do |
| [blocks-terrain](examples/blocks-terrain) | A cube world the EE invents at boot. Press TRIANGLE for a new one. Still 50 FPS |
| [cube](examples/cube) | A 3×3×3 lattice of Blender-authored industrial rooms — tinted prefabs, shared atlas and runtime reshuffling |
| [world-facts](examples/world-facts) | Every fact type and all four persistence tiers, exercised across a two-scene level |
| [save-points](examples/save-points) | Both halves of saving: in-RAM checkpoints, and a 3-slot memory-card shrine with a 3D icon |
| [hud-animation](examples/hud-animation) | Health, stamina and segmented progress bars, plus looped motion, transitions and one-shot HUD effects |
| [credits](examples/credits) | An end roll straight from a text file — plus a card-mode dedication that remembers where you left it |
| [two-players](examples/two-players) | Couch co-op: 1P/2P title menu, split screen, and a friend hot-joining on pad 2 |
| [reverb-rooms](examples/reverb-rooms) | The same knock in four rooms. Only the acoustics change |
| [custom-nodes](examples/custom-nodes) | Roll your own flow nodes: one backed by C++, one written inline |
| [endless-scroller](examples/endless-scroller) | An infinite tunnel, tiled from a single authored chunk |
| [endless-runner](examples/endless-runner) | An endless track that never repeats — variant groups, per-chunk odds, ever-rising speed |
| [upscaler-lab](examples/upscaler-lab) | A fill-bound haze yard with a shadow-volume lamp: particles drawn at a quarter of the pixels, 2.5× on real hardware |
| [video-modes](examples/video-modes) | 480i / 480p / 1080i and 4:3 / 16:9, switched at runtime — with keep-or-revert |
| [vu-lab](examples/vu-lab) | Six props on five VU1 paths — capture a draw off the console, replay it on the host |
| [character-generator](examples/character-generator) | Six generated characters and a Blender-authored Night Warden on the same playable rig |
| [big-city](examples/big-city) | A generated 1.4 km city: 120 roads, ring road, tram, railway with a bridge, 2 420 objects in auto-streamed districts, roads streamed by distance; how far 32 MB of EE RAM goes, measured |
| [vehicle-playground](examples/vehicle-playground) | Motor District: thirteen roads with T's, a fork, a slip road and a corner, a level crossing and a tram line, CC0 city scenery, three driveable car models, day/night and live paint reflections; painted procedural district with road and overlap checks |

## CLI
- [examples/raytraced-mirror](examples/raytraced-mirror) — the **raytraced Mirror** PoC as a playable level: a glass wall whose reflection is **ray-traced per pixel on a VU0 microprogram** every frame — floating balls, a textured crate and an animated model all reflecting live (spheres, slabs, textured triangle meshes and skinned proxies), your own reflection following you, and a *Reflection resolution* knob from 32×32 up to a glorious slideshow at 512×512 (see its [README](examples/raytraced-mirror/README.md)).
- [examples/texture-feeds](examples/texture-feeds) — **live screens**: two monitors on a wall, one showing a **CCTV camera feed** (a Camera entity rendering the scene — terrain and all — into a texture every frame), the other **streaming a raytraced mirror's image** onto an ordinary box; the classic 2002 security-monitor set piece, both feed kinds live in one frame (see its [README](examples/texture-feeds/README.md)).
- [examples/material-lab](examples/material-lab) — the **material pipeline on one pedestal**: a stone altar whose texture is a live layer stack (base stone → **raytraced baked AO** → **smart masks**: cavity grime + noise-broken edge wear, all regenerable in the Material Editor), brick pillars and tiled orbs shipping inside a shared **texture atlas** (`Texture atlas: 3 textures in 2 page(s)` in the boot log), a big **paint canvas** wall wired for **live texture hot reload** (F5, paint, watch the console repaint itself — the canvas is deliberately too big for the atlas so it stays hot-reloadable), a reusable `worn-stone` **material preset** and per-material `# tyra-bake` parameters; opens with the Material Editor already docked, ships debug so the live loop works out of the box (see its [README](examples/material-lab/README.md)).
- [examples/procedural](examples/procedural) — **[procedural generation](docs/procedural-generation.md) end to end**: six volumes in one map that between them use every node in the library — a forest with noise clearings that stops partway up a steep ridge and keeps clear of the plaza *by name*, an orchard on a jittered grid sized by a mask, a curve of fence posts doubled by an `Array` stepping in point space, a **12-pillar colonnade placed exactly** by `Radial Array`, a tapering `Array` cairn, and floating crystals merged from a volume and a surface scatter. 345 instances bake down to **17 chunk meshes / 6 894 triangles**, and the project opens on its own Procedural layout so the graph editor is already there (see its [README](examples/procedural/README.md)).
- [examples/blocks-terrain](examples/blocks-terrain) — **[a world of cubes generated on the console](docs/procedural-runtime.md)**: a 44x44 lattice up to 14 blocks tall, built by the EE at boot and rebuilt with a fresh landscape whenever you press TRIANGLE. ~2 400 blocks exist out of the 27 000 the field describes, because `Blocks Fill` never generates what nothing can see; five `Filter by Attribute` branches turn `depth` and `height` into snow/sand/grass/dirt/stone; the solid field is the collision the player walks on. ~9 draw calls, **50 FPS** (see its [README](examples/blocks-terrain/README.md)).
- [examples/cube](examples/cube) — **[prefabs](docs/prefabs.md) meeting [runtime generation](docs/procedural-runtime.md)** in a three-node graph: `Scatter on Grid` with *Levels* 3 makes a 3x3x3 lattice, `Pick Prefab` drops one of four room prefabs into every cell, and 540 wall slabs come out as **~4 draw calls** at 50 FPS. One room variant carries a turning cube - the member that *cannot* merge, and therefore the one that shows the split. TRIANGLE reshuffles the whole cube (see its [README](examples/cube/README.md)).
- [examples/two-players](examples/two-players) — **local co-op**: a title menu picks 1P/2P, the screen splits top/bottom into each player's own third-person camera (two cat avatars - ginger on pad 1, gray on pad 2), player 2 can hot-join with Start on pad 2 and the pause menu switches player count mid-game (see its [README](examples/two-players/README.md)).
- [examples/endless-runner](examples/endless-runner) — an endless track that **never repeats**: three obstacles share a variant group so every deck chunk gets exactly one of them, lamp posts and gates roll their own odds per chunk, and a second belt streams a roadside that a **Procedural volume generated once** and the belt tiles forever. The speed ramps from 12 to 30 units/s from the flow graph, Cross freezes the world and Circle restarts it — 116 clones at a full 50 FPS (see its [README](examples/endless-runner/README.md)).
- [examples/endless-scroller](examples/endless-scroller) — an infinite tunnel from **one authored chunk**: a [Scroller object](docs/endless-scroller.md) tiles a plane floor, plane walls and a cyan arch along its axis forever and streams them past a first-person player — the level generator in a train window (see its [README](examples/endless-scroller/README.md)).
- [examples/iop-compute](examples/iop-compute) — **the PS2's other CPU shaping the world.** Sixteen pillars stand in front of the spawn and their heights are the escape counts of a row of the **Mandelbrot set**, computed on the [IOP](docs/iop-compute.md) — the R3000A that is there so a PS2 can be a PS1 — while the EE draws. The imaginary coordinate sweeps, so the skyline slides through the fractal continuously; green pillars mean the IOP solved that row, amber means the EE did, and turning the preference off leaves the identical scene moving identically with a 9.5 KB smaller ELF. The example is built to be *checkable* rather than merely pretty: it logs each row it receives, and those rows match an independent reference implementation of the same fixed-point loop column for column (see its [README](examples/iop-compute/README.md)).

Projects can be created, built and inspected headlessly:

```bash
tyrax-editor --new <name> <parentDir> [width] [depth] [empty|fpp|thirdperson] [unitsPerMeter] [--no-terrain]
tyrax-editor --build <projectDir> [--run] [--run-ps2 [ip]] [--rebuild]
tyrax-editor --resave <projectDir>        # load + save in the current format
tyrax-editor --migrate <projectDir>       # backup + apply format migrations
tyrax-editor --refresh-gen <projectDir>   # regenerate game sources (no Docker)
tyrax-editor --talk <projectDir> <name> [file.txt]  # print a conversation as text, or read it from a file (docs/conversations.md)
tyrax-editor --export-iso <projectDir>    # write the bootable <name>.iso from bin/ (docs/disc-image.md)
tyrax-editor --debug-state [dir]          # which project is being debugged, and how fresh its devkit files are
tyrax-editor --vu-check                   # run every VU1 microprogram in the host simulator
tyrax-editor --vu-replay <projectDir>     # re-run a console VU1 capture on the host and diff it
tyrax-editor --chargen <recipe.json|preset:N|random:SEED> <out.glb> [--variants N]  # a generated character (+ crowd colour variants), no GUI
tyrax-editor <projectDir|project.tyra>    # open the GUI with a project loaded
```

(`build\tyrax-editor.exe` on Windows, `build/tyrax-editor` on Linux and macOS.)

A project needing real data migrations is refused by `--build`/`--resave`/
`--refresh-gen` — run `--migrate` first, see
[docs/format-versioning.md](docs/format-versioning.md). A second family of
commands (`--dump`, `--list-nodes`, `--dump-graph`, `--apply-graph`, `--ai-graph`,
`--add-ai-support`, `--chat-prompt`) targets AI assistants working inside a
generated project: [docs/ai-tools.md](docs/ai-tools.md). The editor can also drive
its own UI (`--ui-script`) and the game's controller (`--pad`) unattended.

## How Build & Run works

The default backend installs the pinned PS2DEV distribution into a user cache,
builds the vendored OpenVCL, vclpp, bin2s and audsrv sources, then runs `make`
directly. Engine sources from `vendor/tyra` are checksum-synced into a shared
cache and rebuilt only when they or the toolchain identity change, so projects
from one editor installation share one `libtyra`. PCSX2 is launched on the ELF.

Every step is incremental, code generation included: unchanged games skip linking,
and identical checkouts share the native toolchain install. A generated file whose content
did not change is not rewritten, so a build with nothing to do finishes in seconds.
**Build > Rebuild** drops the objects and the compiled engine when
an incremental build cannot see what went wrong; *Clean* also wipes `bin\`.

The old Docker path remains under **Edit > Preferences > Build backend** as a
fallback. Its from-source image builds the same vendored tools; the inherited
image with Sony's unlicensed `vcl` remains only for compiler A/B work. See
[the native-toolchain guide](docs/native-toolchain.md) for setup, cache and
licensing, and [the toolchain research](docs/toolchain-image.md) for the measured
OpenVCL migration and the seventeen miscompiles it found.

While the build runs, a spinning **BUILDING** chip appears at the left of the
status bar, and turns into a red **BUILD FAILED** when a build did not make it.
Clicking either brings the *Output* panel forward; the top bar's Stop button (or
**Build > Cancel Build**) cancels a build in progress.

## Run on a real PS2

With a console on the LAN running the **TyraX ps2link**, **Build > Build && Run on
PS2** (`F6`) boots the game over ethernet: the ELF and every asset are served from
the project's `bin\` on this PC (no ISO, no SMB) and the console's log streams into
*Output* as `[ps2]` lines, and into a bounded, crash-safe
[`logs/` file](docs/ps2link-setup.md#the-session-log) per session. Set the IP in
`Edit > Preferences > Running games`.
**Stop on PS2** ends the session and hands the console back to ps2link;
**Power Off PS2** switches the console itself off, without leaving the desk.

The console side is always **our own** ps2link — a pinned upstream plus this repo's
patch, built in Docker by [`tools/ps2link`](tools/ps2link/README.md) and flashed to
a memory card once; it bakes in the USB keyboard/mouse stack and fixes the hangs
that made a network session need a console reset. Stock ps2link is not a supported
target. The one-time setup — hardware, flashing, `IPCONFIG.DAT`, firewall ports and
every failure message — is **[docs/ps2link-setup.md](docs/ps2link-setup.md)**.

## The engine

The engine half of TyraX lives in `vendor/tyra/engine`: a fork of the
[Tyra engine](https://github.com/h4570/tyra) (Apache-2.0, forked at `9273416`)
developed directly in this repo rather than consumed as a dependency — edit it and
the next Build & Run picks the change up, for every project built from this
checkout. Every departure from upstream is marked `Modified by TyraX` in the
sources: clipper outcodes and guard bands, static pools instead of per-call
allocations, a real WAV header parser, DualShock actuators, and the VU1/GS work the
editor's features are built on. Generated games additionally enable the precise
per-triangle clipper and correct the upstream `clipMargin`.

Before each build the editor refreshes its generated files. Files carrying a
`Generated by TyraX` marker on their first line are rewritten; **delete that line
to take ownership** of a file, and the editor stops regenerating it.
Deep-dive guides for the bigger features live in [docs/](docs) (indexed in
[docs/README.md](docs/README.md)): [animated models](docs/animated-models.md),
[object scripts](docs/object-scripts.md), [custom flow nodes](docs/custom-flow-nodes.md),
[streaming layers](docs/streaming-layers.md), [Live Link](docs/live-link.md),
[the Live Debugger](docs/live-debugger.md), [Live Logic](docs/live-logic.md),
[the Remote Pad](docs/remote-pad.md),
[the devkit's zero-cost promise](docs/devkit.md),
[booting on an unmodified PS2](docs/freedvdboot.md),
[live collaboration sessions](docs/collaboration.md),
[the terrain (and building without one)](docs/terrain.md),
[terrain painting](docs/terrain-painting.md),
[procedural generation](docs/procedural-generation.md),
[runtime procedural generation](docs/procedural-runtime.md),
[prefabs](docs/prefabs.md),
[the Drone Generator](docs/drone-generator.md),
[NavMesh + NPC AI](docs/navigation-ai.md),
[weapons & combat](docs/weapons.md),
[camera takes](docs/camera-takes.md),
[configurable buttons & keys](docs/input-bindings.md),
[text icons](docs/text-icons.md),
[the phone camera](docs/phone-camera.md),
[world scale](docs/world-scale.md),
[AI flow-graph generation](docs/ai-flow-graph.md), the
[AI-agent CLI](docs/ai-tools.md), [AI support in projects](docs/ai-support.md),
the [VS Code extension](docs/vscode-extension.md) for `.flownode`/`.screenfx`
files, and the [profiling](docs/profiling.md) / [VU1 clipping](docs/vu1-clipping-plan.md)
/ [GS VRAM residency](docs/gs-vram.md) developer notes, and the
[PC target](docs/pc-target.md) prototype (the same engine in a PC window), the
[Xbox target](docs/xbox-target.md) proof of concept (the same engine on an original Xbox, via nxdk) the [PS3 target](docs/ps3-target.md) experiment and the early [Xbox 360 target](docs/xbox360-target.md). Per-feature example projects are listed above; the developer
architecture guides live under [.claude/skills/](.claude/skills).

## Structure

- `vendor/tyra/engine` — the engine: the PS2 runtime every generated game links
  against (versioned in this repo, Apache-2.0).
- `vendor/tyra/pc` — the [PC target](docs/pc-target.md) prototype: the
  hardware layer that runs the same engine in a PC window, and the
  Vulkan path with the modern look. `vendor/cgltf`, `vendor/ffx-fsr1`: headers it uses.
- `vendor/tyra/xbox` — the [Xbox target](docs/xbox-target.md) proof of concept:
  the original-Xbox layer (nxdk, pbGL) on top of the PC one; `tools/xbox/setup.sh`
  fetches its toolchain.
- `vendor/tyra/ps3` — the [PS3 target](docs/ps3-target.md) experiment: the
  PlayStation 3 layer (PSL1GHT) on top of the PC one; `tools/ps3/setup.sh`
  builds its toolchain.
- `vendor/tyra/xbox360` — the early [Xbox 360 target](docs/xbox360-target.md):
  the Xbox 360 layer (xsdk) on top of the PC one;
  `tools/xbox360/setup.sh` builds its toolchain.
- `src/` — editor code: the UI shell (`app`) with the big panels in sibling TUs
  (`props_ui`, `flowgraph_ui`, `hud_ui`, `cutscene_ui`, `mateditor_ui`,
  `devkit_ui`, `chat_ui`), `assetbrowser`, `viewport` (GL preview),
  `project`+`templates` (the project generator), `runner` (Docker/PCSX2),
  `platform` (the single OS abstraction), and `vuir`/`vuasm`/`vusim`/`vugen`
  (the [VU framework](docs/vu-framework.md)); `runner` uses the native backend by
  default and preserves Docker as a fallback.
- `docs/` — the user guides, and the **AI Assistant's knowledge base**: every page
  is embedded into the exe at build time, so a page written for a human teaches
  the assistant too.
- `ai-support/` — the assistant guides installed into generated projects.
- `examples/` — the example projects listed above.
- `vendor/openvcl`, `vendor/vclpp` — reviewed, licensed host-tool forks compiled
  by both native and from-source Docker builds. Other editor dependencies are
  fetched at pinned commits from `deps.ps1` / `deps.sh`.
- `tools/` — the PS2 network-deploy tools (`ps2client`, the
  [TyraX ps2link](tools/ps2link/README.md)) and the
  [VS Code extension](docs/vscode-extension.md).
- Developer architecture guides live under [.claude/skills/](.claude/skills).

## How TyraX started

In the words of its author, doctorspider42:

> I've always loved the PlayStation 2. My impossible dream was to make a game for
> it one day. Even with such amazing tools like PS2SDK and Tyra, it was still a
> little too much. Then one day came the AI. While tinkering with it, I thought:
> "What if it could help me create a bona fide PS2 engine with a real editor? And
> I mean real, like Unity or CryEngine?". It started as a joke... but here we are.
>
> **Whaaaat, it is all AI slop?**
>
> Well, if you really have to call it that... but know it will break my heart.
> I've spent countless hours working on this project. Debugging, testing,
> designing, thinking, and asking the right questions. It would never be possible
> for me to create it without the AI. Please give it a chance :)

## Support the original

Much of what Omni can do on the PlayStation 2 is doctorspider42's work. If it is
useful to you, [github.com/sponsors/doctorspider42](https://github.com/sponsors/doctorspider42)
helps keep the PS2 hardware, devkits and test consoles running.

## Credits

This project stands on the shoulders of the PS2 homebrew community:

- **[Tyra engine](https://github.com/h4570/tyra)** by Sandro Sobczyński (h4570)
  and contributors (Apache-2.0) — forked in-tree, and the source of the
  `h4570/tyra` Docker toolchain image. License text:
  [`vendor/tyra/LICENSE`](vendor/tyra/LICENSE).
- **[ps2client](https://github.com/ps2dev/ps2client)**,
  **[ps2link](https://github.com/ps2dev/ps2link)** and
  **[PS2SDK](https://github.com/ps2dev/ps2sdk)** by the
  [ps2dev project](https://ps2dev.github.io/) — the network link behind "Run on
  PS2" and the SDK every generated game links against
- **[OpenVCL](https://github.com/ps2dev/openvcl)** and
  **[vclpp](https://github.com/glampert/vclpp)** — the in-tree, source-built VU
  assembler and preprocessor behind the default native build
- Editor dependencies: 
  [Dear ImGui](https://github.com/ocornut/imgui),
  [GLFW](https://www.glfw.org/),
  [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo),
  [imnodes](https://github.com/Nelarius/imnodes),
  [stb](https://github.com/nothings/stb),
  [ufbx](https://github.com/ufbx/ufbx),
  [miniaudio](https://github.com/mackron/miniaudio).
- [Lua](https://www.lua.org/) — runs the plugins of PC games
  and contributors — Apache License 2.0. `vendor/tyra/engine` is an in-tree
  fork; every departure from upstream is marked `Modified by TyraX` in
  the sources. The `h4570/tyra` Docker image provides the PS2 toolchain.
  The license text ships as [`vendor/tyra/LICENSE`](vendor/tyra/LICENSE),
  recovered from upstream history — upstream's own copy was deleted by accident
  in 2022 and never restored (see [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md)).
- **[FreeDVDBoot](https://github.com/CTurt/FreeDVDBoot)** by CTurt — the DVD
  Player exploit that lets an unmodified console boot a disc you burned, and the
  [writeup](https://cturt.github.io/freedvdboot.html) explaining it. Nothing of
  it is redistributed here: the repository carries **no license**, so its files
  are all-rights-reserved and `Export FreeDVDBoot ISO` reads a copy **you**
  download instead ([docs/freedvdboot.md](docs/freedvdboot.md)).
- **[ps2client](https://github.com/ps2dev/ps2client)** and
  **[ps2link](https://github.com/ps2dev/ps2link)** by the
  [ps2dev project](https://ps2dev.github.io/) contributors — the network link
  that "Run on PS2" is built on. `tools/ps2client/bin/ps2client.exe` is their
  work built from source with one local patch
  ([`tools/ps2client/nodelay.patch`](tools/ps2client/nodelay.patch),
  `TCP_NODELAY` on the request socket); upstream declares no explicit license
  file, so it is redistributed here in the spirit of the ps2dev homebrew SDK
  with full credit to its authors. The Linux `ps2client` binary is downloaded
  unmodified from an upstream release by `setup.sh` / `setup.ps1`; ps2link is
  not redistributed at all — [`tools/ps2link`](tools/ps2link/README.md) holds
  only a patch, and its build clones ps2link from upstream itself.
- **[PS2SDK](https://github.com/ps2dev/ps2sdk)** (ps2dev) — the SDK every
  generated game links against; the custom `audsrv` build in
  `vendor/tyra/audsrv-pan` derives from its audsrv module.
- Editor dependencies fetched at a pinned commit by `setup.ps1` / `setup.sh`:
  [Dear ImGui](https://github.com/ocornut/imgui)
  (MIT), [GLFW](https://www.glfw.org/) (zlib/libpng),
  [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo) (MIT),
  [imnodes](https://github.com/Nelarius/imnodes) (MIT),
  [stb](https://github.com/nothings/stb) (public domain / MIT),
  [ufbx](https://github.com/ufbx/ufbx) (public domain / MIT),
  [miniaudio](https://github.com/mackron/miniaudio) (public domain / MIT-0).
  [Lua](https://www.lua.org/) (MIT) is fetched the same way, for the plugins
  of PC games.
  Full license texts for all of them — required when a **binary** editor is
  distributed, since there is no `vendor/` to look in then — are in
  [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md).
- **[PCSX2](https://pcsx2.net/)** — the emulator behind every `F5`.
- **[MakeHuman](http://www.makehumancommunity.org/)** — the Character
  Generator's bodies, targets, skins, clothes and hair are built from the
  MakeHuman community's CC0 data and asset packs (data only; the AGPL program is
  not used). Thanks to Data Collection AB, Joel Palmius, Jonas Hauquier, Manuel
  Bastioni and every asset author who chose CC0.
- **[Quaternius](https://quaternius.com)** — the Universal Animation Library
  (CC0) is every generated character's motion.
- **[Tyra Discord](https://discord.gg/PpTAkQh6u)** — the amazing project community.
- **[Tyra Discord](https://discord.gg/2vgMERQPtz)** — the amazing project community.

Every notice, full license text and exact redistribution term — plus the
file-by-file policy for third-party assets — is in
[THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md).

## License

TyraX — the editor and the engine fork alike — is licensed under the
**Apache License 2.0** ([LICENSE](LICENSE), [NOTICE](NOTICE)): upstream Tyra is
already Apache-2.0, so matching it keeps the whole tree under one set of terms.

**Games you generate are not covered by that.** You can release a game made with
TyraX commercially, with closed source: TyraX writes a project's C++ from templates
in this repository, and [LICENSE-EXCEPTION.md](LICENSE-EXCEPTION.md) grants that
generated output to you with **no conditions at all** — no attribution, no license
text, no notice, no source disclosure.

The one thing an exception cannot waive, because the rights are not TyraX's to
waive: a generated game links the **Tyra engine** (Apache-2.0) and **PS2SDK**
(Academic Free License v2.0). Neither is copyleft — neither obliges you to publish
source, restricts commercial use, or reaches your own game logic, art, audio or
levels. Both ask only that the credit travels with the binary, and that is handled
for you: every project TyraX creates gets a **`THIRD-PARTY-NOTICES.txt`** at its
root, pre-filled with exactly those notices. Ship it beside the ELF, in the package
or as an in-game credits screen and you are compliant. It is written once and never
regenerated, so your own credits added to it survive every build.

---

<p align="center">
  <b>Omni, a Rune Paw Games engine.</b><br>
  <sub>Based on TyraX by doctorspider42 and Tyra by h4570.</sub>
</p>
