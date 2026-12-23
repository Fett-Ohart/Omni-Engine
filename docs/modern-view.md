# Classic or Modern, and the modern look in the editor

Every project uses one of two engines, Classic or Modern, and the modern look
belongs to the second.

- **Classic** is the engine as it always was: PS2, Xbox and PC, with the same
  picture on all three. Every existing project is Classic and nothing about it
  changes.
- **Modern** adds a second way of drawing, for PC games on Vulkan. The scenes,
  the tools and the PS2 and Xbox builds stay the same.

Choose in the *New Project* window or under *Project > Preferences > Picture >
Engine*, at any time. The choice is one line in `modern-look.txt` in the project
folder (`engine 1`); no such file means Classic, so an older editor still opens
the project.

*Screen effects on PC*, the row under it, is for Classic projects: whether the PC
game draws the scenes' bloom, grading and other full-screen effects
([pc-target.md](pc-target.md#post-effects)). Off unless chosen; the same file
keeps it (`pceffects 1`).

The code both of them depend on, and how to check a change to it:
[What Classic and Modern share](classic-modern-shared-code.md).

What Modern does not do yet: *Build* still makes the PS2-style game. A PC game
with the modern look is written in C++ against `src/pc_modern.hpp`
([the Vulkan build](pc-target.md#the-vulkan-build)).

## The modern look in the viewport

The viewport can show the open scene the way the Vulkan PC build's modern path
draws it ([the Vulkan build](pc-target.md)): sun shadows, grass, water, lamps at
night. Everything else in the editor works on it as before: gizmos, the terrain
brushes, dropping models in, undo.

In a Modern project, pick **Modern** beside *Editor* and *As PS2* at the bottom right of the
viewport, or *View > Modern look*. The choice, the hour, the height of the water
and the amount of grass are kept in `modern-look.txt` in the project folder.
**Walk around here** opens a second window with a character in the same scene;
edits keep arriving while you walk.
The scene's logic blocks do not run there, unless the viewer was built with a
player for them (a `rpg_logic` target from `TYRA_PC_APP`,
[pc-target.md](pc-target.md#the-vulkan-build)).

Linux only. It changes nothing in the project or in what the build makes for a
console: it only reads the scene.

## Building it

The picture is drawn by a second program, `tyra-pc-modernview`, which must lie
beside `tyrax-editor` (or be named by `TYRAX_MODERN_VIEWER`). Without it the
button is not offered. The released packages do not carry it yet, so build it:

```
cmake -S vendor/tyra/pc -B build-pc -G Ninja -DTYRA_PC_VULKAN=ON
ninja -C build-pc tyra-pc-modernview tyra-pc-makepieces
cp build-pc/tyra-pc-modernview build/
```

The walking character is a pair of rigged files beside the viewer,
`hero_walk.glb` and `hero_idle.glb`, or one `hero.glb` with all its moves; a plain figure stands in without them.

## A village to start from

```
build-pc/tyra-pc-makepieces pieces/          # 13 models: houses, trees, bridge...
build/tyrax-editor --new-village MyVillage ~/TyraProjects pieces/
```

makes a 256 m valley with a river and a village, ready to edit.

## What it reads

| In the scene | In the modern look |
|---|---|
| Terrain heights | The land, in 64-cell tiles; a brush stroke remakes only the tiles it touched |
| Painted layers | By the layer's or material's **name**: grass / meadow / moss is grass, rock / stone / cliff / gravel is rock, anything else is bare earth. The layer's own texture is not used |
| Box, sphere, cylinder, cone, plane, decal, save point | The same shape, with its material's colour and texture |
| `.obj` models | Their materials' colours and textures; a strong `Ke` glows |
| `.glb` models | Standing still, in the first moment of their first animation |
| Point lights | Lamps, lit once the light goes |
| Ground below the water height | Under water |

Not shown yet: roads, vehicles, particles, scatter volumes, cloth, mirrors,
portals, fog and ambience presets. Things with no shape of their own (start
points, lights, cameras) get a labelled dot, so they can still be found.

An `.obj` with a `.modern` file of the same name beside it is drawn from that
file instead: leaves that sway, windows that glow, simpler shapes for the
distance, boxes to bump into. `tyra-pc-makepieces` writes both. The `.obj` is
what the editor's own view and a console build use.

## How it works

`src/modernview.cpp` makes a folder in memory (`/dev/shm/tyrax-modern-<pid>`)
and starts the viewer on it. The scene goes out as files, written only when they
change and renamed into place; a mapped file, `control`, holds the camera, a
number for the picture wanted, and two pictures. The viewer
(`vendor/tyra/pc/samples/modernview`) draws nothing until a new picture is
wanted, with its window hidden (`TYRA_PC_HIDDEN=1`), and copies it back. So the
picture trails the gizmos by a frame or two, and nothing is drawn while the
editor is in the background and a walk is on. `modern_link.hpp` is the whole
agreement between the two and both must be built from the same version of it.

The viewer's words are in `viewer.log` in that folder. `MODERNVIEW_ORBIT=
x,y,z,lookx,looky,lookz` with `TYRA_PC_SCREENSHOT` takes a picture of a folder
that is still there.

Between pictures the viewer waits for the editor, for hours if need be, so the
PC build's watchdog (`TYRA_PC_PATIENCE`) is off in it; the walking window keeps
it.

## Many people at once

`M::Crowd::add` (`pc_modern_crowd.hpp`) moves many bodies of one skeleton through
two mixed moves and gives their joints to the next picture. On PS3 the SPUs work
them out ([ps3-target.md](ps3-target.md#the-spus)).
