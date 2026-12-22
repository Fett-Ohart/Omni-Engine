# What Classic and Modern share

Classic and Modern ([the engine choice](modern-view.md)) are two ways of drawing on top of one engine, and this page lists the code both depend on, so that work for one does not break the other.

Checked on commit `dbaeab2f` (2.23.0), against `1ef38c31` (2.22.1) before it. The Xbox and PC builds were checked again on `07afcdab` (2.24.0) with the 2.24.1 sound fix.

## The wall today

| Part | Used by | A change here can break |
|---|---|---|
| `vendor/tyra/engine/` | PS2, Xbox, PC Classic, PC Modern | Everything. All 207 PS2 engine objects are identical before and after the Classic/Modern change |
| `src/game_templates.inc`, `src/templates.cpp` | The source of every generated game, on every system | Every Classic game at its next build |
| `src/texbake.cpp`, `src/glbparser.cpp`, `src/modelimport.*`, `.tmdl` / `.tskl` writers | Every project's assets, and so the PS2 disc | Texture sizes and model formats on PS2 |
| `src/project.cpp`, `src/version.hpp` (format number) | Every project file | Opening a Classic project |
| `vendor/tyra/engine/inc/platform/pc.hpp` | PC (both backends) and Xbox | A new or changed hook needs a body in `pc_platform.cpp`, `pc_platform_vk.cpp` **and** `xbox_platform.cpp` |
| `vendor/tyra/pc/src/`: `pc_audio`, `pc_kernel`, `pc_memcard`, `pc_hw_shadow`, `ps2sdk_stubs`, `vu0_raytracer_pc`, `disc_map_pc` | PC Classic, PC Modern and Xbox | Sound, threads, saves on PC and Xbox |
| `vendor/tyra/pc/src/`: `pc_pad`, `pc_soak`, `pc_internal.hpp`, and `vendor/tyra/pc/shim/` | PC Classic and PC Modern (the shim: Xbox too) | Controls and soak runs on PC |
| `vendor/tyra/pc/CMakeLists.txt` | PC Classic and PC Modern | Which files each build gets |
| `pc_platform.cpp` (OpenGL) | PC Classic only | - |
| `*_vk.cpp`, `pc_modern*.hpp`, `pc_paint.hpp`, `pc_style.hpp`, `shaders/`, `samples/modernview`, `samples/wander` | PC Modern only | - |

## Rules that keep it standing

1. **Name Modern-only source files `*_vk.cpp`.** The PC and Xbox builds collect
   `vendor/tyra/pc/src/*.cpp` and leave Modern out by that ending
   (`pc_platform_vk` and `pc_modern_vk` by full name in the PC build). A new
   Modern file needs a look at both filters, or it lands in Classic and on Xbox.
2. **Bigger limits belong behind the wall.** The raises proposed in
   [Modern assets on the PC target](pc-modern-assets.md) for `Texture`,
   `texbake` and `glbparser` touch shared files. Prefer a second set of files
   (as the Xbox does with `xbox-res/`) over a bigger shared limit.
3. **`TYRA_PC` is also defined on Xbox.** PC-only code in the engine folder
   needs `defined(TYRA_PC) && !defined(TYRA_XBOX)`.
4. **A change to a shared row is checked on all three Classic builds**, not only
   on the system it was made for.

## The check

1. Build one Classic project with the editor from before and after, and compare
   `src/`, `inc/` and `bin/` of the two copies. For a Modern-only change only the
   `.elf` may differ (it carries paths).
2. Compare the PS2 engine objects with `objdump -d`, one by one. For a
   Modern-only change none may differ.
3. Build the same project for PC with OpenGL and for Xbox, boot both, and
   compare a screenshot of the same frame.

Boot the Xbox build, do not stop at compiling it. The 2.23.0 change passed steps
1 and 2 in full, and its PC picture was the same (mean difference 0.05 of 255).
Its Xbox build compiled but stayed on a black screen: a fix for PC sound in the
shared `pc_audio.cpp` started the sound device on a second thread, which the
Xbox did not survive. 2.24.1 keeps that thread for PC only.
