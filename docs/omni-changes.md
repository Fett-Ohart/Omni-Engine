# Omni Engine: changes from TyraX

Omni Engine (TyraX Omni until 2.24.0) is an independent, multi-platform adaptation of
[TyraX](https://github.com/doctorspider42/tyraX) (Apache License 2.0, by
doctorspider42), which builds on the [Tyra](https://github.com/h4570/tyra)
engine by h4570 and contributors. It is not affiliated with or endorsed by
their authors. All credit for TyraX and Tyra stays with them; see `NOTICE` and
`LICENSE`.

Base: upstream TyraX `main` at `56498049f`. Each entry below is one merged pull
request in [Fett-Ohart/Omni-Engine](https://github.com/Fett-Ohart/Omni-Engine/pulls?q=is%3Amerged).
Changed engine files carry a "Modified by TyraX" note in their headers. Fixes
that only touch the PS2 side are offered back upstream.

| PR | Change | Kind |
|----|--------|------|
| 1 | Upstream main plus upstream PRs #320 #283 #274 #189 #317 #153 #193 #249, ESR export (from #133), non-fatal SBV patch failure | Upstream picks |
| 2 | Cloth and wind (port of upstream #272) | Upstream port |
| 3 | Foot IK on uneven ground (port of upstream #215) | Upstream port |
| 4 | Weapons, melee and combat (port of upstream #150) | Upstream port |
| 5 | Set Portal Target flow node (rewirable doorways) | PS2 feature |
| 6 | World detail dial: whole-world texture resolution at runtime | PS2 feature |
| 7 | Smooth model normals, triangle strips, less RAM for dense static models | PS2 performance |
| 8 | Brings 4 to 7 into main | Merge |
| 9 | Model trim and seam-aware LOD tiers (meshoptimizer) | PS2 performance |
| 10 | Strips also try meshoptimizer's stripifier, keep the shorter one | PS2 performance |
| 11 | Several live lights adding up on one surface | PS2 feature |
| 12 | Streaming layers without long frame freezes | PS2 performance |
| 13 | Cheaper first build of static models | PS2 performance |
| 14 | PC target prototype (OpenGL 3.3 + GLFW) | PC target |
| 15 | Feed-only objects, seen only in mirrors and camera feeds | PS2 feature |
| 16 | Editor-made games run natively on PC | PC target |
| 17 | Original Xbox target proof of concept (nxdk) | Xbox target |
| 18 | PC lights, fog and shadows; PC/PS2 side-by-side check; fix for `StaticPipeline::render(mesh)` drawing nothing on PS2 | PC target + PS2 fix |
| 19 | The fork is named TyraX Omni: README note, NOTICE addendum, this list | Docs |
| 20 | Soak runs on PC: `TYRAX_SOAK`, `soak.log`, crash and hang reports, PS2-equivalent memory figure | PC target |
| 21 | Room packs: a streaming layer loads from disc in one background sweep (`packs/s<scene>_l<layer>.pak`, `FileUtils::discPackOpen/Poll/Release`) instead of one seek per file | PS2 performance |
| 22 | Stamped draws get their extra light passes (a stamped bag only ever got its one light slot; the lamp post stayed dark on PS2) | PS2 fix |
| 23 | Room packs store their PNGs uncompressed (zlib level 0), so the console copies instead of inflating | PS2 performance |
| 24 | Room packs carry baked textures (TTEX, the loader's own layout): no libpng work on the console | PS2 performance |
| 25 | Xbox boots in xemu and draws the hello scene; nxdk/pbGL traps fixed and documented | Xbox target |
| 26 | Front page: TyraX Omni engine logo banner, three-systems picture, status per system | Docs |
| 27 | Camera feeds / hand mirrors on PC and Xbox (render-target hooks), Xbox controllers through the XID driver (pressure, rumble), 128 MB XBE flag | PC + Xbox targets |
| 28 | Optional hard-drive install (`platform/install.hpp`, docs/hdd-install.md): Xbox copies the disc to `E:` and reads from it once complete | Xbox target |
| 29 | Xbox draws as NV2A inline arrays in a 4 MB push buffer that rewinds when full (the 512 KB default overflowed past ~7,700 vertices); fps log line | Xbox target |
| 30 | Roads, traffic, weather (rain, wet roads, puddles), lit street lamps, breakable street furniture, road streaming and shared model geometry: upstream PR #285 merged in (project format 147; its road formats renumbered 133-147). Also: rain and other billboard sprites draw on PC and Xbox, and a rare PC crash on exit is fixed | Upstream port + PC target |
| 31 | PS2 half of the optional hard-drive install, opt-in (`TYRA_PS2_HDD_INSTALL`): copies a disc boot to the hard disk's `__common` and reads from it; room packs skipped once installed; default build unchanged | PS2 (opt-in) |
| 32 | Skin overlays on animated objects: grime, damage and running-water passes (`ObjectRef::setSkinOverlay` and friends), zero cost when unused | PS2 feature |
| 33 | PC: projective S/T/Q texture coordinates and projected-shadow slots as render targets; parity picture is now examples/lighting | PC target |
| 34 | Wet surfaces on any material (`# tyra-wet`, Material Editor switch): darker and shinier with the weather's wetness; Set Weather *Wet* (soaked, no rain) | Editor + generated game |
| 35 | Ground cover: grass that grows by itself on painted terrain, with wind, push-away and cheap far cells - upstream's unmerged `dynamic-vegetation` branch merged in (project format 148, upstream's v130; version 2.18.0). PC and Xbox draw it too, and now run the GS alpha test, so clear cutout texels no longer hide what is behind them | Upstream port + PC/Xbox targets |
| 36 | Skin overlays draw only the covered triangles; water streaks scroll by rotating their palette (shower pass 31 to 1.6 ms) | PS2 performance |
| 37 | Xbox: real `strtod`/`strtof`, `printf` floats (PDCLib patch in `setup.sh`), and the recorded 3D drawn before sprites and the swap; the roads example now boots and draws on Xbox | Xbox target |
| 38 | glb import reads the UV set named by the material's `baseColorTexture.texCoord` (it always read `TEXCOORD_0`) | Editor fix |
| 40 | Front page refresh: per-system status table, "What Omni adds" list, Xbox picture now the roads example, example and guide counts updated | Docs |
| 41 | Xbox: lit bags are transformed and lit by an NV2A vertex program (`xbox_lit.vp`, built by nxdk's `vp20compiler`); every draw is one push-buffer span. `TYRA_XBOX_CPU_LIGHTING` keeps the CPU path | Xbox target |
| 42 | Engine text names no game: docs, code comments and generated example sources say "TyraX Omni" or a neutral example instead of the game the fork was first built for | Docs |
| 44 | Xbox: skinned characters are skinned on the GPU (`xbox_skin.vp`; `SkelInstance::skinParts` hands each part to `Platform::XboxSkin` under `TYRA_XBOX`, up to 48 joints a part); normals go to world through the bag's light matrix | Xbox target |
| 46 | PC: `TYRA_PC_FULLSCREEN=1` (full screen at the monitor's resolution), `TYRA_PC_TITLE` (window title) and Esc quits, for shipping a game folder with a launch script | PC target |
| 47 | Animated boot splashes: a splash can play a `.tflip` flipbook (PNG frames baked to one palette + delta runs) with a sound on its first frame, fade from / to black, and be skipped with START / X; the loading screen and first scene fade back in after the last one. Format v149. PC / Xbox drop a freed texture's GPU copy (`Platform::Pc::forgetTexture`); no PS2 engine machine-code change | Editor + runtime feature |
| 48 | Emitter `stretch`: particle billboards taller than wide (height = size x stretch) for drops and streaks; scales the per-emitter `billboardBag->up` | Engine, codegen, editor |
| 49 | Xbox: 3D textures are DXT1/DXT5 with full mip chains and trilinear filtering (encoded at load, `xbox_dxt.cpp`), about a third of the memory; `forgetTexture` frees them after the swap. `TYRA_XBOX_RGBA_TEXTURES` keeps the old path | Xbox target |
| 50 | Xbox: video mode from the dashboard settings: 720p (1280x720) where allowed, else 640x480 (480p where allowed), and 16:9 anamorphic widescreen; `TYRA_XBOX_NO_720P` keeps 640x480 | Xbox target |
| 51 | Xbox: 4x anti-aliasing at 640x480 (multisampled surface averaged into the back buffer at the swap); `TYRA_XBOX_AA` = 4, 2 or 0; `setup.sh` adds a surface switch to nxdk's pbkit | Xbox target |
| 52 | PS2: animated characters are skinned on VU1 (`stapip_skin_decode_vu1.vclpp` runs before the draw program; the EE only evaluates the palette; `StaPipSkinBag`, `SkelInstance::vu1Arrays/ensurePalette/vu1Bounds`); objects with skin overlays or RT mirror proxies keep the EE path. 52-bone hero 22.4 -> 12.4 ms in PCSX2 | PS2 performance (intended PS2 machine-code change) |
| 53 | Xbox: sharper textures: a project's `xbox-res/` folder is copied over `bin/` on the Xbox disc only, and a 3D texture `x.png` with an `x.hd.png` twin there (up to 2048x2048) is drawn from the twin | Xbox target |
| 54 | Xbox: GS fog (NV2A linear fog on clip w, set per draw with the final combiner) and dynamic spot / point lights on unlit bags, as the PC adds them | Xbox target |
| 55 | Xbox: bump mapping: a 3D texture's `xbox-res/<path>.nrm.png` twin is lit per pixel by the strongest spot/point light (register combiners, CPU tangent frames, flat texels match the PS2); `tools/xbox/normal_from_color.py` makes twins | Xbox target |
| 56 | PS2: skin overlays (grime, damage, water) drawn through the VU1 skin step; skinned parts over 12k corners split into baked sub-bags; a separate baked-stream allowance for skinned bags (`TYRA_STAPIP_BAKED_SKIN_BUDGET_QW`); `StaPipCore::dropBaked`, `SkelInstance::releaseOutputs`. Hero with grime + damage 25-29 -> ~10 ms in PCSX2 | PS2 performance (intended PS2 machine-code change) |
| 57 | Xbox: live reflections (`@sky` materials) read a cube map of the room, one 128 px face redrawn a frame; on a shiny floor the probe stands at the camera's mirror image (exact floor reflections); `TYRA_XBOX_PROBE` | Xbox target |
| 58 | Xbox: shadow volumes on the stencil buffer (the engine's alpha mask: convex and counted volumes, `dateLit` light passes gated by bit 7), as the PC; pbGL's missing `STENCIL_FUNC_REF` pushed raw; `TYRA_XBOX_MASK_DEBUG` | Xbox target |
| 59 | Xbox: projected light pools: S/T/Q texture coordinates divided per pixel (NV2A projective 2D stage, S T 0 Q); GS blend FIX over 128 kept (constant clamped to 1.0, the rest in the colour) | Xbox target |
| 60 | Xbox: the spot light (torch) casts shadows through a 256x256 hardware shadow map read by its beam passes (NV2A depth compare) | Xbox target |
| 61 | Xbox: bloom and colour grading as NV2A blits through a new `Platform::Pc::postFx` hook (no-op on PC; PS2 untouched) | Xbox target, PC seam |
| 62 | PS2 bloom: the soften rounds' taps are centred (sprites shifted +o/2 through `blit`'s new `shift16`), so halos no longer drift up-left of their lights | Engine (PS2 post fx; intended PS2 machine-code change) |
| 63 | Heat haze: `RendererCorePostFx::setHeatHaze` + 8 world-space sources, `PassHeatHaze` (generated games apply it before the HUD); drawn on Xbox (wobbling copy of each source's box), stored only on PS2 and PC | Engine API, Xbox target, codegen |
| 64 | Heat haze on PS2: each source's screen circle copied tile by tile into the 1/8-res work buffer and drawn back in 4-row strips with a rising sideways sine wobble (bilinear, 7/8 blend), clipped to the circle; 96-blit budget a frame; `RendererCore::applyPostFx` hands the frame's view-projection over (`setHeatHazeView`, none on splash or portal views); post-fx packet 768 -> 2048 qwords | Engine (PS2 post fx; intended PS2 machine-code change) |
| 65 | Release workflow green again: the Intel macOS job no longer uses Homebrew (no Intel bottles since Sept 2026, so `brew install ccache` compiled for 6 hours and blocked the serialised release queue); Ninja from PyPI there, no ccache; macOS jobs time out at 90 min. VS Code extension tests back-date the build so a same-millisecond edit cannot tie (the "edited after the build" flake) | CI, tests (no engine change) |
| 66 | `tools/xbox/xemu/`: the headless xemu run, log, profiling and EEPROM scripts the Xbox work was checked with | Xbox tools |
| 67 | Guide: modern, high-poly assets on the PC target ([pc-modern-assets.md](pc-modern-assets.md)) - the current limits, where they live, measured costs and the order to lift them in | Docs (no engine change) |
| 68 | The TyraX logo at power-on is the animated TyraX Omni logo with its sound (replaces Tyra's still banner): `resources/boot-logo/` linked in by `src/boot_logo.cpp`, written to `res/` and played as the first boot splash; an animated studio splash example in `resources/boot-logo/studio-example/`. 2.22.0 | Editor, codegen (no engine change) |
| 69 | Release workflow: the macOS jobs are `continue-on-error`, so a GitHub runner shortage on macOS arm64 ("job was not acquired") no longer turns the run red; `docs/updates.md` gains "When a release run is red" with every cause seen so far and its fix | CI, docs (no engine change) |
| 70 | Classic or Modern, an engine choice per project (Classic for every existing one): the Vulkan 1.3 backend and the modern draw path of the PC target (`TYRA_PC_VULKAN`, off by default), the modern look in the editor's viewport, the editor's own name and icon, and a fix for the PC build freezing when sound starts. 2.23.0 | PC target, editor (no engine change) |
| 71 | Release workflow: a push no longer builds for macOS (the variable `MACOS_BUILDS` or a run by hand does), so GitHub's Mac shortage stops sending "run failed" e-mails. Modern path: no outline on what is seen through water, `keepEscape()` | CI, PC target (no engine change) |
| 72 | The editor's own look: visible name Omni, the Rune Paw (default), Storybook and Ember themes, Lexend as the interface font, the opening at start, centred workspace tabs, a Plugins tab, and updates, release notes and issue links pointing at this repository; a README that starts with Omni | Editor, docs (no engine change) |
| 73 | The Xbox build starts again: since #70 `audsrv_init` opened the sound device on a second thread, and the console stayed on a black screen; Xbox opens it directly as before. `tools/xbox/setup.sh` builds nxdk's `vp20compiler`, without which a fresh Xbox build stopped at configure. Docs: the code Classic and Modern share and how to check it ([classic-modern-shared-code.md](classic-modern-shared-code.md)). 2.24.1 | Xbox target, docs (no engine change) |
| 74 | The name Omni Engine: the renamed repository in the README, guides, installers and the update check | Editor, docs (no engine change) |
| 75 | Plugins for PC games: `vendor/tyra/pc/plugins` loads folders with a `plugin.json` and a Lua script (`TYRA_PC_PLUGINS`, on by default, does nothing without a `plugins` folder); four ready-made ones in `examples/plugin-lab`; one hook at the end of a picture, `Pc::overlay()`. 2.25.0 | PC target (no PS2 or Xbox change) |
| 77 | Plugins of PC games bring their own `.glb` models (bones and moving parts, on the CPU), pictures and WAV sounds and music (`model.cpp`, `Props` in `game_link.cpp`); `Pc::overlay().scene` draws them between the game's 3D and its 2D in both PC renderers; a fifth ready-made plugin, Treasures. 2.26.0 | PC target (no PS2 or Xbox change) |
| 78 | Skin overlays when memory is nearly full: smaller grime and damage arrays, a wash on the VU1 skin step, and the baked stream trims instead of clearing itself (grime and injuries 39 to 17 ms, wash 72 to 22 ms in the shower test) | PS2 speed-up (engine machine code changes in the baked stream) |
| 79 | The front page shows Omni moving: a village in the Modern look, day turning to night, house insides, Motor District and Aster, with a short list of reasons to use it | Docs (no engine change) |
| 81 | The front page: a new village walk, and a courtyard of detailed models with frame rates measured on an RX 6800 at 4K | Docs (no engine change) |
| 82 | The front page clips saved again without blocky leftovers | Docs (no engine change) |
| 83 | Conversations: *Tools > Conversations* (parts, answers, conditions on saved values and World Facts, voice recordings, Try it), a *Conversation* choice in Properties, three flow nodes, `--talk`, and `examples/conversations`. The player is generated game code, only in projects that have one, so it runs on PS2, Xbox and PC. 2.27.0 | Editor, codegen (no engine change) |
| 85 | Modern path, all off or unchanged by default: Sharp Enough built in (the 3D's size follows the graphics card's own time; heads-ups with `brace` and `release`), any frame rate and adaptive sync with `Pc::frameRate()`, far shadows by turns, a pipeline for each material, soft particles (`Material::Haze`), reflections (`Material::Mirror`, water, `Scene::mirrors`), the time of year (`Scene::spring`, `autumn`, `bare`, `snow`, `roofs`), low fog, wet ground and wind (`Scene::mist`, `wet`, `wind`), colour moods, background blur and lens flare. 2.28.0 | PC target (no PS2 or Xbox change) |
| 86 | Modern path: doorways. A `Material::Mirror` with `Draw::through` shows the place `Draw::leads` takes the eye to (`src/pc_modern_mirror.hpp`); `depthClamp` is switched on where there is one, so that it holds right before the eye | PC target |
| 86 | Modern path: rings, wakes and gusts on the water. `Scene::stirs`, `src/pc_modern_ripples.hpp`; one more buffer in the scene set | PC target |
| 87 | The front page: a detailed street in the Modern look, and Sharp Enough measured as a plugin and built in | Docs (no engine change) |
| 88 | The front page: newer pictures of the detailed street, with see-through glass | Docs (no engine change) |
| 89 | Modern path: `picture()` lays a texture flat on the screen, soft or with sharp square dots (`pc_modern_screen.hpp`, `modern_screen.frag`) | PC target |
| 90 | The PS3 target, an experiment: `vendor/tyra/ps3` (PSL1GHT), `tools/ps3`, *Build > Build for PS3* and `--build-ps3`; loaders turn numbers round on a big-endian console and bare register addresses go through `TYRA_HW_REGISTER` (both nothing elsewhere). Cars draw their wheels again: since #83 a wheel model that kept only its strip was skipped | PS3 target; fix in generated code for every platform (PS2 engine code the same but for line numbers in asserts) |
| 91 | The front page: the street by evening again, with lamps that throw shadows | Docs (no engine change) |
| 92 | Split screen on PC (OpenGL and Vulkan), Xbox and PS3: `RendererCoreSplitView` calls the platform's new `Pc::splitView`; both halves were drawn over each other. 2.29.1 | PC, Xbox and PS3 targets (PS2 machine code the same) |
| 93 | The front page: a walk down the street by evening, and its measured speed | Docs (no engine change) |
| 94 | Modern path: `Scene::sea`, a sea with rolling and breaking waves on a mesh of its own round the eye (`pc_modern_sea.hpp`, `modern_sea.glsl`), and `M::seaHeight()` for what floats on it | PC target |
| 95 | Runtime procedural volumes are drawn off the PS2 (`StaPipCore::canPackGeometry` says no there); the road streamer compiles and reads its rows on a big-endian console; the raytraced mirror's stand-in writes bytes. 2.29.2 | PC, Xbox and PS3 targets; generated road code (PS2 engine code the same but for line numbers in asserts) |
| 96 | Streamed road chunks bump the road revision class when they are built or dropped; the retained draw records kept a freed chunk's bag and big-city crashed while driving. 2.29.3 | Fix in generated code for every platform (no engine change) |
| 97 | The raytraced mirror traces its reflection off the PS2 too: `vu0_raytracer_pc.cpp` follows the VU0 kernel's rules in plain C++ instead of painting the sky. 2.29.4 | PC, Xbox and PS3 targets |
| 98 | 2.30.0, Modern path only, all off or unchanged by default unless said: shadows of lamps (`Scene::lampShadows`), see-through glass (`Material::Clear`), packed pictures (`makePacked`: BC1, BC3, BC7), `Scene::depthFirst` (what is in front first), lamps kept by blocks of 2 m where they crowd, water mirrored only where it shows, patterns looked up instead of worked out; what each view shows is chosen on several cores | PC target |
| 99 | The front page: new speeds for the detailed street, with 2.30.0 | Docs (no engine change) |
| 100 | The full-screen effects (bloom, colour grading, grain, motion blur, depth of field, god rays, heat haze) are drawn on PS3, and on PC with OpenGL for a project that turns them on (*Screen effects on PC*, off by default): one shared list, `pc_postfx.hpp`. *Build for PS3* also makes a `.pkg`. 2.30.1 | PC and PS3 targets, editor |
| 101 | Modern path: `Scene::around`, a small cube picture of what lies round the player, one side a picture, for curved shiny things, wet ground and window panes (`lookRound()` in `pc_modern_mirror.hpp`, `around()` in `modern_common.glsl`); `Draw::around` leaves a thing out of it. Off by default | PC target |
| 102 | PS3 games are drawn with two samples a pixel (`TYRA_PS3_SMOOTH_EDGES`), and a cutout texture's soft edge is drawn after its solid part, so leaves have no line of sky around them. 2.30.2 | PS3 target |
| 103 | Modern path: a river's bank is dark and wet at the water's edge, and the pale wash there no longer glows at night (`terrain()` and the water in `modern_mesh.frag`); the sea and its beach are as they were | PC target |
| 104 | Modern path: `Scene::between`, a made-up picture between every two drawn ones, off by default (`modern_between.frag`, `pc_modern_between.hpp`); `submitFrame()` in `pc_platform_vk.cpp` can show two pictures a frame (`Vk::showBefore`), and `Pc::frameRate()` then means the drawn ones | PC target |
| 105 | The front page: one PlayStation block, with PS2 and PS3 in it, and a picture for each system | Docs (no engine change) |
| 106 | Modern path: made-up pictures (`Scene::between`) know how wide outlines are at 1080 and 4K, so that they stay on what they belong to (`modern_between.frag`) | PC target |
| 107 | Modern path: every dot on a moving body's rim knows which way it went (`modern_ways` is drawn for the same corner of a dot as the depth), and made-up pictures count an outline's soft rim to what it belongs to; no more faint dots beside turning bodies at 4K | PC target |
| 108 | Docs only: how close made-up pictures come while running, measured anew (the earlier number was taken turning on the spot) | none |
| 109 | 2.31.0, Modern path only, all off unless a game asks: windows that are glass by day (`Surface::room`, `modern_window.glsl`), running water (`Material::Stream`), lakes at any height, painted skies (`Scene::heaps`, `streaks`, `rainbow`, `aurora`), bold days (`Scene::vivid`), fur (`Material::Fur`), leaves that make way (`Scene::clearView`, `Draw::aside`), dry boats (`Scene::hulls`), rings that turn back at the shore (`Scene::shore`), `Pc::shake`, `Pc::card`, a sound mixer (`pc_modern_sound.hpp`, docs/modern-sound.md). Grass is drawn before the ground is coloured (`Scene::depthFirst`). The Xbox and PS3 builds leave out `pc_rumble.cpp` and `pc_modern_*.cpp` | PC target, Xbox and PS3 build lists |
| 111 | 2.32.0: the Modern look on PS3 (experiment, RPCS3 only): `ps3_modern*`, shaders `ps3_m*`; the SPUs work out grass and joints (`ps3_spu.*`, `spu/`), C++ threads (`ps3_threads.cpp`), `tools/ps3/run-shader.py`. For PC too: `Crowd::add`, simpler shapes written to files (`TYRA_PC_SIMPLER`), and water without colours of its own is no longer taken for a fish's shade | PS3 target, PC target |
| 109 | Editor: *Tools > Story Map* (`src/story*.cpp`, `src/boxmap.cpp`); the map of *Tools > Conversations* uses the same boxes | Editor |
| 112 | 2.32.1: the first-person template hands scripts and weapons `spawnFx` and `playSound`, and weapon sounds count as used when sounds are chosen for memory (`soundResidency()`), so guns are heard and throw sparks | Editor (generated first-person games, every system) |
| 110 | Modern path: soaked and parched land (`Scene::mud`, `Scene::parched`), and mud, soot and blood joint by joint on people (`addSkin`, `Draw::dirty`); off unless a game asks | PC target |
| 114 | Modern path: `Surface::fine`, hair as thin as an animal's (`modern_hair.frag`; what it shares with `modern_mesh.frag` is in `modern_mesh.glsl` now), off unless a game asks | PC target |
| 115 | 2.33.0: what 110 and 114 brought, and: `warmUp` (shaders built during a start animation), `Scene::edges` (edge samples changed while playing), skies of another world (`Scene::other`), all in the Modern path and off unless a game asks. `sceSdGetSwitch` on PC says which voices are free (`pc_audio.cpp`), so Classic sounds without a fixed channel are heard | PC target |
| 117 | 2.34.0: the Modern path on PS3 catches up with the PC's (`ps3_modern_*.hpp`, `ps3_m_*` shaders), install to the hard drive (`ps3_install.cpp`, `platform/install.hpp`, docs/hdd-install.md), pictures packed for the chip (`tools/ps3/pack-assets.*`), large memory in pages of its own (`ps3_large.cpp`), the shader compiler's small functions checked (`tools/ps3/check-builtins.py`). For PC too: files of far shapes have other names (`pc_modern_simpler.hpp`: make them again) | PS3 target, Modern samples |
| 116 | Modern path: fine hair gathers in tufts, with banded hairs and more layers close by (`thinHair` in `modern_mesh.glsl`, `furLayers`); photographed land (`Scene::natural`, `Surface::photographed`, `modern_photo.glsl`), off unless a game asks; shadow maps blend into each other | PC target |
| 118 | Modern path: one wind with one set of gusts for hair, trees, plants and grass (`gustHigh` in `modern_common.glsl`, the same sums for the game in `pc_modern_gust.hpp`); `Draw::air` says what one body feels, its own running included (`furAt` in `modern_fur.glsl`) | PC target |
| 120 | Modern path: snow on somebody, the fourth number of the dirt per joint (`vRest.z` in `modern_mesh.vert`, the skin's part of `modern_mesh.glsl`) | PC target |
| 113 | 2.35.0: the Xbox 360 target, early (Xenia only): `vendor/tyra/xbox360` (xsdk), `tools/xbox360`, *Build > Build for Xbox 360* and `--build-xbox360`. It builds the PS3's Modern look for its own chip (`#ifdef TYRA_XBOX360`, `XBOX360` in the shaders) | Xbox 360 target (PS2 machine code the same) |
| 124 | 2.36.0: what 116, 118, 120 and 122 brought, and: `Scene::airy` (haze, mist on low land), a picture drawn smaller is read no further than its last dot (`lastOf()` in `modern_tone.frag`), and *Use from the body* on a third-person Player (`useFromBodyCode()` in `templates.cpp`; off generates the same code as before) | PC target, Editor (generated games, only when switched on) |
| 121 | 2.36.1: Xbox 360: many copies of a thing with one order, grass and joints on the other processors, no dark picture with `Scene::adjust`; also on PS3: only land that changed grows anew | Xbox 360 target |
| 127 | 2.36.2: Modern path on PS3: far trees in one go (`drawStands`, `ps3_m_stands`), room for grass rounded up to what an SPU writes, a table top is no stand-in, much let go of at once is freed at once, `TYRA_PS3_MEMORY=1`. For PC and Xbox 360 too: letters lie on the smallest page that holds them (`fontPage` in `pc_modern_screen.hpp`), same picture | PS3 target, Modern path |
| - | Modern path: the eye under water (`Scene::under`; `drowned` and `gathered` in `modern_common.glsl`, the surface from below in `modern_mesh.glsl`), off unless a game asks | PC target |
| 125 | Modern path: a veil of mist or loose snow (`Card::Wisp` in `modern_mesh.glsl`), and grass that bends over in a storm and keeps its length (`modern_grass.vert`); the PS3 skips the veil | PC target |
| 129 | 2.36.3: Modern path on PS3: `drawStands` reads far trees' places from main memory, where `stream()` puts them; before, many trees were missing or drawn as noise | PS3 target, Modern path |
| 128 | 2.36.4: Xbox 360: rings on water on another processor (`passRings`), work of a game's own there (`Spu::call`), `sqrt`, `floor`, `ceil` and `hypot` without the kit's detour (`x360_math.cpp`), `TYRA_360_ADDON`; also on PS3: `choose()` passes over far and small copies before it places them | Xbox 360 target |
| 132 | 2.36.5: PS3: `rename()` replaces a file that is there (`renameHere` in `ps3_early.c`), so saves that keep an `.old` work more than twice | PS3 target |
| 131 | 2.36.6: Modern path on Xbox 360 and PS3: lit fog no longer glows over the edges of what stands before it (`ps3_m_soften`); on Xbox 360 the half-size light and shade also follow edges (`beside()` in `ps3_m_finish`) | Xbox 360 target, PS3 target |
| 135 | 2.37.0: what 125, 133 and 134 brought, and on PC: `Scene::storm`, `gap`, `rain`, `banks`, `flash`, `under`; sun shadows beyond a doorway (`shadeDoor()`); hair layers by size on the screen, with one limit for all; `terrain()` looks up only what shows; `kLeft` knows dust, and land that is fully drawn or not at all, by themselves | PC target, PS3 target |
| 136 | 2.37.1: Modern path on Xbox 360: what shines (`Card::Sheet`, `Card::Beam`, sparks) hides a little more of what is behind it, so that light stored squeezed adds up right (`hidesMore()` in `ps3_modern.cgh`) | Xbox 360 target |
| 137 | 2.38.0: Modern path on PS3: `Scene::storm`, `gap`, `flash` (`ps3_m_storm.fcg`), rings of rain on water, sea and wet land in programs of their own that are only in use while it rains (`ps3_m_rain_*.fcg`, `ps3_modern_rain.hpp`); the six pictures of `Scene::around` reach half a soft dot past their edges; `Card::Wisp` from plain noise as on PC | PS3 and Xbox 360 targets, wander sample |
| 138 | 2.38.1: Modern path on PS3 and Xbox 360: water, sea, streams, mirrors and panes work out the way to the eye for every dot, not from the corners' distance, so they mirror as much as on PC; a river's edge is dimmer by night | PS3 and Xbox 360 targets |
| 139 | 2.38.2: Modern path on PS3 and Xbox 360: `Scene::banks`: fog in banks and what shines through it, in programs of their own that are only in use while it is asked for (`ps3_m_banks_*`, `ps3_modern_banks.hpp`) | PS3 and Xbox 360 targets |
| 141 | 2.39.0: Modern path on PS3: `SmallVertex`, a corner of a shape in 20 bytes (16-bit places counted from the shape's middle, `uBox` and `uSheet` in `ps3_modern_vertex.cgh`); large shapes, stand-ins and Xbox 360 keep the 28 bytes; `alikeCorners`: a large shape keeps corners that are the same once; an add-on may choose for mirrors too (`addonView`); `moveHome` and `betterRoom`: shapes that found the chip's memory full move over from main memory later, and emptied blocks go back to the program | PS3 and Xbox 360 targets |
| 140 | 2.39.1: Modern path on PS3 and Xbox 360: lamps light grass (`ps3_m_night_grass.vcg`, `ps3_m_banks_night_grass.vcg`), the eight lamps of a thing are the nearest to the eye, fantasy skies' shapes are placed once; Xbox 360: the Modern mixer and its speaker (`x360_modern_speaker.cpp`, `omni-360-test-sound`), ready-made far shapes from `simpler/` | PS3 and Xbox 360 targets, sound |
| 143 | 2.40.0: a project's own VU0 and VU1 programs (`src/vu0/`, `src/vu/`) run on PC, Xbox, Xbox 360 and PS3: `src/vugen.cpp` writes the same C++ steps for them beside each microprogram (`platform/vu0_elsewhere.hpp`), `StaPipLook` runs a VU1 look over a bag's corners before it is drawn; on PS3 the kernels go to the SPUs as jobs (`ps3/vu0_jobs.cmake`, `own.cpp`); `runAll()` for any number of elements | VU programs, all targets but PS2 |
| 144 | 2.41.0: Modern path on PS3: `ps3_modern_share.hpp`: what `simplerShape()` leaves of a shape, and a shape with the same corners as another, is drawn with that one's corners (`Mesh::from`, `users`); lent main memory in blocks of 2 MB that go back whole (`ps3_large.cpp`), `moveHome()` also moves pictures and grass; `FragmentSide::set()` waits for `use()`; `ps3_math.cpp` takes in the 360's functions | PS3 target |
| 145 | 2.40.1: Xbox 360: `x360_math.cpp` has `sinf`, `cosf`, `powf`, `expf`, `logf`, `fmodf` and `remainderf` again, worked out in doubles (`omni-360-test-math`); the sea's corners in shares on the other processors (`ps3_modern_sea.hpp`); places of a group against the sides of the view in one step (`Beyond` in `ps3_modern.cpp`) | Xbox 360 target, `ps3_modern.cpp` |
| 147 | 2.41.1: `coverSeen()` skips water inside the part known to be seen (also on PC); `HidePicture::hides()` without `floor()`; on PS3 and Xbox 360 `InTheDark` asks for a draw when it is first drawn, flock by flock, and `drawStrange()` leaves out pieces before making their corners; `FragmentSide` is one for both consoles | Modern path on PC, PS3 and Xbox 360 |

## Platform rule

PC and Xbox work must not change the PS2 build's machine code. Each PC or
Xbox pull request is checked by disassembling every engine object before and
after (see the `tyra-testing` skill); intentional PS2 fixes are named in the
table above.

## Adding to this list

Every merged pull request adds its row here in the same commit, as part of the
documentation rule in `CLAUDE.md`.
