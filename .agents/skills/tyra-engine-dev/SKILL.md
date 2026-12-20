---
name: tyra-engine-dev
description: >
  Guide to editing the in-tree Tyra PS2 engine fork in vendor/tyra — the
  renderer/clipper/VU1 pipeline, audio (audsrv), file loading over PS2 host fs,
  and how engine changes reach running games through native and Docker builds. Use this
  skill whenever you touch ANY file under vendor/tyra, work on PS2-side
  rendering, clipping, VU1 microprograms, textures, audio playback or asset
  loading, or when diagnosing in-game symptoms like rendering corruption, giant
  smeared polygons, crackling/wrong-speed audio, or "Failed to load" asserts.
  The pitfalls section records expensive dead ends — read it before attempting
  any PS2 rendering or performance work, even if the change looks trivial.
---

# Working on the in-tree Tyra engine fork

`vendor/tyra/engine` is a **versioned fork** of [h4570/tyra](https://github.com/h4570/tyra) (Apache 2.0, forked at upstream `9273416`), edited like normal project code — no patch machinery, no submodule. This file = rules + pitfall index; details live in `references/` (table at the end). Read the matching reference before editing a subsystem.

`PROGRESS 123` citations point at entries of the retired `PROGRESS.md` (~15 800 lines; in git history — recipe in docs/backlog.md: `git log --diff-filter=D -- PROGRESS.md`). New work records itself in commit messages and PR bodies.

## Fork rules
- Mark every departure from upstream with a `Modified by TyraX` comment near the top of the file (examples: `audio_song.cpp`, `stapip_clipper.cpp`, `planes_clip_algorithm.cpp`, `stapip_qbuffer.cpp`, `render_bbox.cpp`; VU sources use `;// TyraX` notes, e.g. `vcl_sml.i`).
- **LF only under `vendor/tyra/**`** (`.gitattributes`). vclpp chokes on CRLF in files with a `#macro`, with a misleading `Preprocessor directive inside macro block: '#endmacro'`. Scripts: Python `Path.write_text()` writes CRLF on Windows — write bytes, check `grep -c $'\r'`.
- The rest of `vendor/` (imgui, glfw, imguizmo, imnodes, stb, tyra's non-engine parts) is git-ignored, cloned by `setup.ps1`/`setup.sh` — never edit. Exception: `vendor/tyra/audsrv/` is an in-tree source fork with committed binaries (references/audio.md), and `vendor/tyra/devlink/` is a TyraX-original IOP module the same way (docs/devlink.md): change `iop/`, run its `build.ps1`/`build.sh`, commit `bin/devlink.irx` AND the regenerated `engine/src/debug/devlink_irx.cpp` together.
- `vendor/tyra` is shared by every project on the machine: revert debug probes before you stop.
- Several engine pieces have **host twins that must change in the same commit**: `src/objparser.cpp` ↔ `LeanObjLoader`; `src/tmdl.hpp` ↔ `TmdlLoader`; `src/vugen.cpp` ↔ the 15 StaPip `.vclpp` programs; `App::ps2ViewportOutput` ↔ `DisplayMode` table; `menulayout.cpp` `gsWords` ↔ `RendererCoreGSVRam::getSize`; `project::tripleBufferingFit` ↔ `allocateVramBuffers` headroom (incl. the BLSS low-res colour/z reserve, `setLowResTargetScale`); `src/isoexport.cpp` skip ↔ `RESDIR_SKIP`.

## How an engine change reaches the game
No manual engine build: the Runner (`src/runner.cpp`) rebuilds it on every game build (F5 / `tyrax-editor --build <projectDir>`).
- **Native (default)**: `tools/toolchain/native-build.sh`/`.ps1` syncs the engine into `<configDir>/native-build/<engineVolumeName>` (`~/.config/tyra-editor` or `%LOCALAPPDATA%`), builds with pinned PS2DEV + openvcl; a toolchain stamp invalidates stale objects.
- **Docker fallback** (`--docker`, Sony `vcl`): `vendor/tyra` mounted read-only at `/engine-src`, checksum-rsynced into shared external volume `tyra-engine-<hash>` at `/tyra`; changed → `libtyra` rebuilt once, ELF relinked.
- VU1 microprograms rebuild only when a `.vclpp/.vcl/.vsm/.i/.h` changed (full set 109 s; a `.cpp` edit ~7 s). `--build --rebuild` throws away the compiled engine incl. VU objects — required after compiler-flag or toolchain-image changes.
- `vendor/tyra/Makefile.base` is shared by engine AND every generated game (`-G0`, `RESDIR_SKIP`, `src/vu*/` host-code exclusion). Details/traps: references/build-and-toolchain.md.
- Engine code cannot be compiled on the host; even a syntax check needs a game build (tyra-testing skill).

## TyraX additions at a glance
EE clipper with Cohen–Sutherland outcodes and static pools; StaPip `clip` VU1 family (on-VU1 Sutherland–Hodgman, **default** clipping since M4; EE clipper = "Precise clipping on EE (legacy)", still the load-time default for pre-M4 `.tyra` files without a `clipping` key; docs/vu1-clipping.md); post-fx (bloom, grain, DoF, god rays, custom effects, motion blur); env map / camera feeds / projected shadows / shadow-volume alpha mask; billboards; portals; split screen; VU0 ray tracer; BLSS upscaler (whole scene / particles only); frame extrapolation warp; triple buffering, Hybrid colour depth, extra display modes; VIF1 queue, retained and baked command streams, triangle strips; `TmdlLoader`; USB kbd/mouse, two pads, rumble, input replay; quiet-halt asserts + `TYRA_SOFT_ERROR`; EE crash handler + VU1 packet tap; audsrv fork with both SPU2 cores + hardware reverb.

## Core rules (break one and you will find it the expensive way)
1. **Never `frustumCulling = None`** except billboard bags → GS 4096-px window wrap, "giant smeared polygons".
2. **Coplanar passes over one vertex array share one package size** (`StaPipBag::packageSize` = MIN over passes); nothing backface-culls, so never emit two exactly coplanar faces.
3. **Anything a DMA chain REFs must stay unchanged until that chain ran** — up to three packets later with `Vif1Queue`. `packet2_utils_vu_add_unpack_data` does not copy. No temporaries, no "other buffer" (`^ 1`) logic: use `kPacketCount`/`kPoolSides`.
4. **Every VIF1 user calls `Vif1Queue::drain()`**, never `dma_channel_wait(DMA_CHANNEL_VIF1, 0)`; **every PATH3 sender calls `path3Fence()`** first.
5. **Bump `bboxVersion` when positions change, `contentVersion` (via `BagArray`) when contents change in place — and never when nothing changed.** Add every new command input to the retained/baked cache keys in the same edit.
6. **GIF tags: NLOOP must equal the register writes exactly** (either direction hangs the GIF with a clean log).
7. **Global GS state you write, you own**: CLAMP must be REPEAT for 3D (per-bag clamp only via `setBagWrap`); never write `zBuffer.mask`/`GS_SET_ZBUF` from a full-screen pass; don't "restore" `TEXA`/`COLCLAMP` you didn't set; DTHE only for 16-bit destinations and `= 0` around arithmetic targets; `FBA = 0` after `draw_setup_environment`.
8. **Every raster redirect restores through `emitRasterRestore()`** (ZBUF last); `getCurrentFrameBuffer()` means the display buffer.
9. **Physical framebuffer sizes use `getRenderHeightF()`, game-facing layout `getHeight()`**; screen `FRAME` writes use `getFrameBufferPsm()`.
10. **Any new permanent VRAM allocation in renderer init (or a rebuild) joins the triple-buffer reserve**; new optional render targets are opt-in and callers null-check.
11. **VU1**: nothing between `#macro` and its first instruction; no nested macros; VU-side `#define`s are literals; loop counts multiple of 3; per-batch loads inside `begin:`; micro memory is a SET ceiling of 2042 words — measure with `nm`; a VU edit must build with BOTH openvcl and Sony `vcl`; hand-edits to the 15 StaPip programs need `vugen.cpp` too (`--vu-check`).
12. **audsrv: never block on an audsrv RPC** (it stops the whole library); `SifWriteBackDCache` before any EE→IOP DMA; play sites offset channels by `ScriptContext::reverbBusBase`. **IOP→EE DMA targets (devlink mailboxes) own whole 64-byte cache lines, are written back + invalidated once, then only read uncached** - a dirty cached line written back later overwrites the DMA'd data; IOP threads of our own run below audsrv (40); an IOP-side wait on a DMA to the EE needs a timeout (a dead EE never completes it - devlink's watchdog hung on exactly that).
13. **Loaders soft-fail** (`TYRA_SOFT_ERROR` + fallback), never assert on a missing file; test asset paths on both `host:` and `cdrom0:`.
14. **Ids from `generateUniqueId()`**, never `rand()`; texture links only via `addLink`/`removeLink*`.
15. **Verify**: correctness on PCSX2's software renderer; anything touching GS state, DMA timing, caches, dithering, USB or EE exceptions on real hardware (PCSX2 hides those classes). Timings: one ELF toggled at boot, same assembler, same-build control; never trust PCSX2 GS fill numbers (76x off).

## Pitfalls index (symptom → cause → full story)
**Rendering corruption / missing geometry**
- Objects render twice, giant smeared polygons → bag with `frustumCulling = None`, GS 4096-px wrap (SW renderer/hardware only) → static-pipeline.md
- Dashed bands / grey wedges / baked shadows z-fighting → coplanar faces or coplanar passes split at different package sizes → static-pipeline.md
- Hole in geometry at point-blank range → guard-band route without exact near/far planes 6..7 → static-pipeline.md
- Giant textured wedges near the near plane on strips → odd strip primitives expanded without swapping first two vertices → static-pipeline.md
- Holes in roads, per camera → retained block replayed with position-dependent `EMIT_STATE_FLAG` → submission-dma.md
- Culling with stale boxes after moving geometry → `bboxVersion` not bumped (cache keyed by vertex pointer) → static-pipeline.md
- Stale lighting from the baked stream → in-place colour rewrite without `contentVersion`/`BagArray` → submission-dma.md
- A stamped bag keeps an old MVP/texture/light/fog/info after a state change → its writer does not bump its `DrawEpochs` epoch (or a game writer of a revision-tagged bag its class) → submission-dma.md "Stamp record epochs"
- Corona sliver to the screen corner / screen-sized slabs, console only → slot-pool REF race (pool not double-buffered) → submission-dma.md
- Lighting flashes despite correct VU math → REF to a temporary array → submission-dma.md
- Blended decals/blob shadows invisible, every byte identical → queued chains started next frame after the clear (`endFrame` drain) → submission-dma.md
- `Unknown VifCmd 3f` → pool freed while still owned ("0 or 1" side logic), floats read as tags → submission-dma.md
- Every 4-bit palettised texture draws nothing; "BLSS deletes the terrain" → full-res pass stamped z past a shrunk z buffer onto the CLUT (`zBuffer.mask`) → blss.md
- Cutout foliage occludes things behind it along quad edges → `ATEST_KEEP_*` read backwards → gs-state.md
- Ground streaks converging on vanishing point → CLAMP left at clamp for 3D (REPEAT contract) → gs-state.md
- Whole picture hue-shifted only with post-fx → a pass "restored" `TEXA`/`COLCLAMP` to a guess → gs-state.md
- Terrain missing on every batch after the first (openvcl) → value loaded above `begin:` not live across the loop → vu1-microprograms.md
- Program silently missing a feature / ~27 instructions short → comment inside a `#macro` (expands to nothing) → vu1-microprograms.md
- Clipper keeps/drops wrong edges, scene-dependent → CLIP flag read too early (24-bit shift window) → vu1-microprograms.md
- Lit surface brightens when it touches the screen edge → colour clamped after S-H interpolation → vu1-microprograms.md
- Torch black up close, bright far away → `invSoft` sized off full range (cone term ∝ distance²) → vu1-microprograms.md
- Wrong texture on HUD sprites after opening a menu → `rand()` id collision → engine-additions.md
- Surviving objects render another object's texture after unloads → upstream stack-pop `free()` → textures-vram.md
- Black frame every third present, no HUD → `context ^ 1` with three buffers after a re-lay → display-framebuffers.md
- HUD 46/32 rows off in 1080i/Pal576i (or 112 in InterlacedField) → 2D origin vs framebuffer height → display-framebuffers.md
- Garbage right of the picture in 480p/1080i → `graph_set_screen` DISPLAY.DW → display-framebuffers.md
- Boot logo on random colour → `Color` default ctor uninitialised (`bgColor`) → engine-additions.md
- Feeds/raster targets upside down → GS rows top-down; flip V → renderer-features.md
- Sharp rectangles in DoF → DoF ran after 2D (sprites stamp max z) → renderer-features.md
- God rays wash the whole frame white → bright-pass threshold too low (96; use 150) → renderer-features.md

**Console-only GS artefacts (PCSX2 shows nothing)**
- Additive quads darken their footprint by half a step → negative DIMX entries / `GS_SET_DIMX` masking → gs-state.md
- Moiré/rectangles where alpha was written, TV only → flicker filter `PMODE.MMOD = 0` → gs-state.md
- Green slivers/halo or checkerboard in shadow masks → GS dithering count targets (DTHE on) → gs-state.md
- Checker on 32-bit frames → DTHE armed for PSMCT32/24 → gs-state.md
- DATE-gated passes never draw at 16-bit → ps2sdk sets `FBA = 1` → gs-state.md
- Marks along straight lines in count bands → slid FRAME.FBP / unclamped rects / TEX0 base slide → gs-state.md, renderer-features.md
- REGLIST/PACKED-tag compaction stalls first gameplay frame → only PCSX2 accepted it → gs-state.md

**Hangs and crashes**
- Hang on loading screen in `draw_wait_finish`, clean log → NLOOP miscount → gs-state.md
- Freeze on the first gameplay frame on hardware → fused/NEXT-joined DMA chains → submission-dma.md
- Console wedges until Reset → `FlushCache` suppressed for packets → submission-dma.md
- EE exception right after `EIntr()` → chains started from a DMAC interrupt (EXL ⇒ EPC lies) → submission-dma.md
- Debug builds freeze at boot with crash handler → `ee_dbg_install(2)` → devkit-debugging.md
- Boot freeze on Tyra logo under ps2link → USB HID drivers on stock ps2link → engine-additions.md
- Camera spins on hardware with a still mouse → `PS2MouseData` not zeroed → engine-additions.md
- Every ISO boot wedges → `TYRA_LOG` opening `cdrom0:LOG.TXT` → loaders-files.md
- ISO boots, then models/textures missing (`open fail` in the IOP log) → BIOS cdvdman reads one directory sector → disc map, loaders-files.md
- `Out of VRAM for post fx buffers` before frame one → third buffer "fits" but the next alloc fails → display-framebuffers.md
- Mode switch freezes after Hybrid double-buffer fallback → final DTHE-restore tag without EOP → display-framebuffers.md
- `VU1 pipeline programs overflow into the draw-finish program` / silent overflow in release → micro-memory set over 2042 → vu1-microprograms.md
- `std::bad_alloc` with `TYRA_VIF1_QUEUE_HOLD` → depth 128; use 80 → submission-dma.md
- Console hangs with Live Debugger attached → sleepless loop (`setFrameYield`) → display-framebuffers.md

**Build**
- `relocation truncated to fit: R_MIPS_GPREL16 against Tyra::Info::writeLogsToFile` → small-data overflow, needs `-G0` → build-and-toolchain.md
- `Build OK` but engine fix "does nothing" → stale `libtyra.a`/VU objects (failed make, image swap, flag change w/o `--rebuild`) → build-and-toolchain.md
- `no opt table .. for <label>` → register allocator out of VF (31) → vu1-microprograms.md
- `can't find instruction` / `unresolved expression` → nested macro / two-level `#define` → vu1-microprograms.md
- `--docker` builds die in the engine after a VU edit → only openvcl's load sinking fitted it → vu1-microprograms.md
- First `src/vu*` host file breaks every build → missing from `Makefile.base` SOURCES exclusion → build-and-toolchain.md
- Constant clashes with `LIGHT_AMBIENT` etc. → PS2SDK `math3d.h` defines → build-and-toolchain.md

**Audio**
- Loud crackle at correct pitch → 8-bit WAV unsigned, needs XOR 0x80 → audio.md
- Second sound silent on console only → missing `SifWriteBackDCache` before SIF DMA → audio.md
- Music silent, sfx fine, no error → `sceSdInit()` after `audsrv_init()` cleared ring callbacks → audio.md
- Reverb noise on first preset → effect attr set before enabling effects → audio.md
- Frame drops blamed on sound emitters → blocking `audsrv_wait_audio` → audio.md
- Music stutters over ps2link → host: TCP starving the IOP; don't shrink chunks → audio.md
- Music turns into a buzz a few seconds in → audsrv EE callback thread below the busy-polling game thread → audio.md
- Sound plays in the wrong room → channel not offset by `reverbBusBase` → audio.md
- Play "succeeds" silently → `AUDSRV_ERR_ARGS` (5) looks like a channel → audio.md

**Files**
- PCSX2 "Denying access to path outside of ELF directory", game opens nothing → `getcwd()` without trailing slash → loaders-files.md
- Wrong offsets in parsed files over host: → `fseek`/`ftell` unreliable → loaders-files.md

**Measurement**
- Half the real FPS in progressive modes → T3 (H-BLNK) clock in old `getFps` → display-framebuffers.md
- `MEM 32.0/32 MB` with 13.6 MB free → old free-RAM probe → devkit-debugging.md
- "EE-bound" because `drain ≈ 0` → false discriminator → performance.md
- BLSS composite only fills the top-left quarter → SCISSOR still at the low-res raster when the full-screen pass ran → blss.md
- Benchmark suspiciously fast → missing `.res-baked`, placeholders → performance.md
- "VU1 is free" → instrumented a program the scene doesn't run → vu1-microprograms.md
- `--vu-check` green but branch wrong → harness can't see the gated path; prove it fails inverted → vu1-microprograms.md

**Measured dead ends — do not reopen without a new hypothesis**
coarser (8-package) frustum classification (+4.59 ms); package size above 75 (81 max, 144 impossible); 128-byte `BagArray` alignment; >4-bag or large-bag batching; Vif1Queue depth 8; DMAC-interrupt chain start; per-REF `SyncDCache`; uncached / UCAB packets; per-bag `dma_channel_wait`; transformed-light cache; retaining per-bag uniform copies; k255/ADC-table VU image; REGLIST state compaction; widening the cull programs' ADC guard band; static batches + roads in one submission-batch scope (send -0.06 ms, StaPip flat), `tryStamp` visibility-first (-0.025 ms), the StaPip directory at `-Os` (half the code, 4-6 % slower), ordering bags by route to keep code hot (a bag run twice back-to-back is still 92 % of its cold cost: one bag overflows the caches), prefetching the whole stamp entry of the next bag(s) (slower), static-batch cells x2 (StaPip +0.4 ms) - a bag costs the memory it touches (docs/stapip-bag-cost.md). The measured lead: a stage-major pipeline (one stage for every bag, then the next) - run that way bounds fell from 18-30 to 4.3-6.0 us a bag, prepare from ~38 to ~17, partial dispatch only from ~50 to 42.5 (its misses are the bag's own baked data) - ~0.8 ms a frame in all, the ceiling of that rewrite. StaPip FRAME RECORDING is on (2.11.0, docs/dod-submission.md): render() only queues a draw, the list is submitted at flush points (camera setters, foreign VIF1/GIF work via Vif1Queue::beforeForeignWork, frame boundaries, a bag queued twice) - game code that changes AND restores a bag/info/model around a draw must call stapip.core.flushDeferred() BEFORE the change and before the restore; prove a new producer with TYRA_STAPIP_RECORD_VERIFY (RECORDVERIFY changed=0). The STAMP PASS is on too (2.12.0, docs/dod-submission.md "Phase 3, first slice"): a stamp keeps its resolved state under input epochs (`renderer/core/draw_epochs.hpp`) - any new writer of renderer state a stamp reads bumps its epoch at the write (a camera writer AFTER `Vif1Queue::beforeForeignWork()`), and game writers of revision-tagged bags bump their class; prove it with TYRA_STAPIP_STAMP_VERIFY (STAMPVERIFY all bug counters 0); TYRA_STAPIP_STAMP_PASS 0 is the kill switch. The CROSSING PASS rides on it (2.13.0, docs/dod-submission.md "Phase 3, second slice", `stapip_crossing.hpp`): a crossing bag keeps a record (merged package boxes SoA, cull = the stamp's entry, clip entry, clip-REF insert point) in its stamp slot, a CROSSING-ONLY slot (`CrossPass::xonly`) when it has no stamp - that slot is never a stamp, `tryStamp` rejects it and the stamp pass takes it only as a crossing draw, keep that fence in any new code that reads stamp slots; one pre-pass per flush classifies all crossing packages, the stamp pass emits them in list order; prove changes with TYRA_STAPIP_CROSSING_VERIFY (CROSSVERIFY cmp == preds, every bad/noCmp/once/order 0; not together with STAMP_VERIFY), TYRA_STAPIP_CROSSING_PASS 0 is the kill switch. Before proposing a hardware rebuild read docs/ps2-hardware-utilisation.md: the frame recorder pays for itself (pipeline off = +1.5-2 ms), VU1 clipping instead of EE classification is bounded at ~0.6 ms in the crate field (most crossing bags cross near/far), skinning costs nothing in the shipped examples. Rigid-body solver passes on VU0 are a dead end too: macro mode (solve +0.73 ms) and micro mode with two interleaved island lanes (+0.5 ms: the program is ~1.9x the FPU, the copies in/out eat it - docs/physics.md).

## Reference index — read the file when you touch…
| File | Read when you touch |
|---|---|
| references/build-and-toolchain.md | Runner engine sync, native/Docker builds, `Makefile.base`, `-G0`, `RESDIR_SKIP`, toolchain image, openvcl vs Sony `vcl` |
| references/engine-additions.md | 2D sprites/aspect, dynamic-light pick, pads/USB kbd-mouse/replay, asserts & soft errors, object ids, collision, boot-time state, SH lighting, skin reuse |
| references/renderer-features.md | post-fx, env map/cam feeds, shadow map, alpha mask/shadow volumes, billboards (+residency), portals, split view, VU0 ray tracer, frame-extrapolation warp, live texture reload |
| references/blss.md | the upscaler (Whole 3D scene / Particles only), raster redirect, z-buffer sizing/mask, depth copies, GS-state restores, BLSS measurements and incompatibilities |
| references/vu1-microprograms.md | any `.vclpp`/`.i`, `vugen`/`--vu-check`, vclpp/VCL traps, micro memory, clip images, `VU1_OPTIONS_ADDR`, spot gate, VU1 cost |
| references/gs-state.md | GS registers, GIF tags, CLAMP/REPEAT, ATEST, FBA, DIMX/DTHE, flicker filter, TEXA/COLCLAMP, debugging an invisible GS pass |
| references/display-framebuffers.md | display modes, 2D origin, framebuffer PSM, Hybrid, triple buffering, vblank/present, frame pacing, FPS counters |
| references/textures-vram.md | VRAM allocator, `getSize`, eviction, `VRAMSTAT`/`VRAMRES`/`VRAMEVICT`, texture id cache, `residentHint` |
| references/static-pipeline.md | StaPip culling/clipping/packages, 75-vertex ceiling, guard band, bbox caches & version stamps, spot bounds, transform cache, strips, generated grids |
| references/submission-dma.md | packets, REF lifetime, slot pools, batching, `Vif1Queue`, 2D-in-VIF1, retained & baked commands, FlushCache/uncached experiments |
| references/performance.md | measuring anything: rules, telemetry (`FTCLIP`, `FTPKT`, `TYRA_STAPIP_ATTRIB`), hardware timeline, reusable cost constants |
| references/audio.md | audsrv fork, ADPCM, streaming, reverb, channel buses, sound conversion/loop flags |
| references/loaders-files.md | `LeanObjLoader`, `TmdlLoader`, soft-fail loaders, `host:`/`cdrom0:` paths, `fromCwd` |
| references/devkit-debugging.md | VU1 packet tap, EE crash handler, free-RAM probe |

## TyraX 2.0 integration

The editor is 2.0.0; the combined project format is 114. Read
[TyraX2 integration notes](references/tyrax2-integration.md) before changing
frame ownership, pipeline recording or the associated acceptance tooling.
The TyraX2 performance investigation is closed: the notes summarise its
conclusions and pitfalls, and its lab scripts and raw evidence are only in
git history.
- **The audio thread's stack is 16 KB and GUARDED - keep anything heavy off
  it or grow it** (`Audio::threadStackSize`, 1.169.1). It was 2 KB from
  `memalign(1, ...)` for the engine's whole life, which held only while
  nothing on that thread logged. `AudioSong::work()` runs there, and the
  low-ring warning (#253) made it call `TYRA_WARN` - an ostringstream plus a
  `host:` write, several KB. The overflow ran DOWN into the heap block below
  the stack, which in `examples/showcase` was Path1's draw-finish packet: the
  next PATH1 barrier sent VIF1 a saved register frame, PCSX2 printed
  `Vif1: Unknown VifCmd! [47]` and the game froze ~16 s into the scene, every
  boot. Nothing pointed at audio - the symptom was a VIF1 desync and the dead
  packet belonged to the renderer. What found it, in order: the VIF1 chain
  validator (below) named the CHAIN, a canary on that packet named the
  overwritten FIELD (`packet2_t::base`), and a dump of the region showed
  qword-strided register saves with return addresses - a stack. The guard is
  16 canary words at the bottom of the stack, checked after every `work()`; a
  write past them is a `TYRA_SOFT_ERROR` naming `threadStackSize`. Proven both
  ways: at 2 KB it fires and the game hangs, at 16 KB neither. **Any thread
  you create gets the same treatment: size it for logging, align it to 16
  (the EE saves 128-bit registers with `sq`), guard its bottom.** A heap block
  that turns into a different, well-formed struct is a stack or a DMA writing
  into it, not a double free - a `--wrap=free` watch came back empty here.
- audsrv streams PCM only; ADPCM is for one-shots (`adpcm.tryPlay`), and an
  ADPCM voice cannot be STOPPED - only started, or started over.
  **The channel budget of a generated game**, per bus (every new sound goes to
  the CURRENT room's bus, so this is what is available at once): 0-15 for Play
  Sound, 16-23 for the sound emitters. The auto cycle runs 16, not 24 — it used
  to run the full 24 and walked into the emitters' slots, so one auto play in
  three stole an emitter's channel or bounced off it as "busy". Who gets one
  when they are all busy is **docs/sound.md** (priority, then loudness); the
  engine's part of it is `forcePlay` and `endedMask` below.
- **`AudioAdpcm::forcePlay` plays over a busy channel** - `AUDSRV_ADPCM_FORCE`,
  a flag bit ORed into the channel number, which the fork masks off and uses to
  skip its own ENDX busy check. The refusal was always a software check in
  `audsrv_ch_play_adpcm`, not a hardware limit: KON on a sounding voice
  restarts it. The bit rides in the channel because that number already travels
  EE -> RPC -> IOP untouched, so this cost no new export and no signature
  change (adding an IRX export means touching the import list of everything
  that links it). **Whether a forced restart CLICKS is a hardware question and
  is not settled** - it depends where in the waveform the victim was, and PCSX2
  is not a witness worth trusting on the SPU2. If it turns out to click, the
  fixes in order are: drop the victim's volume and play on the next frame, or
  KOFF first and let the ADSR release run (both cost a frame of latency).
- **`AudioAdpcm::endedMask(core)` is how to ask what is still playing** - the
  SPU2's own ENDX register, one bit per voice, one IOP RPC. Ask it per PLAY
  REQUEST, never per frame (a play already costs two or three RPCs; a per-frame
  poll is what the emitter loop's whole quantization exists to avoid).
- **Never let a blocking audsrv RPC be the thing you wait on: it stops the
  WHOLE library, not just the caller.** audsrv has one RPC server thread on the
  IOP and one completion semaphore on the EE (`audsrv_rpc.c`), so a call that
  blocks IOP-side holds both, and every other audsrv call in the program -
  from any thread - queues behind it. `audsrv_wait_audio(n)` is exactly such a
  call: its handler sits in `WaitSema(queue_sema)` until the ring has `n` bytes
  free. `AudioSong::work()` used it once per music chunk, which put the game
  thread's emitter calls behind a wait that lasts as long as it takes the ring
  to drain: **measured ~10 ms per frame in PCSX2 on `examples/showcase` -
  FRAME 20 -> 30 ms, a solid 25 FPS for as long as the track's first pass**,
  while `SCENE`/`PART` never moved (the hunt is written up in
  docs/profiling.md). It is now a poll on `audsrv_available()`, which answers
  from the ring pointers and returns at once, with `Threading::sleep(1)`
  between tries: same condition, same order, but the lock is taken in short
  bursts. Four emitters retriggering every frame plus streaming music went from
  28-30 ms to 20.0 ms. Two rules follow. **Prefer the non-blocking query plus a
  sleep to any "wait" entry point** - `audsrv_available` / `audsrv_queued` over
  `audsrv_wait_audio` - and remember the symptom shape: an audio-caused frame
  drop shows up in whatever code happens to call audsrv, not in the audio code,
  so the profiler blames the sound emitters for the music's lock.
- **Streamed music over ps2link stutters, and it is the network, not the
  engine** (docs/sound.md, "Music stutters over ps2link"): the song's host:
  freads run TCP on the IOP beside audsrv, whose ring (10 feeds of 512
  samples, ~107 ms, in INPUT bytes) then gets its refill late. With the song
  in RAM the ring stays ~90% full. Do not "fix" it with smaller chunks -
  more audsrv RPCs on a starved IOP played in slow motion - and
  `audsrv_play_audio` TRUNCATES what does not fit. A debug build warns
  "Music ring ran low" when a refill finds the ring over 70% empty.
- **An EE buffer handed to a SIF DMA must be written back to main memory
  first** (`SifWriteBackDCache(ptr, size)`), and `audsrv_load_adpcm` did not do
  it. The EE's data cache is write-back, the DMA reads RAM, so a sample just
  read with `fread()` reaches the IOP as *whatever was in that memory before* —
  for whichever loads happen to still be cached, which in practice is never the
  first one. **PCSX2 emulates no EE cache, so every load looks perfect there**;
  on a console the second sound of a project was silent (the SPU2 dutifully
  played the garbage, which is usually zeros) while the first worked. Fixed
  2026-08-06 in the vendored fork. Two things to take from it: the same rule
  applies to ANY EE→IOP transfer you add, and the tell is cheap — audsrv
  reports the sample's header back, so a **nonsense `pitch` for a file whose
  earlier load reported a sane one** identifies a corrupt upload in one log
  line (1881 vs 0x41C00000 was the actual pair).
- **`AudioAdpcm` logs why a sound did not play** (debug builds): once per
  channel per reason - no sample, channel busy, audsrv error - plus a one-line
  SPU2 dump (per-voice volume/ADSR/start address, the core's VMIX masks, MMIX,
  master and reverb volume) at each channel's first successful play. That dump
  is the instrument for "it plays but I hear nothing": diff a channel that
  works against one that does not.
- **`audsrv_ch_play_adpcm` reports "I do not know this sample" as a POSITIVE
  `AUDSRV_ERR_ARGS` (5)**, which no sign test can tell from a channel number.
  `tryPlay` now demands that an explicit channel comes back as itself; before
  that, playing a freed/never-loaded sample looked like success and simply made
  no sound.
- WAV files: 8-bit PCM is unsigned (0x80 = silence) but audsrv mixes signed —
  convert (XOR 0x80) or it wraps at every zero crossing (loud crackle at
  correct pitch — that exact symptom happened).
- Mono/low-rate streams need smaller chunk size + fill threshold or audsrv's
  ring buffer starves.
- **The SPU2's hardware reverb is reachable, and only through a second RPC
  server** (`AudioReverb`, `audio/audio_reverb.*`, docs/reverb.md). audsrv
  exposes playback and nothing else, so the registers come from PS2SDK's
  **`ps2snd.irx` + `libps2snd`** - an EE-side RPC client over the `libsd` the
  engine already embeds. Both are stock PS2SDK (AFL 2.0, unlike audsrv itself,
  which is LGPL v2 per every file header), so this cost one `.irx-em`, one
  loader call and `-lps2snd` in `Makefile.base`. audsrv keeps talking to libsd
  directly on the IOP; the two are ordinary co-clients of one driver.
- **audsrv is a SOURCE fork, not a blob** (`vendor/tyra/audsrv/`): the IOP and
  EE sources are in-tree at ps2sdk `e78a9cb2`, and `build.sh`/`build.ps1`
  rebuild the three artifacts in `bin/` that `src/runner.cpp` overlays into the
  build container. Change the sources and you must re-run that script and commit
  `bin/` in the same commit - nothing in the game build compiles audsrv.
  **Except on the from-source image**, which compiles the EE half itself
  (`docker/Dockerfile.fromsource`) because the committed `libaudsrv.a` carries
  GCC 11.3 LTO bytecode a newer GCC refuses, and skips the Runner's overlay -
  so a source change reaches THAT image only after the image is rebuilt. The
  same edit therefore lands in two places with different latencies, and the
  crossing is `ee/src/sif-compat.h`: upstream renamed ten EE-side SIF RPC
  entry points to `sce`-prefixed ones and the two SDKs export disjoint sets, so
  the header aliases them under `TYRAX_PS2SDK_SCE_SIF`, which only the image can
  set (the compile always sees the old pinned headers - `__has_include` cannot
  tell them apart). It is included FIRST, before any ps2sdk header, because the
  aliases must rewrite the declarations too. See the fork's README, change 3.
  `./build.sh --check` diffs a fresh build against the committed artifacts;
  `audsrv.irx` is byte-identical while `libaudsrv.a` never is (ar stamps its
  members, gcc's LTO section names carry a random per-compilation id), so the
  member SIZES are what that check compares.
  The ps2sdk that script fetches (a build TREE - these Makefiles include
  `$(PS2SDKSRC)/Defs.make`) has a **mirror** fallback like every entry in
  `deps.sh`: `doctorspider42/tyrax-vendor-ps2sdk`. Losing upstream costs the
  ability to REBUILD the module, not the module (its sources are in-tree) and
  not game builds (those use the SDK installed in the `h4570/tyra` image).
- **`sceSdInit()` clears libsd's transfer callbacks - the ones audsrv's
  streaming ring installs.** So the reverb's RPC bind runs BEFORE
  `audsrv_init()` and the effect-enable bit AFTER it (audsrv's own
  `sceSdInit(COLD)` resets the core attributes). Get that order wrong and the
  MUSIC goes silent with no error anywhere while the sfx keep working - which
  points the investigation at completely the wrong subsystem.
- **libsd's defaults send EVERYTHING to the effect bus**, music included:
  `VMIXEL`/`VMIXER` come up with all 24 voices set, and `MMIX` bits 4/5 route
  the core input (the streamed song) into the reverb. So a per-voice send
  normally REMOVES a voice, and keeping the music dry is an explicit write.
  (Those bit meanings were confirmed against libsd's own block-transfer
  handler, which clears bits 6/7 - the dry pair - when a stream ends.)
- **`sceSdSetEffectAttr` only zeroes the work area if effects were ALREADY
  enabled** (`effects_disabled && clearram` in libsd's effect.c). A first
  preset set with the core's effect bit still off leaves whatever was in SPU2
  RAM circulating as noise. Enable, then set.
- **Reverb RPCs cost what audsrv's do**: synchronous SIF calls sharing the bus
  with the music stream, so the generated game quantizes the wet depth to 64
  steps and sends only real changes - the discipline `updateSoundEmitters`
  already follows for volume/pan. A per-frame RPC is measurable in frame rate.
- Reverb presets occupy 8-96 KB of SPU2 RAM at the TOP of the 2 MB while audsrv
  loads ADPCM samples from 0x5010 upward, so they collide only past ~1.9 MB of
  effects. Changing preset zeroes that area, which is why the game only does it
  at zero wet level and never per frame.
- **The audsrv fork plays voices on BOTH cores**: channels 0-23 are core 1
  (unchanged, so old callers cannot tell), 24-47 are core 0. Upstream muted
  core 0's master outright, which is what made the SECOND reverb unit
  unreachable - a reverb is per core and only that core's voices feed it.
  Unmuting is the whole routing change: core 1's `AVOL` (the core-0-into-core-1
  volume) was already pinned at 0x7fff, and `cdrom.c` had always raised core 0's
  master for CDDA. `AudioReverb` exposes the two units as `BusA` (core 1) /
  `BusB` (core 0), and the generated game cross-fades rooms across them - a
  room owns a bus, the incoming one takes the free unit while it is silent, and
  the depths ramp past each other. **The consequence to keep in mind when
  touching anything that PLAYS a sound: a voice is committed to a bus when it
  starts**, so every play site must offset its channel by
  `ScriptContext::reverbBusBase` (0 or 24) or the sound lands in the room the
  listener has left.

**Files / assets**
- `fseek`/`ftell` are unreliable over the PS2 host filesystem — the WAV parser
  walks RIFF chunks in memory for this reason. Prefer read-into-memory parsing.
- Textures must be power-of-two sized; PNG 32/24bpp or palletized 8/4bpp
  (palletized is fastest on PS2).
- `cdrom0:` paths differ from `host:` paths — ISO9660 uses `\`, upper-case and
  a `;1` version suffix; `FileUtils::fromCwd` and the extension helpers handle
  the conversion. Test asset-loading changes on BOTH boot paths (host: via
  normal Build & Run, cdrom0: via Export PS2 ISO).
- **Whether `getcwd()` ends with a separator is not a guarantee, and the failure
  does not look like a path bug.** `fromCwd` used to be a plain `cwd + file`,
  which is correct only while the SDK returns `host:/dir/bin/`; a current ps2sdk
  returns it without the slash, so every path became `.../binlivepad.bin` and
  PCSX2 answered *"IopHLE: Denying access to path outside of ELF directory"* —
  which reads as the emulator's host: sandbox refusing you, not as a missing
  character. The game then opens NOTHING, its own log included, so there is no
  in-game diagnostic either. `fromCwd` inserts the separator itself now, and
  leaves a trailing `:` alone (`host:` + `file` is a valid path). Any new path
  builder owes the same care.

**Build environment**
- PS2SDK's `math3d.h` `#define`s names like `LIGHT_AMBIENT` — prefix your
  constants (the codebase uses `SCENE_*`).
- The compiler is `mips64r5900el-ps2-elf-g++` inside the `h4570/tyra` image;
  there is no way to compile engine code on the host. Even a syntax check
  requires a game build (see tyra-testing).
- **NEVER put anything between a `#macro` line and its first instruction — not
  even a comment.** `vclpp` then expands that macro to **nothing**: no error, no
  warning, exit 0, and every caller compiles green with the instructions simply
  absent. This is not theoretical and not cheap: a note added inside
  `PerformClipCheck` (`vcl_sml.i`) in `93a7657` (2026-07-14) silently removed
  the frustum clip check from `mcpip_cull` — the blocks pipeline shipped without
  it until it was found on 2026-08-04. Put notes ABOVE the `#macro` line, in the
  `;//` block that is already there for exactly this purpose.

  How to check a macro actually expanded, in one command (no build needed):

  ```bash
  docker run --rm -v "<repo>/vendor/tyra:/e:ro" tyrax-toolchain:local sh -c \
    'cd /e/engine && vclpp src/renderer/3d/pipeline/minecraft/programs/cull/mcpip_cull_vu1.vclpp /tmp/o.vcl && grep -c clipw /tmp/o.vcl'
  ```

  Do this whenever you touch a `.i` macro. Instruction counts in the generated
  `.vsm` are the other tell: a program that suddenly got ~27 instructions
  shorter did not get optimised, it lost a macro body.
- Related, same file: `[..]` is vclpp's **register-array index**
  (`t_lightMatrix[0]`), so a field suffix like `[w]` on a macro parameter is not
  a spelling choice, it breaks expansion the same silent way.
- **`begin:` in every pipeline program is a LOOP** (`b begin` at the bottom, one
  iteration per batch), so anything loaded above it must stay live through the
  whole body — and one of the two assemblers does not honour that. openvcl reuses
  those registers per vertex, and every
  batch after the first stored garbage GIF tags: 50 FPS of missing terrain, no
  assertion. **Load per-batch values next to the store that reads them, inside the
  loop** — the nine `*_c` / `*_tc` / `*_tce` / `*_td` programs now do, and it cuts
  register pressure as well. The check that finds this class (per register
  *component*: written in the preamble, read in the body before the body writes it,
  written in the body) is described in `docs/toolchain-image.md`, "A miscompile this
  uncovered"; it also names the per-input-file `vcl` dispatch wrapper, which is how
  you attribute a bad frame to ONE microprogram instead of to a whole build.
- **A project's clipping mode decides whether the `clip_*` programs run at all**, so
  check it before concluding anything from a green frame. `"clipping": "vu1"` in the
  `.tyra` generates `CLIP_VU1S[...] = {true}` in `inc/scene_data.hpp` and makes
  `StaPipQBufferRenderer` upload the five `clip_*` programs; `"precise"` and `"fast"`
  leave them off VU1 and use the EE clipper's `as_is_*` instead. A `vclab` copy sitting
  on `"precise"` produced a pixel-identical openvcl frame that was read as "the VU1
  clipper works" - it was the EE clipper, and with `"vu1"` set the same build differs in
  506784 of 514600 pixels. Grep the generated header, not the intent:
  ```bash
  grep -n "CLIP_VU1S" <project>/inc/scene_data.hpp
  ```
- **The CLIP flag is a shift window, not a value** — 24 bits, six pushed in by every
  `CLIP`, so a mask names a POSITION in it. Reading it too soon after its `clipw` does
  not give a half-settled answer, it gives the previous vertex's answer, and a clipper
  then keeps and drops the wrong edges (data-dependent: correct in one scene, a blank
  frame in another). SCE keeps positional tests 3-4 rows behind their `clipw` and reaches
  the source's semantics by issuing the NEXT `clipw` before the read, which is safe for
  exactly the same reason. When you touch flag scheduling, measure the window depth per
  read (`clipflags.py` in the working notes: how many `clipw`s precede each `fcand`), not
  just the row gap. And measure it in EMITTED ROWS: a scheduler counting cycles is
  counting a different thing, because a wait the hardware interlocks is a cycle that
  costs no instruction word, so four cycles of separation can come out as two rows.
- **A microprogram too big for the resident set can still be booted — shrink the SET.**
  `StaPipQBufferRenderer::setProgramsCache` uploads ten programs from address 0, and the
  packet tap names the program each mesh actually runs (`program @<addr>`, matched against
  the cache order). `vclab`'s twelve meshes all run `programs[1]`, so passing 2 instead of
  `count` frees ~1600 words and the scene still boots. Prove the harness first by running
  SCE's build under it — if SCE stages the same triangle count as under the full set, the
  harness is measuring the clipper and not itself.
- **Count VU words with `nm`, not by counting rows in the `.vsm`.** The uploader sizes
  each program from `<name>_CodeEnd - <name>_CodeStart` (`VU1Program::calculateProgramSize`,
  rounded up to even — MPG uploads 64-bit pairs), and row counts run 2-6 high per program
  because they pick up what sits outside those symbols. On the resident ten that is a
  ~7-word error — enough to call a build an overflow when it fits, or the reverse. `nm`
  currently says **SCE 2028, openvcl 1996** against a 2042 ceiling; row counting says
  neither. And words are NOT the perf metric: openvcl is smaller than Sony's `vcl` on all
  three corpora, and the ~20% gap this note used to report on a VU1-bound scene was a
  miscompile of ours rather than the price of the assembler — with it fixed the two are
  at parity on every scene that can register a difference at all. The cost that words do
  not show is FMAC read-after-write stalls, and a stall is not a word
  (docs/toolchain-image.md, "Measured on the console", and "It was a miscompile of ours,
  not the price of the assembler"). Ask the built object:
  ```bash
  docker run --rm -v "tyra-engine-<hash>:/tyra:ro" tyrax-toolchain:local sh -c 'mips64r5900el-ps2-elf-nm /tyra/engine/obj/renderer/3d/pipeline/static/core/programs/clip/stapip_clip_c_vu1.o | grep -i Code'
  ```
  The volume name is in the project's `docker-compose.yml`.
- **A microprogram that does not fit can still be tested — pay for it with one that
  is smaller.** The ceiling is on the SET (2042 instructions), not on the program,
  so put the oversized candidate on openvcl together with the programs where openvcl
  beats SCE (`cull_d` -4, `cull_td` -8) and the set fits again. That is what let
  `stapip_clip_c` be booted at all, and it is how its miscompile was found back when the
  VU1-clipper set as a whole was still 28 words over. The whole set fits on either
  assembler now, so this trick is for a *new* oversized candidate, not for the ten.
- **Two VU1 assemblers exist now, and which one built your microcode matters.**
  `vcl` in the stock image is Sony's prebuilt VCL 1.4beta7 (32-bit x86, no
  source, no license). The from-source `openvcl` compiles all 25 programs since
  2026-08-04 (one patch to it, plus moving the GIF-tag loads inside the batch loop
  in `stapip_clip_d` / `clip_td` / `cull_td`), and since 2026-08-05 a game built
  with it **runs, pixel-identical to Sony's output** - on the EE clipper, and on the
  VU1 clipper for all ten resident programs (`stapip_clip_c`, the last one to blank
  `blocks-terrain` and `raytraced-mirror`, was fixed by the register-liveness work).
  The resident ten fit with room to spare: **2026 against SCE's 2028**, ceiling 2042,
  at no measurable frame cost. openvcl schedules
  *differently* though, so **any VU1
  timing you measure belongs to one assembler, not to the engine**. Say which one
  in the commit message, and A/B with the same one. `VCL_IMPL=legacy|openvcl`
  picks it when building the image; the image records its choice in
  `/usr/local/share/tyrax/vcl-impl`. Numbers, patch and repro:
  `docs/toolchain-image.md`.
- **Sony's vcl is a build target too - a VU edit is not done until BOTH
  assemblers take it.** The default build is native openvcl, so the Docker
  fallback (Sony's `vcl`) is exercised by nobody, and 51396a98 broke it for five
  days: TC's clip image with the TD path on it had 33 VF live in `sharedDirMode`,
  openvcl's `--sink-loads*` silently moved five preamble loads into the buffer
  header and fitted, Sony's allocator said `no opt table .. for sharedDirMode`
  and every `--docker` build died in the engine. `--vu-check`'s pressure line
  read 30 and did not warn: it is a linear scan, so a constant loaded in the
  preamble and last read in the per-buffer header looks dead inside the batch
  loop that branches back to it - it can UNDER-state, not only over-state. The
  fix that works for both: load per-buffer constants where they are used (the tag
  block), not in the preamble; it costs a few lower-pipe `lq`s a BUFFER and is
  output-identical because the EE writes those addresses only behind
  sendObjectData's FLUSHE. Check after any `.vclpp` edit: `vclpp`+`vcl`+`dvp-as`
  over every engine `.vclpp` in `tyrax-toolchain:local` (cwd = engine dir), the
  same through the native toolchain's `vcl` wrapper in WSL, or one small project
  built with and without `--docker` (docs/toolchain-image.md, "Sony's vcl is a
  build target too").
- **Swapping the toolchain image rebuilds NO microcode.** The engine's make keys
  off `.vclpp` timestamps, and an image swap touches neither them nor their
  checksums, so the previous build's VU objects are relinked and the change looks
  like it did nothing (this produced three identical "bisection" screenshots
  before anyone noticed). Build with `--rebuild`, and confirm the log shows 25
  `vcl` invocations.

## Performance context

The 98k-vertex benchmark scene went 12 → 50 FPS through: outcode early-out in
the EE clipper, static pools (no per-call heap), and finally exact per-package
frustum classification. The StaPip packager's per-submit `new[]`/`delete[]`
package arrays are pooled too (grow-only vectors in `StaPipBagPackager`;
callers must not free the result) — measured worth only ~2% of the partial
branch in PCSX2: the real cost of PARTIALLY_IN_FRUSTUM geometry is the
per-package bbox classification + EE clipping, which scale with vertex count
(see PROGRESS entry 79: a single detail-16 box near the camera = 9.2k verts =
~36 ms of EE; the fix was authoring-side detail, not the allocator).
**Classification itself was then rebuilt (PROGRESS entry 100)**: the frustum
planes are transformed into the bag's object space once per bag
(`CoreBBox::computeObjectSpacePlanes`) and every package/subpackage is
classified with the p-vertex/n-vertex AABB test on min/max corners
(`CoreBBox::frustumCheckAABB`) — no per-package corner transforms, no merged
8-corner boxes, and `clipFrustumCheck`'s duplicate zero-guard-band re-check
is gone. Plus a VU0 `vmini`/`vmax` min/max scan in
`CoreBBox(const Vec4*, count)` and `memcpy` fills in
`StaPipQBuffer::fillByCopy*`. Net: 47 → 73 FPS on the vsync-off 98k
benchmark, pixel-identical; the hidden `"clipping": "vu1"` mode hits 120 FPS
on the same scene now that classification is cheap. When touching
classification, mind the AABB invariant: every CoreBBox the packager sees is
axis-aligned with `vertices[0]`/`vertices[7]` as min/max — only the
matrix-transform constructor breaks that, and it must never feed the AABB
test. VU1 clipping is now the default; the EE clipper remains available as the
legacy compatibility mode. See docs/vu1-clipping.md.
- **`PARTIALLY_IN_FRUSTUM` does NOT mean "needs clipping", and treating it that
  way was worth 2.2 ms a frame** (docs/vu1-clipping.md). A package is classified
  against the VIEW frustum — the screen edge — while VU1 cuts against the near/far
  pair and an X/Y band at `VU1_CLIP_XY_BAND` (0.9) of w. The projection divides
  by `projectionScale` 4096, so the screen edge is at `width/4096` of w — **0.125**
  at 512 px (so **any EE-side world→screen projection is `px = W/2 + x/w·2048`,
  `py = H/2 + y/w·2048`, never `(x/w·0.5+0.5)·W` and never with a second y flip** —
  the matrix already carries the GS's downward y in its `data[5] = -h`, which is why
  `RendererCoreBlss::addBagSphere`, `Renderer3DUtility::convertVertices` and the
  shadow-map STs all just ADD `2048·y/w`. **This mistake has now been made twice, so
  suspect it wherever the EE places something from a world position**: the
  flashlight's count-rect scissor had the NDC form and sliced every mesh shadow flat
  at its rows until 1.65.0, and the god-rays / lens-flare sun (`updateSunFx` in the
  generated game) had the NDC form *and* the extra flip until 1.65.1 — measured on
  the dawn plaza of `examples/day-night`, a sun disc the 3D pipeline drew at
  (410, 127) of a 512×512 raster was reported at (275, 272), i.e. 8× closer to the
  screen centre and mirrored across it. Note also that a 2D SPRITE is not in that
  space at all: `RendererCore2D` authors sprites in the stock 512×448 layout and
  letterboxes it into the raster, so anything world-anchored drawn as a sprite must
  subtract `(getHeight() − 448) / 2` — 0 in the stock modes, 32 in Pal576i, 46 in
  HiDef1080i) — and the band is about SEVEN times that: a triangle may hang ~1590 px
  past either edge before anything is cut, and the GS scissor crops the raster
  (it acts during DDA, so unseen pixels cost no fill). So a package straddling the
  screen border typically crosses no VU clip plane at all, and it used to be split
  into thirds, `memcpy`-ed stream by stream and run through Sutherland-Hodgman with
  an empty plane mask. `StaPipBagPackage::guardBandOnly` (set by the packager,
  read by `StaPipCore::isGuardBandOnly`) routes it to **cull**, whole and by
  pointer. Measured on `examples/large-terrain`, 2922 paired frames: clip-routed
  packages 11 164 -> 2 127 per 50-frame window, qbuffer flushes 1 287 -> 756, work
  6.887 -> 4.670 ms (**1.475x**, CI [-2.258, -2.175]); the picture is unchanged
  (an A-arm and a B-arm boot came back byte-identical over four parked poses,
  while two boots of the SAME build did not — this fixture's chunk streaming is
  the noise floor, so ALWAYS capture a same-build control here).
  **The trap inside it, and the reason the mask is tested over EIGHT planes:** the
  cull programs' `fcand 0x3FFFF` covers all six clip flags of all three vertices,
  `z` against `+/-w` included, while the guard band's near constant is
  deliberately looser (`PlanesClipAlgorithm::clipMargin`). That leaves a thin
  shell in front of the near plane where the clipper draws a triangle the cull
  program would ADC away — a hole at point-blank range.
  `computeClipObjectSpacePlanes` therefore builds the six VU planes PLUS the exact
  near (`z <= w`) and far (`z >= -w`) pair at indices 6..7; those two are EE-only,
  never uploaded, and `clipPlaneMask` is masked back to six bits before VU1 sees
  it. If you add a plane here, decide first which side of that line it is on.
  Note the trade: the whole package is now submitted where the split would have
  dropped some thirds as OUTSIDE — ~7 % more triangles in 54 % fewer packages,
  because the cost on this pipeline is per PACKAGE (a DMA chain, a kick, a copy),
  not per triangle.
- **`StaPipTelemetry` finally has a reader: the `FTCLIP` line.** The counter block
  existed for a year with nothing calling `takeTelemetry()`. Under
  `TYRA_FRAME_PROFILE` the generated game now enables it and prints
  `cull=P/T clip=P/T guard=P/T out=... flush=... vuwait=...` once a second beside
  `FRAMETIME` (docs/profiling.md). Drain it EVERY frame — `takeTelemetry` clears
  as it reads, so a skipped frame is a lost frame.
- **The static packet structure walker is the safe first step before changing
  the packet language.** `TYRA_FRAME_PROFILE` enables
  `TYRA_STAPIP_PACKET_PROFILE`, which walks the completed DMA/VIF chain in
  `sendPacket` and prints per-producer `FTPKT` totals every 50 frames. A row is
  admissible only with `bad=0`; GIF/GS totals are derived from the selected VU1
  program and package count. Both counters and parser compile out by default.
  The 2026-09-22 physical capture found 765–826 A+D writes and 197–213 XGKICKs
  per garage frame. Aligning only each `BagArray` base to 128 bytes is a measured
  dead end: the 1,200-byte package stride loses alignment again and hardware
  work regressed 0.09–0.18 ms. Do not restore it without a package-owned packed
  stream. See docs/profiling.md and the Motor District packet-structure evidence.
- **`Info::getFps()` is NOT a clock you may add a constant to, and it was one
  for years.** It divided a hardcoded `15625.0` into a single frame's delta of
  **EE Timer 3**, which the kernel clocks from **H-BLNK** - i.e. it counts
  SCANLINES, so its rate is a property of the VIDEO MODE while the constant is
  PAL 576i's line rate. Measured on one fixture, one build, only `displayMode`
  moving: PAL 576i reads **15 626 Hz** and the formula was exact; progressive
  480p reads **31 470 Hz** and it printed **29.76 against a true 59.94**. Every
  progressive project read half its frame rate. It reads **COP0 `Count`** now
  (294.912 MHz, the rig's clock, mode-independent) over a stated 0.5 s window,
  returns a float, and has a twin - `getPresentedFps()`, counting buffer flips
  via `Info::countPresentedFrame()` in `RendererCoreGS::flipBuffers` - because
  frame extrapolation presents twice per loop and every counter in the engine
  was reporting only rendered frames. **The general rule: anything derived from
  T3 inherits the video mode; anything derived from COP0 does not.**
  docs/profiling.md, "The three frame rate counters".
- **`context ^ 1` IS A TWO-BUFFER EXPRESSION, and it presented BLACK frames**
  (FIXED 1.20.1; docs/frame-pacing.md, "The black-frame defect").
  `RendererCoreGS::allocateVramBuffers()` armed the display queue with
  `displayedBuffer = context ^ 1`, and that function runs a SECOND time in any
  game that re-lays the permanent region after boot - which today means every
  neural-upscaler game, because `blss.configure()` sizes the z buffer from the
  raster and goes through `RendererCore::rebuildPermanentBuffers()`. By then the
  ~2 s boot banner has flipped ~120 times, so `context` is wherever the
  three-buffer rotation left it; at 2, `context ^ 1` is **3** - one past
  `frameBuffers[]` - and `flipBuffers`' `3 - shown - finished` wraps in its `u8`
  cast, so the rotation drew and PRESENTED through `framebuffer_t`s read past
  the array. Symptom: one presented frame in three was a display buffer nothing
  ever drew (fully black, **no HUD either**, which is what rules out every
  theory about the composite - the HUD draws at full resolution after it).
  Needed BOTH features by construction: triple buffering to make 2 reachable,
  the upscaler to re-arm the queue after boot. Two lessons that outlive the fix:
  **any expression of the form "the other buffer" is a two-buffer expression**
  (a rebuild can also come back with FEWER buffers, leaving `context` naming one
  that is gone - clamped now), and `reallocateBuffers()` must re-present, since
  skipping `programDisplay()` skips the only write to `DISPFB` while the third
  buffer's address moves under it. **The instrument is the boot line**: `GS
  buffers: … x3, z …, drawing into N, showing M`, printed once per layout - a
  game that re-lays prints it twice and the second is the one that matters.

Measure with PCSX2's FPS display on the software renderer, 3+ samples, before
and after; pixel-compare screenshots to prove output is unchanged.

`StaPipCore` has a frame-local last-transform cache for consecutive TyraMVP
material bags. It reuses the MVP and object-space frustum planes only when the
model pointer, model-matrix contents and view-projection contents all match;
this content key is required because physics mutates matrices in place and
portal/split-screen passes switch cameras. `onFrameEnd()` invalidates it and
TyraMP bypasses it. The portal/mirror-free Aster PCSX2 fixture measured median
serialized Total 21.322 -> 19.172 ms and Objects 14.102 -> 12.425 ms over six
alternating boots, but the directly attributed Prepare counter moved only
1.375 -> 1.341 ms: treat the aggregate emulator delta as directional until the
same ELF pair is measured on a physical PS2.

Do not fuse already-finished uniform and geometry chains. Removing one chain's
END and byte-appending it with `packet2_add` stalled at the first gameplay frame
in PCSX2 because packet2's chain/TTE contract was not preserved. Rewriting the
aligned empty END as a real zero-QWC DMA NEXT to the intact geometry chain ran
and measured faster in PCSX2, but froze a physical PS2 on the first gameplay
frame in three fresh boots. The safe 1.86.4 route is to construct ONE native
packet from the beginning: leading FLUSHE, uniform unpacks, geometry commands,
then one END. Never jump between the separately allocated chains. This ran past
2100 hardware frames and returned a correct GS capture.

## Static submission on physical PS2 (1.78)

The 2026-09-27 per-bag A/B kept two small `sendObjectData` cuts: omit the
three spot quads when the light is inactive, and omit the shared clip block
unless the bag can enter a VU1 clip program. A project program override keeps
both uploads; direct calls to `sendObjectData` default to the old clip upload.
Mode 24 saved 0.04..0.13 ms of `work` over two hardware boots. Retaining copies
of each bag's uniform groups instead added 0.30..0.80 ms and was rejected;
do not transplant its DMA lifetime machinery into production for this fixture.
See docs/ee-submission-rearchitecture.md, "Round six".

`StaPipQBufferRenderer::sendObjectData` prepares uniforms without waiting for
the previous mesh, at the head of the current double-buffered geometry packet.
The first buffer flush appends to that packet instead of resetting it, writes
one END and submits once after the ordinary VIF1 wait. A wholly culled mesh may
replace the unsent packet. Never let a draw escape `render()` with pending
geometry that references stack MVP/light data, and keep the packet capacity at
least the worst-case uniform chain plus one 16-group qbuffer half. The 1.93
explicit scope additionally copies transient uniforms inline and requires
retained external streams; see the bounded batching contract below.

Every submitted combined or geometry-only packet uses the SDK's full D-cache
writeback because its REF streams may point outside packet storage. A trial
walking every REF with `SyncDCache` regressed a hardware render-cost capture
from about 58 to 79 ms; it was discarded. Measure cache policies on EE.

VU1 clipping references immutable source streams, like culling; legacy EE
clipping still copies into writable qbuffers. Coarse AABBs cover eight full
packages (24 one-third bounds), follow bboxVersion rebuilds, and only inherit
whole-IN/OUT decisions; partial groups keep exact child/guard-band tests.
The package-bbox cache uses a fixed 256-bucket hash index over buffer id and VU
package capacity. Buckets and per-entry collision links store vector indices,
not pointers: vector relocation stays safe, hits allocate nothing, and the
index is rebuilt only when expiry compacts storage. Keep `bboxVersion`, vertex
count, capacity and the 250-frame unused lifetime checks intact; together they
protect rewritten buffers, capacity variants and recycled addresses. The index
costs 1,024 bytes plus four bytes per retained entry on the 32-bit EE.
Wholly visible bags skip redundant package classification and, since 1.86.3,
point each qbuffer directly at the bag's contiguous source range instead of
constructing unused pooled package descriptors. Partial and EE-clip paths still
use packages and writable copy pools. Spatially coherent triangle order makes
the coarse level useful without altering triangle data. On portal/mirror-free
Aster this direct path was hardware-neutral across five settled captures
(Total 34.349 -> 34.342 ms, Objects 25.051 -> 24.951 ms) and ran beyond 3360
frames; describe it as removed work, not a proven FPS gain.

Since 1.86.4 the native combined first packet removes one VIF1 kick and one EE
wait per visible bag. Five settled physical Aster captures moved median DMA
submit 3.034 -> 2.029 ms, Dispatch 16.827 -> 15.544 ms and VU1 wait 5.847 ->
5.130 ms; Total stayed fill-bound near 34.3 ms. PCSX2 alone is not acceptance
for this path: the rejected NEXT variant was faster there and failed hardware.

`Math::sqrtNonNegative` uses EE `sqrt.s` only for known nonnegative squared
lengths. Do not substitute it for a general sqrt API with errno/domain behavior.
Render-cost telemetry includes both uniform and geometry VIF waits; counting
only the latter under-reports synchronization. The counters overlap stages.
See [profiling](../../../docs/profiling.md) and the Aster example for measurements.


### Bounded cross-bag submission batching (1.93)

`StaPipCore::beginSubmissionBatch()` / `endSubmissionBatch()` are an explicit
ownership scope. Generated callers may use them only around direct static bags
whose vertex, texture-coordinate, colour and normal streams remain alive and
unchanged through the next VIF1 synchronization. End submits asynchronously; it
is not a completion fence. Close the scope before view changes, GS operations,
render-cost drains or pipeline switches.

The packet stays one native contiguous chain. Every new bag retains
`FLUSHE -> inline uniforms -> geometry`; never join separately allocated packets
with DMA `NEXT`/`CALL`. MVP, light matrices/directions and single colours are
inline only for retained bags. Partial-frustum classification, VU1/EE clipping,
qbuffer copies, billboards and game-supplied program overrides are excluded.
Overrides have no bounded qbuffer writer ABI, so the built-in eight-qword
command bound cannot be assumed. Treat any installed override as a global
batching exclusion. `setOverride(slot, program)` does not require the program's
self-reported name to match `slot`, so querying the resolved program name can
miss the override; use the repository's cached any-override state.

Resident textures may batch only when both wrap axes are REPEAT. A texture miss,
upload, update, free or eviction invokes the active StaPip mutation barrier:
submit pending geometry and `align3D()` before VRAM contents or addresses
change. Track already-submitted textured batches too; `objectDataPending == false`
does not mean the GS finished sampling. Register this hook in `allocateOnUse`,
clear it only for the owning pipeline in `deallocateOnUse`, and drain readers
before clearing it.

Keep batching bounded to four direct bags of at most 15 VU packages each.
The physical-PS2 large-bag experiment reduced submissions but regressed garage
render-submission time from 37.286/43.546 ms to 38.264/44.580 ms. Packet build
added about 0.2 ms and the garage VIF1 DMA wait rose about 0.6 ms, with no capacity
split observed. Do not restore geometry-only packet continuations without a new
hardware hypothesis and gate. The final cached override flag and early eligibility gate passed the physical
four-pose gate: submission saved 0.95/1.14/0.37/0.34 ms. This is not evidence
of a whole-game FPS jump. See the report for the 240-eviction/12-switch stress
test and the full-asset image checks.

### The VIF1 submission queue (1.125.3)

`Vif1Queue` (`renderer/core/paths/path1/vif1_queue.{hpp,cpp}`,
`TYRA_VIF1_QUEUE`, on by default) lets StaPip keep up to four packets in flight
instead of waiting for the previous transfer before every send. Each packet is
still its own complete chain ending in END, and the EE starts the next one at
its next submit or wait. Physical PS2: `work` -0.50..-0.72 ms in the four
Motor District poses (docs/ee-submission-rearchitecture.md). Four rules any edit
must keep:

- **Every VIF1 user calls `Vif1Queue::drain()` before touching the channel**,
  and no longer calls `dma_channel_wait(DMA_CHANNEL_VIF1, 0)`. A plain channel
  wait can return between two queued chains and then start a chain under the
  queue. Every engine site and the generated game's `projClamp` barrier were
  converted, and a new sender must be too. In the 0 arm `drain()` IS the old
  wait, so code is written once.
- **"The other buffer" is gone, so stop writing `side ^ 1`, `sides 0 and 1`
  or `!context`.** Packet buffers and qbuffer copy-pool sides now number
  `kPacketCount` / `kPoolSides`. The one place that still said "0 or 1"
  (`deallocateDynamicData`'s pooled test) freed arrays the pool still owned,
  and the retained cache that reused that heap then fed VIF1 vertex floats as
  tags (`Unknown VifCmd 3f` in PCSX2). A chain validator walked in `sendPacket`
  (every CNT/REF payload against the UNPACK/DIRECT size its VIFcodes consume)
  found it in one boot. Build that validator again before debugging a VIF1
  error by reading code.
- **Anything a chain REFs must stay unchanged until that chain has run, which
  is now up to three packets later.** That is why `sendObjectData` copies the
  MVP, the light matrix and directions, and the single colour inline in queue
  mode (`kInlineUniforms`) instead of REF'ing renderer storage the next bag
  rewrites. It costs +0.23 ms of `prepare` at night. The copy pools are covered
  by the per-context sides and baked arenas by their two-frame graveyard. A new
  REF target needs the same answer.
- **The write-back is lazy** (`TYRA_VIF1_QUEUE_LAZY_FLUSH`, on, -0.26..-0.51 ms):
  `Vif1Queue::start` calls `FlushCache(0)` only for a chain submitted after the
  last write-back, which then covers everything queued behind it. So nothing
  may write a SUBMITTED chain or anything it references, which was already the
  rule. `start` must never run in an interrupt (FlushCache is a syscall), and a
  static_assert ties the two flags together. **Depth 8 measured worse than 4**
  (+0.19..+0.41 ms, all in `prepare`: more buffers and pool sides are more
  memory the EE touches), so do not deepen it without a new reason.
- **2D sprites ride VIF1 too** (`TYRA_2D_VIF1_DIRECT`, on, 1.126.1): once
  VU1 is up `RendererCore2D` appends each sprite's GIF packet to a VIF1 chain as
  `NOP` + `DIRECT`, opened by `FLUSHA`, and submits it through the queue instead
  of draining PATH1 and sending over PATH3 (work -0.37..-0.50 ms on a PS2). So
  **every GIF-channel send calls `path3Fence()` first**
  (`paths/path3/path3_fence.hpp`); it is free when no 2D is pending. A new PATH3
  sender that skips it can overtake queued sprites: an upload overwrites a
  texture they sample, or a CLAMP/ALPHA write changes their state. An OPEN 2D
  chain is submitted by the next `Vif1Queue::submit()`/`drain()` from anyone
  (`setOpenChainCloser`), and `endFrame` fences before the vsync wait, because
  with no interrupt nothing starts a queued chain while the EE sleeps there.
- **`endFrame` drains the 3D queue too, not only the 2D fence** (1.166.1).
  `path3Fence()` drains only in a frame that drew a sprite, so a scene with NO
  2D at all (no HUD, prompt or menu) left up to `kPacketCount - 1` chains
  queued and unstarted. The next frame's first submit started them - after
  the present, the draw-target switch and the clear had gone out on PATH3 - so
  the frame's last bags drew into the NEXT back buffer, under its sky and
  terrain. The backlog sustains itself (a submit starts at most one queued
  chain and adds one), so one GS-heavy frame - the terrain lightmap pass - set
  it for good. Opaque z-tested bags survive that (they win the z test against
  the terrain that follows); blended no-z-write ones vanish: **baked shadow
  decals and blob shadows invisible in examples/baked-shadows**, with every
  byte the decal bag sent and every VU1 memory word it left identical to a good
  frame. What found it was a PCSX2 GS dump walked per draw (pcsx2-capture.py's
  `GsWalker`): the decal's 858 kicks sat right after the next frame's
  `FRAME_1` write. **"Every byte matches but nothing shows" means look at WHEN
  the GS gets it, not what.** A new frame-boundary PATH3 sender must come after
  this drain.
- **`TYRA_VIF1_VALIDATE` is the instrument for a VIF1 desync** (0, never
  shipped; 1.169.1). It walks every chain the way the DMAC and VIF1 will -
  DMA tags, then the VIFcode stream they carry, with STCYCL and a half-eaten
  UNPACK carried across chain boundaries as the hardware carries them - and
  logs `VIF1CHECK` lines naming the sender. Queued chains are walked when they
  START (not when submitted, so a chain rewritten while it waited shows up),
  direct senders through `TYRA_VIF1_CHECK` before their
  `dma_channel_send_packet2`, and every chain is hashed again when it finishes
  (`RACE` = written while VIF1 was reading it). A `VIF1CHECK ok` heartbeat
  every 5000 chains proves it is running. **A new direct VIF1 sender must add
  a `TYRA_VIF1_CHECK`**, or the walker's model of the stream goes stale. The
  bad word PCSX2 reports is usually far downstream of the chain that broke the
  stream; this names the chain.
- **`TYRA_VIF1_QUEUE_HOLD` is a measurement probe, never a mode** (0): the
  queue only collects chains until the EE first waits, and `endFrame` logs the
  frame's VU1+GS time alone (`GPUHOLD us`). Run it with
  `TYRA_VIF1_QUEUE_DEPTH 80`. At 128 the extra packet buffers and pool sides
  threw `std::bad_alloc` on a console. Its `work` is meaningless (the frame is
  serialised on purpose). It measured the GPU at ~40% of the EE's time
  (docs/ee-submission-rearchitecture.md, "The GPU-only frame").
- **`TextureRepository` answers id -> texture from a cache**
  (`findLinked`, 1.126.2): 256 direct-mapped entries, valid for one
  `Texture::linkGeneration`. Every link and list change bumps that counter, so
  **change `Texture::links` only through `addLink`/`removeLink*`**. The vector
  is public, and a direct `push_back` would leave the cache answering from the
  old links. The uncached walk (every texture x its links, per sprite) was
  0.97 ms of an 85-sprite HUD on a PS2.
- **A bag's texture wrap is written in its own chain, never by draining**
  (`StaPipQBufferRenderer::setBagWrap`, 1.126.3): `FLUSH` plus `DIRECT` A+D
  `CLAMP_1` ahead of the bag's uniforms. The GS wrap cache
  (`currentTextureWrap`) follows when the packet is SUBMITTED, not when it is
  built, because an unsent packet (a culled bag) is thrown away with its write.
  Anything drawing over PATH3 that relies on the wrap must `align3D()` first,
  as every current consumer does. A queued write then lands before it. The old
  lazy drain cost the EE 1.28 ms in Motor District's garage night.
- **`Texture::residentHint`** remembers where the texture's entry sits in the
  resident list; `RendererCoreTexture::findAllocation`/`isResident` trust it
  only after checking the entry's id. Any new resident-list lookup should go
  through them, not through a fresh scan.
- **A retained block must not carry anything that depends on its POSITION in
  the packet** (1.127.1). The buffer header's `VU1_STAPIP_EMIT_STATE_FLAG`
  ("send the GS state again", set only when the program changed) does, so the
  replay re-flags it (`StaPipVU1Program::emitsStateFlag`, `kPackedCountWord`).
  Replaying a strip block captured mid-run right after an expanded clip LIST
  drew the strip as a triangle list: holes in roads, per camera, in PCSX2
  too. A new header word that depends on the previous buffer needs the same
  treatment. Symptom and bisection recipe: docs/roads.md, "Holes in the road".
- **`popEnvView` restores the frustum planes its push saved**; it no longer
  rebuilds them from the caller's camera (the shadow pass passed no `up`).
- **Object data is written by a fast path, not by packet2 calls**
  (1.127.2, `emitUnpack` in stapip_qbuffer_renderer.cpp). Per packet2
  open/close the cost was ~1.4 us a bag, the data itself little. Headers are
  produced once by packet2 into a scratch packet and cached per (VU address,
  length), so the bytes stay packet2's. Change a uniform block's address or
  length and a new header is made by itself; change packet2's layout
  conventions and the VIF-hash gate (docs/baked-stream-acceptance-gate.md) is
  how you prove identity. The cache holds 32 headers and asserts when full.
- **Code layout between two builds moves `bounds`/`prepare` by up to ~0.17 ms
  on the console.** The repeatability floor (two boots of one ELF) does not
  cover it. Read a change's delta in the brackets it touches.
- **A/B a game-code change with ONE ELF toggled at boot**, not two builds.
  Code layout moved `work` by ~0.4 ms between two builds of the generated game
  (docs/ee-submission-rearchitecture.md, "How to A/B a change to GAME code").
- **Light beams are two batched submissions per view** (1.127.4, generated
  game): coronas in one bag, cones in another, brightness in the vertex
  colours at FIX 128, one slot per call per frame (the chain REFs the arrays),
  and an EE frustum test per lamp so offscreen lamps do not turn the batch's
  packages into clip work.
- **Do NOT start chains from a DMAC interrupt on this engine**
  (`TYRA_VIF1_QUEUE_ISR`, default 0). PCSX2 ran it clean. A physical PS2 under
  ps2link took an EE exception twice, both times at the instruction right after
  `EIntr()`. First, `ExitHandler()` (`ei` inside the handler) let a nested
  interrupt corrupt the interrupted thread's `s0`. Then, without it, it was an
  instruction fetch at address 0 with `Status.EXL` set, i.e. inside the
  kernel's interrupt dispatch. **Read an EE exception taken with EXL set as "in
  an interrupt"**: EPC is not updated while EXL is set, so it names the
  interrupted main-thread instruction, not the fault. `symbolize EPC` then
  points at innocent code.

### What a VU1 cycle and a DMA cache flush actually cost (2026-09-15)

Two physical-PS2 experiments, both reverted, priced the next two candidate
directions. Full numbers and the reproduction recipe are in
[docs/vu1-and-dma-cache-cost.md](../../../docs/vu1-and-dma-cache-cost.md).

**VU1 arithmetic is worth 0.0768 ms of frame time per cycle per triangle** in the
Motor District garage view, and 97% of it surfaces as VIF1 DMA wait: adding twelve
measured cycles per triangle moved render submission 40.830 -> 41.752 ms and the
wait bucket 6.794 -> 7.688 ms. There is no slack, so arithmetic removed from a
program comes straight off the frame at the same rate. Read a program's real cost
out of the generated assembler - the lines between the loop label and the loop
branch in the native cache's `.o.vsm` are **cycles per triangle**, because every
static-pipeline loop processes three vertices per iteration. Under the shipped
`openvcl`: `cull_tc` 133, `cull_c` 130, `cull_tce` 109, `cull_td` 107,
`clip_tc` 269.

**AIM A VU1 EXPERIMENT AT THE PROGRAM THE SCENE ACTUALLY RUNS.** The first arm
instrumented `cull_td` and measured exactly zero, which reads as "VU1 is free"
and is nothing of the kind: a generated game attaches a lighting bag only to
dynamically lit objects, so ordinary static geometry has `lighting == nullptr`
and selects the COLOUR programs. `getCullProgramByParams(isLightingEnabled,
isTextureEnabled)` is the whole decision; check it before instrumenting anything.


### The spot-light gate, and the two facts it cost (1.94.0)

`CalculateTyraSpotLight` is 21 upper-pipe operations a vertex - 63 a triangle -
and it ran in every colour program on every mesh, lit or not. It is gated now on
the SIGN of `VU1_OPTIONS_ADDR.y`, which the EE sets from
`StaPipClipperSpot::enabled` (the same predicate `addSpotToColor` uses, so both
halves of the formula hang off one fact). Measured on `.o.vsm`, cycles per
triangle, unlit -> lit: `cull_c` 130 -> **72** / 130, `cull_tc` 133 -> **73** /
133, `clip_c` 230 -> **173** / 232, `clip_tc` 241 -> **184** / 243 (the clip rows
are the COLOUR path). Micro memory 1684 -> 1862 of 2042 (and ~1950 since
1.134.3's fog gate: `cull_tc` carries a third, fog-free unlit loop, entered when
VU1_OPTIONS_ADDR.z - the fog SCALE - reads 0 in its low 16 bits; the EE keeps a
real scale's low half non-zero, docs/vu1-and-dma-cache-cost.md "The fog gate"). Details in docs/flashlight.md, "The cone costs nothing
when nothing is lit". Four things generalise:

- **`VU1_OPTIONS_ADDR.y` IS THREE-STATE NOW** - `> 0` the shared clip image's
  peer path, `0` base, `< 0` base plus a live dynamic light. That was free
  because every reader of the lane only ever tested `> 0` against `<= 0`. Any
  new reader must keep that discipline, and anything that wants a THIRD fact in
  that lane has to widen the tests first.
- **A BRANCH IS A SCHEDULING BARRIER, AND THE CONSOLE PRICED IT.** The first
  shipped shape gated the spot INSIDE the loop. Four parked Motor District
  poses: garage day **-1.059 ms**, outer day -0.620, outer night -0.701 - and
  **garage night, the HEAVIEST pose, +1.264 ms**. At night the lamps are on, so
  nearly every mesh picks a dynamic light and takes the LIT path, where the
  branch cost 11 cycles a triangle of lost pairing (`cull_tc` 133 -> 144).
  25 090 triangles x 11 cycles predicts 0.93 ms against 1.26 measured, so the
  0.0768 ms rate converts well - what was missing was asking WHICH PATH the
  scene takes (~39% unlit in garage day, ~0% at night). Three shapes, `cull_tc`
  lit/unlit: gate per corner **154/91**, one gate before the first
  `MatrixMultiplyVertex` **144/81**, **two whole loops picked once per batch
  133/73**. The cull pair ships as two loops with the lit one byte-for-byte the
  original body - the strongest available guarantee that it cannot regress -
  and the clip pair keeps a branch but DUPLICATES the colour clamp instead of
  jumping into the middle of the lit block, which is +2 rather than +7.
  **Price the path that does NOT take your new branch, on the pose where it is
  the common one.** (A program carrying a project's own stage list keeps one
  loop and a per-corner gate: its body is far larger, and its stage slots must
  still see the vertex in the order they always did.)
- **THE RESIDENT SET IS NOT NEAR THE CEILING ANY MORE, whatever
  docs/toolchain-image.md still says - but it is tighter than it was.** (Update
  2026-09-26: 1944 words measured with nm before the VU1 audit, 1698 after - see
  docs/vu1-clipping.md "The resident set after the VU1 audit"; the billboard pair now
  rides in the headroom.) The
  shared clip images left real room: MEASURED at 1684 of 2042 words before this
  change (8 distinct images - 5 cull + 3 clip, since clip C/D and TC/TCE alias)
  and **1862 after**, 180 spare, nearly all of the growth being the two
  duplicated cull loops. The ~1988 figure on that page predates the shared-image
  work. Two rules: measure with `nm` on the built objects before designing
  around a headroom number, and do NOT trust `--vu-check`'s budget line for
  this - its upper bound is pessimistic by construction (it cannot know how VCL
  will pair instructions) and now reads `1102..2201 of 2042`, above a ceiling
  the real build clears by 180.
- **`--vu-check` COULD NOT SEE THE SPOT LIGHT AT ALL, and still passed.**
  `stageInput` filled the lights-direction block with random xyz and left every
  W at zero - and all three of `invRange2`, `cosCut2` and `invSoft` are Ws, so
  the macro's colour addend was exactly 0 in every trial and a program that ran
  it agreed with one that did not. Fixed (plausible constants plus a per-trial
  alternation of the gate lane), and the fix was FALSIFIED before being trusted:
  flipping one `ibgez` to `ibltz` in the handwritten `cull_c` now fails the
  check within three trials, where before it passed. **If you add a gate to a
  microprogram, prove the harness fails when the gate is inverted** - otherwise
  a green `--vu-check` says nothing about the branch you just wrote.

**`dma_channel_send_packet2(p, ch, true)` is `FlushCache(0)` - syscall 100, a
write-back invalidate of the entire 8 KiB data cache - then
`dma_channel_send_chain`.** At 131.65 submissions per garage-day frame the whole
bracket is 2.358 ms, 17.9 us per call, which bounds what removing it can save
(plus an unmeasured refill tax on the bag preparation that follows). Adding
redundant flushes is correctness-neutral and measures the marginal cost: 0.61 ms
for the first, 0.437 ms for each further one on an already-clean cache.

**Suppressing the flush hangs the console.** An arm passing `flush_cache = false`
wedged ps2link until a physical Reset. The memory the DMA must see coherently is
**the packet itself**, written by the EE into cached memory microseconds before
the send; static vertex arrays reached by `REF` tags were written at load time
and are long evicted. So an explicit-ownership redesign must give the packet
buffers - and the qbuffer copy pools, written between sends - an owner
(`P2_TYPE_UNCACHED` / `P2_TYPE_UNCACHED_ACCL`, or a hit-based write-back by
address), not simply drop the call.

**ps2sdk offers no cheap range write-back, and that is still not a reason to fork
it.** It is AFL-2.0, so a fork is permitted (this repo already vendors AFL-2.0
PS2SDK code in `tools/toolchain/bin2s`). But `SyncDCache` is not the range
operation its signature suggests: `_SyncDCache` loops over **all 128 cache
indices in both ways**, issuing `sync` before and after every `cache`
instruction, and only then compares tags against the range - which is exactly why
the earlier experiment that synchronised each DMA `REF` range separately came out
slower than the baseline. What the pipeline wants is about ten instructions and
exists in neither function. It remains the wrong lever anyway: the cost is
proportional to the NUMBER of submissions, so a retained-command redesign removes
most of it for free.

### The EE-submission bounding probes (2026-09-16) — two directions CAPPED

`TYRA_STAPIP_PROBE_*` in `stapip_probes.hpp`, all default **0** and none of it
ships (same zero-cost gate as `TYRA_STAPIP_ATTRIB` - `#ifndef NDEBUG` is NOT the
gate in this engine). Physical PS2, six hashed ELFs, 0.135 ms repeatability
floor. Full account:
`examples/vehicle-playground/authoring/ee-probes-2026-09-16/README.md` and
docs/ee-submission-rearchitecture.md.

- **Per-package frustum rejection PAYS FOR ITSELF: it buys 2.60 ms and the whole
  `checkFrustum` bracket costs 1.79 ms** (garage day, `work`). So any redesign of
  the static pipeline has to keep an equivalent visibility test, and 1.79 ms is
  the hard ceiling on anything that only makes classification cheaper. Most of
  what rejection buys is VU1, not EE: 1.09 of the 2.60 ms is VIF1 wait.
- **CLASSIFYING MORE COARSELY IS A NET LOSS - do not re-open it.** One
  classification per existing eight-package coarse group, reused by all eight
  with rejection and clip routing intact, measured **+4.59 ms** while adding
  FEWER triangles than the accept-all arm. A coarser box crosses more clip
  planes, so whole groups of eight take the CLIP route where one package would
  have, and clipping is the expensive one (`packet` +1.08 ms, flushes +26).
- **A "1/3-bbox part" is one third of a PACKAGE.** `StaPipBagPackagesBBox` splits
  a bag into `maxVertCount / 3`-vertex parts and a full package spans exactly
  three of them, so "classify per part instead of per package" is three tests
  where there is one, and parts are not shared between packages so nothing
  amortises. The coarse level that DOES amortise already exists: one box per 24
  parts = 8 packages, short-circuiting wholly-in and wholly-out groups.
- **An arm that forces `IN_FRUSTUM` without running the test is CORRUPT, not a
  probe.** It routes near-plane-crossing geometry to the cull programs, which do
  not clip. Map only the `OUTSIDE_FRUSTUM` verdict and leave
  `PARTIALLY_IN_FRUSTUM` alone - and cover the coarse test too, or most of the
  frame's rejections survive and the arm measures nothing.
- **`FlushCache` is worth 0.84 ms of the send bracket / 1.09 ms of work, half
  what was predicted** - and **dropping it CORRUPTS THE PICTURE even with the
  packet allocated `P2_TYPE_UNCACHED`** and the qbuffer copy pools still on the
  flushing path. 1 271 of 262 144 pixels, a 14-row band at the horizon. The
  same build that stays uncached and still calls `FlushCache` is BYTE-IDENTICAL
  to the control, which is what localises it to the flush and not to the
  allocation. So the packet is not the only thing being written back, or
  `FlushCache(0)` is also supplying an ordering barrier. **Unresolved - answer
  it before building anything that removes the flush.**
- **Uncached packets are SLOW: +7.55 ms.** `packet2` writes floats one at a time
  and an uncached store does not gather, so the chain costs seven times more to
  build than not flushing it saves.
- **`P2_TYPE_UNCACHED_ACCL` IS UNSAFE WITH THE STOCK ps2sdk BUILDER.**
  `packet2_vif_close_unpack_auto` does an `lbu` of byte 3 and an `sb` into byte 2
  of the open unpack VIFcode (disassembled from `ps2sdk/ee/lib/libpacket2.a`),
  and the chain helpers back-patch a DMA tag's QWC the same way. Under UCAB those
  go through the EE's 128-byte write-gather buffer - the read can see memory the
  buffer has not flushed, and a sub-word back-patch of an already-gathered block
  is undefined. That is a corrupt VIFcode, i.e. a hung VIF1, i.e. the wedge.
  `P2_TYPE_UNCACHED` has no write-gather buffer and is the safe arm.
- **`packet2_create` asserts `qwords % 4 == 0` for EITHER uncached type**, which
  no header says. `packetSize` is 784 today; keep `kWorstBagPacketSize *
  kSubmissionBatchSize` a multiple of 4 or an uncached packet traps at
  allocation.
- **A parked fixture cannot see one whole class of flush-removal bug**: a
  per-frame rebake that writes the SAME bytes every frame leaves stale lines
  indistinguishable from fresh ones. Re-run any flush experiment with
  `--keep-routes` before calling it correct.

### Retained static command data (1.96.0)

The static pipeline stops rebuilding, every frame, the DMA/VIF commands that did
not change. Full account: docs/retained-static-commands.md. Five things any edit
here must keep.

- **The block is CAPTURED, not re-derived.** `addBuffersDataToPacket` runs the
  ordinary builders on a miss and then memcpys the bytes they just wrote **out of
  the packet** into the entry. That is what makes the replay byte-identical by
  construction - for every program class, for strips and lists, and for a
  game-supplied program the engine knows nothing about. Do NOT "simplify" it into
  a struct that describes the packet format: that is a second description to keep
  in sync, and the reason this one cannot drift.
- **Copying finished DMA tags is legal because none of them names its own
  position.** A `CNT` tag counts the quadwords that follow it, a `REF` names an
  absolute address outside the packet, and with TTE the VIF codes ride in the
  tag's upper half. `NEXT` and `CALL` are the exception and the pipeline writes
  neither (see docs/static-submission-batching.md for what happened when one was
  tried).
- **The retained storage is EE-private and is NEVER referenced by DMA.** Its REF
  tags name the bag's own arrays exactly as before, so this adds no new
  DMA-lifetime exposure at all and the double-buffered qbuffer slot pool is
  untouched. Only the CULL route is retained: a clip buffer's count word carries
  a camera-dependent plane mask, and a copied/merged/strip-expanded buffer points
  into that pool, whose address is not a property of the bag.
- **The key is every input the block encodes** - stream pointers, count, package
  size, `bboxVersion`, the resolved VU1 program pointer, the prim state, the Z
  scale (`RendererCoreDepth::scale`, which a display-mode switch moves) and the
  single-colour/strip flags. If you add anything to what a package's commands
  contain, add it to the key in `beginRetainedBag` in the same edit. Two
  invalidations are unconditional because a pointer compare cannot see them: a
  pipeline teardown (`deallocateOnUse`) and a VU1 clipping-mode switch both clear
  the cache outright. Note what the key does not need: a recycled heap address
  with the same layout produces the same block, because the block carries
  addresses and counts and no vertex data.
- **The same capture-and-replay covers the clipping chain.** `addClipChain`'s
  fifteen quadwords - 52 float stores **per mesh** - depend only on the
  renderer's near/far pair and the guard band, so they are captured once.
  `init()` and `setVU1Clipping()` are the only places those inputs move and both
  drop the capture. Since 1.127.5 the capture is ALSO kept as a plain VIF
  stream (`clipBlockVif`: its CNT tags' DMA halves zeroed into VIF NOPs) and
  every bag REFs that one copy instead of copying it. It is rewritten only
  after `Vif1Queue::drain()`, because chains still in flight REF it - any new
  shared REF'd block must obey the same rule (docs/ee-submission-rearchitecture.md,
  "Round five").
- **`beginFrame`/`endFrame` sleep 0.5 ms each only while
  `RendererCore::setFrameYield(true)`** - the generated game sets it from
  `livedbg::attached()`. Off it is -1.05 ms a frame; a sleepless loop with the
  Live Debugger attached hung the console (SIF stuck) and nobody knows why yet
  (docs/backlog.md). Anything else that talks to host: every frame may need the
  same yield - test it attached, on hardware, for minutes.
- **2D sprites in the VIF1 chain cache GS state** (`TYRA_2D_CHAIN_FAST`,
  `RendererCore2D::renderIntoChain`): a sprite writes XYOFFSET/TEX1/ALPHA/
  TEX0 only when they differ from what the open chain last set, and
  `closeChain` restores the 3D XYOFFSET. Anything new that writes those GS
  registers mid-frame must close the chain first (path3Fence does) or the
  next sprite inherits the wrong state.
- **`RendererCore::getStallTotal()`** is a never-reset running total of the
  renderer's stall time (vsync / display buffer) beside `takeStallTicks()`,
  which resets. The frame-extrapolation gate and the profiling rig both take
  the resetting one, so a third reader (the interleaved-passes tuner,
  docs/interleaved-passes.md) takes differences of the total instead.

Counts: `StaPipCore::takeRetainedCommandHits/Builds/getRetainedCommandBytes`,
and a debug engine logs `STAPIPRET` every 300 frames (which makes a debug build
the only in-engine consumer of those counters - they reset on read).
`TYRA_STAPIP_RETAINED_COMMANDS = 0` restores the previous construction exactly
and is the A/B control arm. Measured in PCSX2 on the Motor District benchmark
fixture, three boots per arm: **18 `--capture-frame` images hash to one value**,
and garage day - the only pose not pinned to a vsync division - goes
27.889 -> 30.769 median FPS (35.86 -> 32.50 ms, **-3.36 ms**) against a 0.222 FPS
control spread and a **0.001 FPS same-build repeatability**; 76 % of the frame's
package command blocks replay (`retained=772 rebuilt=246, cache=106 KB`). Two
tuning facts came out of that run and are the reason the constants are what they
are: the first shape reserved 8 quadwords per package and never evicted, the cap
bound, the cache held geometry the camera had left, and it measured **1.35 FPS
slower** than the shipped 7-quadword + bounded-LRU one. **PCSX2 cannot price
this change fully**: it emulates no EE data cache, and the change trades
computing bytes for reading them out of a cold 128 KB arena, so an emulator
delta is an upper bound on the hardware saving and nothing more.

### The baked VIF stream (TYRA_STAPIP_BAKED_STREAM, default 1 since 1.117.1)

A wholly visible static bag's whole per-frame VIF1 command stream emitted once
and replayed by ONE DMA `REF` tag. Format, arithmetic and what verified:
docs/baked-vif-stream.md. It ships **on**; 0 is the control arm, and five things
any edit must keep.

- **A `REF` payload may contain NO DMA tags.** The DMAC does not interpret tags
  inside referenced data - it feeds every word of it to VIF1 as a VIFcode - so
  the baked block is a pure VIFcode stream: `STCYCL` + `UNPACK` followed
  **inline** by the data that unpack transfers, repeated, then `FLUSH` +
  `MSCAL`/`MSCNT`. That is not a new thing to ask of VIF1: with TTE a chain tag
  is 8 bytes of DMA tag plus 8 bytes of VIFcodes, so VIF1 already receives an
  unbroken WORD stream in which codes and data alternate with no relation to
  quadword boundaries - `packet2_utils_vu_open_unpack` + `packet2_add_float`
  (the `submissionBatchCandidate` branch of `sendObjectData`) is the shipping
  existence proof.
- **The block is TRANSCODED, never re-derived.** `bakeBlock` walks the chain
  fragment the ordinary writers just produced and turns each tag into ONE header
  quadword carrying that tag's own two VIFcodes **verbatim**, preceded by two
  VIF `NOP`s, followed by the quadwords the tag transferred. The NOPs go in
  FRONT - an `UNPACK` eats the words that immediately follow it, so trailing
  padding would be read as unpack data - and they keep every payload quadword
  aligned, which is what makes the payload a copy rather than a shift. Anything
  that is not `CNT` or `REF` refuses the bake. Same reasoning as
  StaPipRetainedCommands: no second description of the packet format to drift.
- **THE PROGRAM KICK IS A BAKE-TIME FACT, and that is what makes one `REF` per
  MESH possible.** `addBuffersDataToPacket` picks `MSCAL` or `MSCNT` off
  `lastProgramName`, which looks per-frame - but `StaPipCore::render` calls
  `clearLastProgramName()` **once per bag**, so package 0 always produced
  `MSCAL <program address>` and every later package `MSCNT`. The kick therefore
  lives inside the block and the program's micro-memory destination joins the
  key. If you ever stop clearing that per bag, this breaks silently.
- **A baked block IS live DMA memory**, unlike a retained one. It is written
  once, when built, and only read afterwards - never patched in place - and
  eviction may not free what the last submitted packet still names, so every
  free goes through a two-frame graveyard. And the arena is hand-aligned to 16
  bytes: a DMA tag's address field drops its low four bits, so a misaligned
  arena transfers from somewhere else, silently.
- **Only the DIRECT, wholly-visible cull route bakes**, and the run a single
  `REF` covers stops at the 16-group packet flush boundary. Both are deliberate:
  the direct route is the one whose packages are a fixed slice of the bag, and
  changing the flush cadence would move `packetFlushes`, which is one of the
  counters the acceptance gate pins. **That second reason is the spike's
  self-imposed limit, and it is where the prize is** - a longer run is a bigger
  saving and only a moved cadence lengthens runs. Lifting it requires a gate that
  is not built on counters: docs/baked-stream-acceptance-gate.md, which checks a
  canonical hash of the word stream VIF1 actually receives instead.
  `StaPipQBuffer::bakeIndex` is reset by
  `getBuffer()` for the same reason `retainIndex` is - a half flush covers
  buffers of SEVERAL bags, so a stale index would be read against another bag's
  arena.

- **IT IS WORTH 1.287 ms OF GARAGE-DAY `work` ON HARDWARE, against a 0.012 ms
  floor - a fifth of the 5.5-6.5 ms the plan budgeted.** Measured with NO
  instrument in either arm (no gate hash, no verify, no poison, no periodic
  report): a gate arm and a verify arm are correctness arms and neither may
  produce a millisecond. `total_ms` does not move in garage day at all - the
  saving goes into `present`, because the vsync rung is 10.42 ms away - but
  garage night stops juddering (43.9 ms averaged over a two/three-field
  alternation becomes a flat 39.959). Two reasons it is not bigger: only half the
  bags take the direct route (`dsDirectBags` 53.5 against `dsPartialBags` 59), and
  `prepare` RISES 0.315 ms, the same term that refuted mesh LOD 64.
- **THE EE PAYS PER PACKAGE, and the arithmetic closes twice.** Packet
  construction is 1.898 ms over 803.5 packages = **2.362 us a package**; replaying
  360 of them predicts 0.850 ms and 0.808 was measured. That is why badly packed
  geometry costs out of proportion - projected shadows and wheels run 22-25
  triangles a VU1 package against a strip's ~70, taking 16% of the frame's
  packages for 7.6% of its triangles.
- **THE OLD KEY DID NOT COVER WHAT THE BLOCK CONTAINS; `BagArray` is the fix.**
  It holds each array's POINTER plus `bboxVersion`, and `bboxVersion` is a
  statement about the bounding box, i.e. about POSITIONS. A caller that re-shades
  per-vertex COLOURS in place - which the Motor District does for its dynamic
  lights - changes what the block must contain without touching anything the key
  can see, and the baked stream then replays stale lighting. Measured:
  `TYRA_STAPIP_BAKED_VERIFY` mismatches 1438 times, all of them the colour-only
  class, all of them with the first differing quadword landing on the first
  COLOUR quadword. The RETAINED cache is immune because it stores the chain and
  its `REF`s still name the bag's own arrays, so a re-shade is followed at DMA
  time - the exposure belongs to the baked stream BECAUSE it inlines the payload.
  No gate leg could see this on a frozen fixture: once the camera stopped, the
  colours stopped. Generated mutable arrays now use `BagArray`, whose enforced
  mutation API stamps `contentVersion`; the baked key includes that stamp.
  The moving-route verifier checked 169,843 blocks with zero failures. See
  docs/bag-content-version.md and docs/baked-stream-acceptance-gate.md.
- **The two adversarial modes are how you find that class at all**, and they are
  not optional before turning this on. `TYRA_STAPIP_BAKED_VERIFY` never replays -
  it rebuilds every block with the ordinary writers and compares - so it needs no
  control arm and runs under `--keep-routes` with the traffic MOVING.
  `TYRA_STAPIP_BAKED_POISON` overwrites an evicted arena immediately instead of
  letting the two-frame graveyard hide it; paired with
  `TYRA_STAPIP_BAKED_BUDGET_QW` cut far below what the scene wants, it thrashes
  eviction and proves the DMA lifetime. Poison PASSES at 16 384 quadwords against
  1 541 KB wanted, with a byte-identical picture.

The cost is the part the plan page (docs/ee-submission-rearchitecture.md) did
not mention: inlining the payload stores every static vertex twice, ~49 bytes
per vertex for the textured per-vertex-colour class, and **nothing can free the
originals** - the bbox cacher, the clip route and the generated game all still
read them. `STAPIPBAKE` (behind `TYRA_STAPIP_BAKED_REPORT`, default 0) prints
the arena size and the per-frame DMA chain quadword count; that last counter is
compiled into BOTH arms, which is what makes the A/B readable.

The shipping flip was measured on a physical PAL PS2 on 2026-09-20, after the
content-version contract existed: in an 83-road-chunk carless district, three
synchronized captures per arm measured 18.776 -> 17.012 ms median total and
8.856 -> 7.769 ms procedural; EE memory rose 14.3 -> 15.7 MB, and 187,904
non-HUD capture pixels were identical. That is the hardware price that the old
"park at 0" commit was waiting for, not an emulator extrapolation.

**`STAPIPMISS` beside it answers WHY a bag rebuilt, and that question is the one
worth instrumenting.** A cache that never converges contaminates whatever is
measured next, and "it churns" is not actionable - the field that moved is. It
tallies one reason per invalidation (`bbox`, `prim`, `streams`, `program`,
`size`, `new`, `incomplete`) and records the largest bag that moved, by vertex
and package count, so a mesh can be named by its size rather than by a heap
address. Measured on the Motor District garage, held pose: **one**
`bboxVersion` bump and **two** prim-state collisions per frame, zero everywhere
else, costing 64 rebuilt packages because those three bags are 31 and 51
packages each - and at the outer-road pose, zero of everything with every drawn
direct bag replayed. Both mechanisms are known shapes: `bboxVersion` bumped
unconditionally is the defect docs/wheel-rebake-skip.md records, and a second
pass over one vertex array thrashes the single entry the cache holds per
(array, package size). Keep this counter when you touch the key; it is how the
next round avoids pricing a cache that is not working.

### Triangle strips for static geometry (1.95.0)

`StaPipBag::stripped` says the bag's `vertices` are a TRIANGLE STRIP. The whole
feature is **zero VU1 instructions** - no microprogram changed, micro memory is
still 1862 of 2042 words - because the per-vertex ADC judgement the cull
programs already write (`fcand 0x3FFFF` over the last three `clipw` results) is
exactly the triangle a strip vertex kicks. Numbers, format and the picture
comparison: docs/model-pipeline.md, "Triangle strips".

Five things any edit here must keep.

- **The GS primitive is per BUFFER, not per pipeline.** `StaPipQBuffer::stripped`
  is what `StaPipVU1Program::addStandardBufferDataToPacket` turns into
  `PRIM_TRIANGLE_STRIP`, on a COPY of the shared `prim_t`. It has to be
  per-buffer because a stripped bag's clip-routed packages are expanded back to
  lists and travel in the same flush as its stripped ones.
- **The runs ARE the packages.** A VU1 package is a contiguous slice of the
  bag's array, so the bake chops the strip into independent runs of exactly
  `packageSize` vertices (`meshstrip::kRun` = 72, the smallest size any static
  program class derives) and the submitter pins `packageSize` to that. Nothing
  at runtime repeats a two-vertex overlap; a package boundary simply cannot fall
  inside a strip. Every run length is a multiple of 3 (the vertex loops step by
  three), padded with a repeat of the last vertex - a degenerate triangle.
- **`renderStrippedPkgs` is a separate route and must stay one.** A stripped bag
  never reaches `renderSubpkgs`: its 1/3 subpackages would not be strips, and
  `fillByCopyMax`/`fillByCopy1By2` would fuse two of them into one buffer.
- **A package that genuinely crosses a clip plane is expanded to a LIST on the
  EE** (`StaPipQBuffer::fillByStripExpand`, into the double-buffered copy pool)
  and odd primitives MUST swap their first two vertices to preserve the strip's
  alternating winding. Without that swap the clipper receives inside-out odd
  triangles and near-plane geometry grows into giant textured wedges.
  and clipped exactly as before - `clip_*` and the EE clipper are both
  per-triangle over a list, and neither was touched. Chunked at the same
  triangle budget a list subpackage carries. At the garage-day pose this fired
  ZERO times; from inside a building, 29.5 packages a frame.
- **Anything that walks a bag's TRIANGLES has to read the run length.** In the
  fork that is nothing, because the microprograms do not; in the generated game
  it is `GeoPart::stripRun`, and the three flashlight receiver passes plus the
  portal exit clipper each step by ONE vertex inside a run and skip the triple
  that would span two runs. The portal clipper's OUTPUT is a list, so it clears
  `stripped` and the pin on its cached bag. Anything that walks VERTICES - the
  shading bake, env normals, `renderAtFloor`'s y-clamp copy, the coarse AABB -
  needs no change at all, which is most of the reason this was affordable.

Telemetry gained `packagesStrip`, `packagesStripExpanded` and
`verticesSubmitted` (counted where a buffer is packetised). **Triangle counts
are NOT comparable across the change**: a strip run of 72 reports 70 triangles
including its degenerate joins and padding, against a list package's 24 real
ones. Compare `verticesSubmitted`.

The `triangles*` fields are **GS primitives**, and that is the whole of what
they are. One surface reports 25 650 as a list and 38 427 as strips on the
garage-day pose - a **measured 1.498x, not a miscount**: the frame submits
11.3% fewer vertices and asks for about half as many more primitives, nearly
all zero-area. The runtime cannot recover the surface count (the degenerate
total depends on how the bake packed the runs and no package records it), so
the PRODUCERS log theirs instead - `ROADSTRIP`/`TERRAINSTRIP` in `bin/log.txt`,
degenerates dropped - and that is what an A/B across representations compares.
Two counters in `StaPipCore` are outright wrong for a strip and are **still
unfixed** (left alone because the submission path was being edited in
parallel): `recordGuardBandPackage` charges `package.size / 3` with no strip
branch, so `guard=` uses a different rule from the `cull=` it is a subset of;
and `recordOutsideBag` charges a whole bag `count - 2` when the bag is sliced
into `ceil(count / maxVertCount)` runs that are each their own strip,
over-counting by `2 * (packages - 1)`.

### The generated game's own grids (1.96.0)

Roads and terrain are stripped too, and they are where the geometry is - 93 150
road vertices against 13 176 in all the district's models. Neither goes through
`meshstrip`: a ribbon's and a heightfield's rows ARE the strip, and `buildRoads`
tessellates on the **EE at scene load**, where a weld hash plus a
six-orientation greedy walk is not affordable at all. Both keep the run
contract above exactly (72, multiples of 3, padded tails, two-vertex joins,
`stripped` + `packageSize` pinned - roads in `procFinishChunks`, terrain through
`pinPackageSize(pins, stripRun)`, which already had the parameter). Three
things to keep:

- **The strip must follow the grid's LONG axis, and for roads that axis
  changes.** A dense span is a row of lateral cells and strips ACROSS the road;
  a span the planar reduction COLLAPSED is one full-width quad, so a street of
  them is a grid one cell wide and many stations long and must strip ALONG the
  road. Taken laterally a collapsed span is 4 vertices plus a 2-vertex join
  against the list's 6 - exactly break-even, and three times the GS primitives
  with two thirds of them degenerate. That was measured, not guessed.
- **Which interleaving you pick decides which DIAGONAL splits each quad.** Both
  orders are legal strips; only one reproduces the list stitch's own cut. The
  wrong one is invisible in a vertex count and obvious on a crest.
- **Terrain strips only with a terrain MATERIAL.** The untextured fallback is a
  two-green checker and that colour belongs to the QUAD, while a strip vertex
  belongs to two - stripping it flattens the checker. With a material both
  colours are the same tint. Everything else on a terrain vertex (height,
  shade, ST, splat weight, the geomipmap edge snap) is a function of the grid
  coordinate and shares correctly; `emisCols` reads the same per-quad base, so
  it rides the same gate.

## Signed RGB SH and exact skin reuse (1.74.0)

`PipelineDirLightsBag::signedSH` defaults false. Both packet writers always
set ambient.w to 0 (classic) or -1 (SH); output alpha is unchanged. The macro
loads ambient.xyzw, uses w as the dot-product floor, then clamps the RGB sum
before clipping. SH uses identity directions and signed RGB axis coefficients.
Keep vugen.cpp, expanded shared clip C and generated as-is D/TD in sync; run
`--vu-check`, including its RGB numeric oracle, then rebuild the PS2 engine.
No extra packet qwords or probe bytes are used.

`SkelInstance::PartLod::skinSource` points to the first corner with bit-identical
position, normal, joints and weights. UV differences can share skinning; hard
normals cannot. Skin the first corner and copy its output with VU0 loads/stores,
without calling helpers that might clobber the running VU0 AABB. All render
vertices remain, with a four-byte index per corner. The temporary hash table
exists only during loading. Set `TYRA_SKEL_PROFILE` in skel_instance.hpp to 1
for per-instance COP0 pose/skin timings every 100 skins; keep it 0 when shipping.


### The slot pool is double-buffered (1.81.1) — the console-only sliver

The REF rule above has a second half that took a real PS2 to find: the
renderer's OWN copies are referenced too. `StaPipQBuffer::fillByCopyMax` /
`fillByCopy1By2` merge small in-frustum packages by copying them into a
per-slot pool (both clipping modes), `fillByCopy1By3` / `writeChunk` copy for
the EE clipper, the packet's REF tags point at the pool, and
`flushBuffers()` resets the slot indices the moment the packet is *sent*. The
next bag copied into slot 0 while slot 0 was still being read, and the DMA
picked up a vertex of the next object: a lamp's corona drew as a sliver to the
screen corner in 4 of 24 frames with Sony's `vcl` and up to 19 of 30 with
openvcl (its schedule only moves the window), and the EE clipper - which
copies everything - drew screen-sized slabs. PCSX2 completes a DMA before the
EE runs on and shows none of it. The pool now has two sides and
`StaPipQBufferRenderer::sendPacket()` flips the side with `context`
(`StaPipQBuffer::flipPoolSide`); the wait before that send is what makes the
side being written the finished one. **Do not "fix" this class with an
EE-side `dma_channel_wait` per bag: measured at -4 FPS.** Two cheap barriers
came with it: a `FLUSHE` at the head of the StaPip and DynPip uniform chains
(absolute-address unpacks of MVP/OPTIONS/clip planes while the previous batch
may still be running), and a VIF1 wait before the projected-shadow pass
rewrites its shared `projClamp` buffer. Story, fixture and bisection table:
docs/vu1-clipping.md, "Real hardware: the slot-pool race". Two lessons that
generalise: a hardware-only defect wants a **failure rate on a parked pose**,
never a single frame; and **bisect with barriers** (GS FINISH per bag, VIF
FLUSH per bag, VIF-stream-only FLUSH, EE wait at one site) before reading a
line of microcode - two days went into the clipper's assembler first, and it
was innocent.

### DMA REF lifetime (1.74.1)

`packet2_utils_vu_add_unpack_data` does NOT copy: ps2sdk emits a DMA REF to
the supplied pointer. Never pass a temporary/local array to asynchronous
submission. SH initially did this for mode-adjusted colours, causing lighting
flashes despite passing VU arithmetic tests. Both lighting senders now use
CNT/UNPACK with inline colour floats (four extra packet-storage qwords; the
same VU layout). DynPip waits before resetting its reusable packet; StaPip
keeps inline values in its double-buffered combined packet and does not reuse
that side until the intervening submission has completed. Before 1.93, StaPip allocated 185
qwords per side (57 for uniforms/barrier plus 128 for one 16-group half);
1.93 uses 784 qwords per side for bounded cross-bag submission; DynPip's uniform packet capacity is 24 qwords.

The 1.80 merge retains inline SH colour storage with deferred StaPip uniforms.
Since 1.86.4 that data shares the first geometry packet. It is safe to reset
because sendPacket waits for the prior VIF1 DMA before flipping contexts and
the other packet is used while the submitted one drains; DynPip retains its
own wait-before-reset contract.

### Missing resources can invalidate a performance comparison

Native compilation alone does not populate a missing .res-baked mirror.
PNG soft-error placeholders and skipped missing TMDLs can leave a game running
with much less work than the intended scene. Validate deployed asset hashes
and actual GS images, not just successful ELF linking or equal triangle counts
between two broken fixtures. The full-asset gate and September 14 correction
are recorded in docs/performance-hardware-recheck.md.

## Hardware timeline capture

Use tools/hardware-trace.py arm PROJECT before a boot, then export the complete
bin/hardware-trace.csv to HTML/Perfetto. The engine captures bounded RAM events
without new drains and writes after sampling. Scope totals overlap; VIF1 DMA
wait is not VU1 execution, and VIF/GIF snapshots are not utilization. Compare
unarmed/armed controls and reject dropped or stale events. See
docs/hardware-profiler.md for start-frame semantics and capture limits.

### Native hardware timeline (1.92)

`src/hardware_timeline.cpp` reads the same bounded CSV as the offline exporter.
Debugger > Hardware timeline arms the next boot and loads completed captures on
demand, with frame selection, zoom, raw marker tooltips and inclusive totals.
No browser, Python or extra debugger polling is required. Engine detail scopes
separate package creation/classification, qbuffer copies and packet construction.
See `docs/hardware-profiler.md`; use unarmed controls to rank performance.

### Full geometry and reflective prefixes can thrash bbox counts

The 2026-09-28 stationary night-entry probes found four fresh package-bbox
replacements per frame in Ravager/Pica, about 2.9 ms of EE recomputation.
Their base and coat bags share a vertex pointer and VU package size but use
different counts. The pointer/package-size cache key merges them; its count
validation then rebuilds the entry twice per car, every frame. This differs
from the older parked-view result with zero fresh allocations. A bounded
two-count-variant cache now preserves the coat in production. Keep
version-in-place invalidation and bound variants (dynamic particle counts
must not produce 250 frames of growing entries). A third count replaces
the least recently touched variant; expiry stays 250 frames. Canonical bounds,
changing counts, recycled-buffer versions and full/partial expiry passed on
physical PS2: 52,273 comparisons, zero mismatches. Deep-counter-off same-ELF
work drops 23.933–23.995 → 21.372 ms, still above the PAL budget. Raster and
dynamic-light suppression are diagnostic probes, not shipped quality cuts.
See `examples/vehicle-playground/authoring/night-entry-hardware-2026-09-28/fix/README.md`.

### Current chase view versus the older TyraX2 overlap estimate

The older GPU-hold sweep's 2.5–3.5 ms overlap estimate does not bound the
stationary night entry chase view: its camera doubles StaPip calls and submits
46,096 primitives including strip joins. Reprice GPU-hold/segments in that
view before promising a frame-pipeline gain. Dynamic scene-light and raster
suppression probes identify material costs without isolating exact VU1/GS
utilization. See `docs/ee-submission-rearchitecture.md`, "Stationary night
vehicle entry: what TyraX2 would and would not solve". The generated vehicle
HUD font prewarm uses existing normal evictable texture residency; it changes
no engine allocator or texture pinning rule.

Vehicle loop encoding: arbitrary project WAVs assigned to idle, high revs or
squeal are listed in optional `inc/vehicle_sound_loops.gen.txt`. Both shared
native-build.sh (Windows bridges through native-build.ps1) and the Docker
fragment in Runner encode these with -L, plus legacy *-loop.wav. Header byte 6
must match desired mode in both directions; mtime alone misses assigning or
removing a continuous role. Loop flags affect every use of a sample, so use a
separate file for a one-shot version. Source seam preparation remains authored.


Sound effect conversion (1.157.0): `wavconvert::soundIssue` requires canonical
mono PCM16/22050; import and Project > Sounds > Convert downmix too. Runner calls
`wavconvert::bakeSounds` AFTER texbake and BEFORE either build backend, preparing
`.res-baked/sfx` without modifying `res/sfx`. Both encoders read this mirror,
check cached APCM byte 5 for mono as well as byte 6 for loop intent, and preserve
the source path for role matching. A conversion error must fail the build.
Test stereo PCM16, PCM24, float, extended headers and an odd metadata chunk;
verify duration, source hashes, incremental mtime stability and ADPCM mono/loop
headers in BOTH backends. Decode the actual ADPCM and compare the waveform to
the converted WAV: header checks alone missed adpenc's corrupt stereo reader
(`fread(wave+i, 2, ...)` advances by one byte). Music conversion stays stereo
unless its own mono option is chosen.
