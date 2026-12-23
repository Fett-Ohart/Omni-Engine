---
name: tyra-testing
description: >
  How to build, run and VERIFY anything in this repo: compiling the editor
  (build.ps1 on Windows, build.sh on Linux and macOS), headless CLI project creation and
  game builds, checking code
  generation without a game build, full native or Docker-fallback e2e + PCSX2 (boot, emulog.txt,
  reliable screenshots, and DRIVING both the game's controller (`--pad`) and the
  EDITOR's own UI (`--ui-script`, clicking widgets BY NAME) unattended — neither
  needs window focus — plus synthetic keyboard/mouse via the bundled scripts, GDI
  on Windows, mutter's D-Bus APIs on Wayland), and audio verification.
  Use this skill EVERY time you need to test a change, run the editor, build a
  game, boot PCSX2, take a screenshot, PRESS A BUTTON / move the player / drive
  the emulator or the editor without a human, create a scratch project, or decide
  "how do I know this works?" — including before writing a commit message or
  claiming a change is verified. There is no unit-test suite in this repo; this
  skill is the testing story.
---

# Building, running and verifying

There is **no committed test suite** (no CTest, no test/ dir). Verification is layered: compile → codegen inspection → PCSX2 boot → visual/log/audio checks. Use the cheapest layer that exercises your change and state in the commit/PR which layer you reached ("verified in PCSX2" vs "compiles, needs a pad test by a human").

Detail lives in `references/` — see the index at the bottom. `PROGRESS 123` / "entry 123" citations point at the retired `PROGRESS.md` (in git history; recipe in `docs/backlog.md`); new work records itself in commit messages / PR bodies.

## Ground rules

- **If a clean test needs a hook that doesn't exist, ADD IT in the same change** (a setting instead of a constant, a `--flag`, a `TYRA_LOG` line). Ask "what makes this a file edit + one command?" An A/B that depends on hand-driven input is not an A/B (e.g. the Player's rotation X is the start pitch since 1.66.0, docs/player-start.md — that made the torch fixture a JSON edit).
- **Frozen-camera fixture** (every PCSX2 A/B of a rendering change): Player `walkSpeed: 0`, `lookSpeed: 0`, framing `position`, `rotation: [pitchDownDeg, headingDeg, 0]` (X = pitch, positive = down), `"keyboardMouse": false`, `displayMode: progressive`. `--build <dir> --run`, wait ~12 s, capture. Same frame every boot, no pad.
- **Short fixture paths outside the repo** (`%TEMP%\tyra-editor-test\<name>`, `~/tyra-projects/<name>`). PCSX2's host: loader fails on ELF paths > ~145 chars (black window, no `bin/log.txt`, `TLB Miss` spam); never boot from the session scratchpad.
- **Never kill PCSX2 / tyrax-editor / ps2client by name** — parallel worktree sessions and the owner use them. Select processes by the `-elf` / project on their command line.
- **Measure, don't eyeball**: count pixels/rows with PIL, read counters from logs, keep an idle/control capture beside every "it changed".
- Judge visuals in the PCSX2 **software renderer** (`Renderer = 13`, set with PCSX2 closed). PCSX2 is correctness evidence; GS-fill and EE-cache-sensitive timings need a console.

## The layers

| layer | what | cost |
|---|---|---|
| 0 | build the editor (`build.ps1` / `build.sh`) — also the warning-clean compile check of `src/` | seconds–1.5 min |
| 1 | headless CLI: `--new`, `--refresh-gen`, bakes, `--dump`, `--vu-check`, `--vehicle-check` | seconds |
| 2 | codegen inspection without a game build (`--new`/`--refresh-gen` + grep, host harnesses) | seconds |
| 3 | native (or `--docker`) game build + PCSX2 boot, `--pad`, `--capture-frame`, logs | 5 s–5 min + boot |

### Layer 0
```powershell
./build.ps1 [-Run|-Clean|-Dev]     # → build/tyrax-editor.exe   (-Dev: -O1 → build-dev/)
```
```bash
./setup.sh --deps                  # once on a bare Linux box (editor + game deps)
./build.sh [--run|--clean|--dev]   # → build/tyrax-editor
```
Never benchmark a Dev build or verify a bake with it (bakes take minutes at -O1). MinGW-w64 GCC only (MSVC dies with C2026). Deps live only in `deps.ps1` + `deps.sh` (pinned SHAs). Paired platform files change together. → `references/editor-build.md`.

### Engine change, PS2 must stay identical (the PC target's check)
An engine edit that should not change the PS2 at all (a portable `#else`, a `TYRA_PC` hook): build `vendor/tyra/engine` for PS2 from a clean copy before and after (`make -j4` with `PS2DEV`/`PS2SDK` from the toolchain on `PATH`, in a copy outside the repo so `obj/` and `bin/` stay out), then compare `objdump -d --no-show-raw-insn` per object with the address column stripped. Only `li a1,<line>` assert immediates may differ. The PC side: `cmake -S vendor/tyra/pc -B build-pc -DTYRA_PS2SDK=$PS2SDK && cmake --build build-pc -j`, run `tyra-pc-hello` from `build-pc/hello-res` under `xvfb-run` with `TYRA_PC_SCREENSHOT=out.png@240` (frames count from engine start; ~120 are the banner). A game made with the editor: `--build` it for PS2 first (bakes assets), then `cmake -S vendor/tyra/pc -B build-game -DTYRA_PS2SDK=$PS2SDK -DTYRA_PC_GAME=<project>` and run `tyra-pc-game` from `<project>/bin`; `TYRA_PC_BAGDUMP=<frame>` prints every draw's flags for that frame, `TYRA_PC_SAVE_DIR` moves the memory-card folders. Compare with PCSX2 frame-locked: `tools/pc-parity.sh <project> [frame]` builds both with `TYRAX_PARITY_FRAME`, takes the game's own screenshot of the same frame on each, checks the cameras match and diffs the pictures (`PARITY_IGNORE` for the HUD). It does not cover memory, frame time or VU1/GS behaviour: those stay PCSX2 checks. docs/pc-target.md. Long unattended runs: `TYRAX_SOAK=<seed|random>` writes `soak.log` (the PROFILE line, `SOAK min` once a minute, `SOAK CRASH` + backtrace, `SOAK HANG` from a 5 s watchdog); `TYRAX_SOAK_SELFTEST=hang|crash` proves those lines. Its MEM counts the PS2 way (PS2 ELF image + heap growth + stack), so compare growth, not the absolute value. docs/soak-runs.md. The Xbox side: `tools/xbox/setup.sh`, then `cmake -S vendor/tyra/xbox -B build-xbox -DCMAKE_TOOLCHAIN_FILE=$NXDK_DIR/share/toolchain-nxdk.cmake -DTYRA_PS2SDK_SRC=... -DTYRA_PBGL=...` makes `tyra-xbox-hello.iso`; boot it in xemu (flatpak `app.xemu.xemu`, BIOS dumped from your own console only, never in the repo). Headless: Xvfb + `LIBGL_ALWAYS_SOFTWARE=1`, a system D-Bus, `dbus-run-session -- flatpak run app.xemu.xemu -s`, a fresh libfatx HDD image per run; the game's log is `E:\tyrax-log.txt` (read the raw image); a controller: `[input.bindings] port1_driver = 'usb-xbox-gamepad'`, `port1 = 'keyboard'` near the top of `xemu.toml` (synthetic X key presses did not reach it under Xvfb); camera feeds/mirrors: build the texture-feeds and mirror-room examples with `-DTYRA_XBOX_GAME=<project>`; `-s` + a link map (`-map:`) and gdb on :1234 show where it is stuck or whether it reboot-loops (a failed assert reboots). Traps list: docs/xbox-target.md. Hard-drive install (docs/hdd-install.md): Xbox `-DTYRA_XBOX_INSTALL_SELFTEST=ON` and boot twice on one HDD image; PS2 builds the engine with `-DTYRA_PS2_HDD_INSTALL -DTYRA_PS2_HDD_INSTALL_SELFTEST` (a separate engine copy, `make ENGINEDIR=...`), the game with that define + `LIB += -lfileXio` in user.mk, `--export-iso`, a pfsshell-formatted `hdd.raw` (`initialize yes`) and PCSX2 `[DEV9/Hdd] HddEnable = true`. An installed ps2sdk's headers can clash with the PC stubs (`draw_prim_start`): use `-DTYRA_PS2SDK_SRC=<ps2sdk checkout>` then. docs/xbox-target.md.

### Layer 1 — CLI cheat sheet (`TYRAX` = `build\tyrax-editor.exe` / `build/tyrax-editor`; `TYRAX --help`)

| verb | purpose / key facts |
|---|---|
| `--new <name> <parentDir> [w] [d] [empty\|fpp\|thirdperson] [unitsPerMeter] [--no-terrain]` | complete project, no Docker; defaults 100x100, 1 u = 1 m, debug profile, Live Link on, preset `empty` |
| `--build <dir> [--run \| --run-ps2 [ip]] [--rebuild] [--docker]` | full build, streams log, real exit code; runs procedural + vehicle bakes (and GI/pre-lit auto-bakes when enabled) |
| `--build-ps3 <dir> [--rebuild]` | PS3 program in `<dir>/ps3/<name>/`: same bakes, no PS2 compile (`TYRAX_ASSETS_ONLY=1`), then `tools/ps3/build.sh`; run the `.self` in RPCS3 (docs/ps3-target.md) |
| `--build-xbox360 <dir> [--rebuild]` | Xbox 360 program in `<dir>/xbox360/<name>/`: same bakes, no PS2 compile, then `tools/xbox360/build.sh`; run `default.xex` in Xenia (docs/xbox360-target.md) |
| `--refresh-gen <dir>` | regenerate sources, no toolchain; runs model/anim/credits/vehicle/procedural bakes but **NOT texbake** (`.res-baked` stays stale) |
| `--resave <dir>` / `--migrate <dir>` | load+save round trip / backup + apply format migrations |
| `--bake-gi <dir> [--gpu]`, `--gi-gpu-check` | GI + probes; `giAutoBake` re-bakes STALE scenes in `--build` |
| `--bake-status <dir>` | read-only cache freshness; exit 3 = stale |
| `--bake-model-ao <dir> [--texbake]`, `--bake-prelit <dir> [scene]`, `--bake-object-light <dir> <object> [size] [rays]`, `--bake-shadows <dir>`, `--bake-particles <dir>`, `--bake-impostor <dir> <model.obj> <stem> 4\|8\|16 [--gpu]` | per-feature bakes |
| `--dump <dir>`, `--list-nodes`, `--dump-graph <dir> <obj> [scene]`, `--apply-graph <dir> <obj> <g.json> [scene] [--append]`, `--ai-graph ...`, `--add-ai-support <dir> [claude] [codex] [copilot]` | project / graph I/O, AI tooling |
| `--atlas-report <dir>`, `--batch-report <dir> [scene]`, `--road-crossings <dir> [scene]` | what atlasing/batching did and why; road crossings (exit 1 = orphaned junction override) |
| `--list-extensions <dir>`, `--new-extension <dir> <name>`, `--install-extension <dir> <folder>` | script extensions in `src/extensions` (docs/script-extensions.md); install = the fixture route for `extensions/essentials` |
| `--road-texture <dir> <name> [key=value ...]`, `--draw-road <dir> <scene> "x,z[,h] x,z ..." [preset]`, `--road-lanes <dir> [scene]`, `--export-iso <dir>` | road material generator, the Draw road tool headless, the traffic lane graph (exit 1 = a lane with no legal exit), ISO from a built `bin/` |
| `--import-model <dir> <model> [--split none\|top\|mesh] [--pivot ..] [--keep f] [--max-texture px] [--animated] [--no-static] [--textures dir] [--name stem] [--dry-run]` | the importer, headless |
| `--vu-check [engineDir]`, `--vu-list`, `--vu-emit`, `--vu-replay <dir>`, `--dump-vucap <dir> [--full] [--peek qw[,n]]` | VU1 host simulator / capture decode |
| `--vehicle-check` | drive-model property tests, exit 0 = pass |
| `--chat-prompt [dir]`, `--search-docs "<q>" [page]` | AI Assistant prompt / doc search (exit 1 = no match) |
| `--pad <dir> "<script>"` (or `--file`/`--stdin`) | drive the RUNNING game's pad, no focus |
| `--ui-script [dir] "<script>"` (or `--file`/`--stdin`) | drive the EDITOR's UI by widget name, no focus |
| `--record <dir> <out.tyrarep> --pad ".." [--seconds s]`, `--replay <dir> <file>` (0 same / 3 diverged / 1 error), `--replay-dump <file> [a b]` | input recording as a regression test |
| `--capture-frame <dir> [-o out.png] [--alpha a.png] [--timeout s]` | the game's own screenshot (works over ps2link) |
| `--dump-vuframe <dir> [--capture] [--full] [--camera] [-o out.png] [--flip-y]` | the geometry of one whole frame (`bin/vuframe.bin`): runs / triangles / off-screen counts summed by render stage and object (`--full`: per flush) + a wireframe PNG; `--capture` asks the running game first; `--camera` prints the frame's eye + view direction (yaw/pitch for a Player object) - stand a frozen fixture exactly where a console run stood |
| `--profile-frame <dir> [-o report.csv]` | synchronized render costs |
| `--debug-state [--verbose] [dir]` | what is being debugged on this machine right now |
| `--symbolize <dir> 0x...`, `--audit-release <dir>` | addr2line on `bin/<name>.elf.sym`; prove a release ELF is devkit-free (exit 1 = leaked) |
| `<dir \| project.tyra>` | open the GUI |

`--build`, `--resave`, `--refresh-gen`, `--apply-graph`, `--ai-graph` refuse a project with pending registered migrations (exit 1).

### Layer 2
- `--new` writes every generated file; `--refresh-gen` refreshes an existing project. Grep `inc/scene_data.hpp`, `inc/*.gen.hpp`, `src/gen/*`.
- `.gen.*` + `scene_data.hpp` are always rewritten; `terrain_game.cpp`/`controls.hpp`/`script.hpp` only while their marker line is intact (user-owned otherwise).
- Edit `<name>.tyra` directly to shape a fixture (source of truth). Checked-in examples' generated files drift — regenerate before diffing.
- Host harnesses (pure modules, `App` privates, sessions, menus, strips…): `references/host-harnesses.md`.
Needs `scoop install mingw cmake ninja` (Windows) or `./setup.sh --deps`
(Linux — apt/dnf/pacman/zypper, the lists live in deps.sh). **The Windows
compiler is MinGW-w64 GCC; MSVC is not a supported target and no flag makes it
one** — `src/templates.cpp` holds the PS2 templates as raw string literals far
past MSVC's hard 16380-byte cap per literal, so Visual Studio's default
`x64-Debug` CMake preset dies with a wall of *C2026 string too big* (plus
C2589/C2660 in `wire.cpp`, where `windows.h`'s `min` macro eats `std::min`).
Report of that error means "you configured with the wrong kit", not a code bug.
build.sh checks
the tools and the pkg-config headers up front, names the exact install command
for the distro it is on, and refuses to configure rather than failing later
inside cmake. This is also the compile check for everything under `src/` —
warnings matter, the build is expected to be clean.

**Only one platform's compiler runs at a time, so a cross-platform change is
only half-checked until the other side builds too.** Anything touching
`src/platform.*`, `wire.cpp`, the Runner, CMakeLists **or any of the paired
build scripts** needs a build on both, or say so in the commit. The pairs that
must move together — `deps.ps1`/`deps.sh`, `setup.ps1`/`setup.sh`,
`build.ps1`/`build.sh`, the `if(WIN32)`/`else()` halves of CMakeLists, the
`#ifdef _WIN32`/`#else` halves of `platform.cpp` — are listed in
tyra-editor-dev ("Platform parity"). Editing one side only is the single most
repeated way a change lands broken on the platform its author doesn't use.

**On Windows, `build` is `build.cmd`.** PATHEXT resolves `.CMD` before `.PS1`,
so the bare command runs the wrapper, which just calls `build.ps1`. That is a
deliberate one-line delegation now — it used to be a full cmd translation with
its OWN four-entry dependency list, which is how a tree that built fine on
Linux died on Windows with `fatal error: miniaudio.h: No such file or
directory`: the guard that fetches missing dependencies was in `build.ps1`, and
`build.ps1` was not what ran (PROGRESS 214). When a Windows build fails on a
missing `vendor/` header, check WHICH script ran before suspecting the code.

**Third-party dependencies live in exactly one list per platform: `deps.ps1`
and `deps.sh`.** `setup.ps1`/`setup.sh` fetch from them and `build.ps1`/
`build.sh` probe them before configuring, so adding a dependency **to both** is
all it takes — the build guard picks it up for free and fetches it on the
next build. Add one anywhere else, or to only one of the two, and you recreate
the bug this arrangement exists to prevent: the lists used to drift, and a
worktree that predated a new dependency reached cmake with the sources missing.

Each entry is fetched at a **pinned commit**, not a branch (`git init` + `git
fetch --depth 1 <url> <sha>`, since `git clone --branch` refuses a SHA), with a
fallback to our mirror fork. This is what makes a build reproducible, so when
you are chasing "it worked yesterday", `git -C vendor/<dep> rev-parse HEAD`
should always equal the SHA in `deps.sh` — if it does not, that checkout
predates the pinning and is stale. Fix it by deleting the directory and
re-running setup, not by pulling in it.

So when a build dies with **`Cannot find source file: vendor/<something>`**
(usually followed by `No SOURCES given to target: tyrax-editor`), it is not a
corrupt checkout — that path simply isn't on disk yet. The build script
normally fixes it by itself; run `./setup.ps1` / `./setup.sh` directly if you
want the fetch without a build. The same applies after merging a branch that
added a dependency: the merge brings the CMake reference, not the clone. Probes
are real source files, so a half-finished clone reports as missing rather than
sneaking through — delete the directory and re-run setup when the guard says a
probe is still absent after a fetch.

## Layer 1 — headless CLI (no GUI needed)

(`build\tyrax-editor.exe` on Windows, `build/tyrax-editor` on Linux — written
`TYRAX` below.)

```
TYRAX --new <name> <parentDir> [width] [depth] [empty|fpp|thirdperson] [unitsPerMeter] [--no-terrain]
TYRAX --build <projectDir> [--run] [--rebuild]   # exit code 0 = success
TYRAX --resave <projectDir>          # load + save, no Docker
TYRAX --refresh-gen <projectDir>     # regen sources, no Docker
TYRAX --bake-gi <projectDir>         # bake global illumination, no Docker
TYRAX --dump <projectDir>            # JSON project summary
TYRAX --dump-graph <projectDir> <object> [scene]
TYRAX --apply-graph <projectDir> <object> <g.json> [scene] [--append]
TYRAX --pad <projectDir> "<script>"  # drive the RUNNING game's pad, no focus
TYRAX --ui-script [projectDir] "<script>"  # drive the EDITOR's own UI, no focus
TYRAX <projectDir|project.tyra>      # open GUI on a project
```

- `--new` scaffolds a complete game project (all generated sources, Makefile,
  docker-compose.yml) **without Docker** — instant way to get a fixture. `fpp` seeds a
  single Player entity in walk mode and `thirdperson` the same entity in
  third-person mode (both generate the SAME game sources — the mode is a
  per-object property); `empty` is an orbit-camera scene with no objects. The
  preset is the project's permanent `template` field, so it is also the way to
  fixture either game template — the editor deliberately offers no way to
  switch afterwards.
  Defaults match the *New Project* dialog: 100x100 terrain, 1 unit = 1 m, the
  **debug** profile with Live Link on, USB keyboard & mouse off — except the
  preset, which stays `empty` here while the dialog starts on `fpp`. It echoes the
  terrain size and world scale, so `--new` + a grep over the `.tyra` is the
  cheapest check that a new-project default landed (a fixture that needs the
  old release-profile behavior has to set it explicitly).
  **`--no-terrain`** (accepted anywhere among the optional arguments) scaffolds a
  scene with no ground at all (docs/terrain.md) — the fixture for the void-floor
  behavior, and the fast way to check the terrain-less codegen: the `.tyra` gets
  `"enabled": false` and `inc/scene_data.hpp` reads `TERRAIN_ENABLEDS = {false}`
  with `TERRAIN_TEXTURES = {-1}`. Verifying it in PCSX2 needs a floor object in
  the scene, or the player falls at boot — which is the feature, not a bug.
- `--build` streams the whole Docker build log to stdout and returns a real
  exit code — the backbone of scripted e2e runs.
- `--bake-gi` runs the whole global-illumination bake for every scene
  (docs/global-illumination.md) into `.res-baked/gi/` and then refreshes the
  generated files, so the probe table and the lightmap flags follow - **no
  Docker, no GUI**. It is the headless twin of the *Global illumination*
  tab in *Tools > Ambience Editor* and the only practical way to verify GI in a script: bake,
  grep `inc/ao_data.gen.hpp` for `SCENE_AO_ATLAS_GIS`/`SCENE_AO_MAP_GIS` (1 =
  the scene shipped GI), check `inc/probe_data.gen.hpp` has a
  `SCENE_PROBE_GRIDS` entry, then `--build --run` and A/B the screenshot
  against the same project with `"giEnabled": false` in its `.tyra`. Two
  traps worth knowing: the bake is NEVER part of a build (a build only READS
  the cache), so a change to the scene silently falls it back to the pre-GI
  lighting until you re-bake; and it prints per scene how long it took plus
  the atlas/terrain/probe dimensions, which is the fastest sanity check that
  it saw any geometry at all (`atlas 0` means no eligible receivers).
- `--resave` loads a project and writes the `.tyra` (+ heights) straight back
  out — **no Docker**. Because `project::load` runs every format migration,
  this is the clean way to test/round-trip a `.tyra`-format change headlessly:
  strip/alter a field, `--resave`, and inspect the rewritten file. Also the
  one-shot batch-migration tool for existing projects.
- `--refresh-gen` runs `project::refreshGenerated` directly — the clean way to
  check codegen without Docker (supersedes the "run --build and let it fail"
  trick below, which still works). **It does NOT run `texbake`**, so nothing
  under `.res-baked/` is rebuilt: quantized textures, atlas pages, the terrain
  AO map and the scene lightmap atlas all stay as the last `--build` left them.
  Comparing a baked image after a `--refresh-gen` compares a stale file against
  itself and silently "proves" that your change did nothing — use `--build`
  whenever the thing you are measuring is an asset. It also runs the **asset bakes that live
  inside refreshGenerated**: animated models into `res/models/*.tskl` and
  static ones into `res/models/*.tmdl` (docs/model-pipeline.md), each printing
  its problems as `[anim bake]` / `[model bake]` lines on stdout, plus the
  **credits page strips** (docs/credits.md) into `res/credits/<roll>-<k>.png` -
  so a roll's typography and page count are checkable with no Docker and no GUI:
  refresh, stitch the pages back into one image and look at it, and read
  `CREDITS_PAGE_TOTAL` / `contentH` out of `inc/credits_data.gen.hpp`. So a model
  format / LOD change is verifiable headlessly: refresh, then read the file's
  bytes (a few lines of Python on the layout in `src/tmdl.hpp` /
  `glbparser.cpp` tell you the tier vertex counts). Note the texture bake
  (`.res-baked`, which decides what actually ships) runs in `--build`, not
  here. `--dump` / `--dump-graph` / `--apply-graph`
  are machine-readable project I/O (apply validates node types + link pin
  rules and saves) — handy for scripted graph fixtures; `--ai-graph` runs the
  whole AI generation (docs/ai-tools.md). To e2e-test the AI pipeline without
  a real backend, put a stub `claude.cmd` on PATH that swallows stdin
  (`findstr /r ".*" > nul`) and echoes a graph JSON — the Generator, parser,
  append-merge and save all exercise for real (see PROGRESS 65).
- Both `--build` and `--refresh-gen` also run the **procedural bake** first
  (`procbake::bakeAll` - docs/procedural-generation.md): stale Procedural
  volumes are baked into their chunk meshes and the project is saved, printing
  `procedural: baked N volume(s) -> ...`. So a headless build of a project with
  a procedural volume MUTATES the `.tyra` (the chunk objects are real scene
  objects) - expect that diff, and use it: the fastest way to test a graph
  change is `--refresh-gen` + grep `inc/scene_data.hpp` for the
  `<volume>#<asset>-x<i>z<j>` chunk objects. The graph model itself is
  harness-testable (procgraph/procgen/procbake link without GUI, GL or
  templates.cpp - see PROGRESS 171 for the property list that caught three real
  bugs).
- Create scratch projects in a **short** path outside the repo — the
  convention is `%TEMP%\tyra-editor-test\<name>`. Do NOT use the session
  scratchpad for anything that will boot in PCSX2: its path is ~180+ chars
  and PS2 `loadelf` truncates long `host:` ELF paths (emulog shows a mangled
  `secname ...`), crashing to a null PC before the Tyra banner — which looks
  exactly like an engine bug and is not one.

### Verifying a disc image (`--export-fdvdb`, `Export PS2 ISO`)

Disc images are the one thing in this repo you can verify **better than PCSX2
can**, because Linux mounts both of the filesystems a hybrid disc carries:

```bash
sudo mount -t udf     -o loop,ro <name>-fdvdb.iso /mnt/x   # what the PS2 DVD Player reads
sudo mount -t iso9660 -o loop,ro <name>-fdvdb.iso /mnt/x   # what the game reads via cdrom0:
```

Then `find /mnt/x` and `cmp` the files against `bin/`. Do this — a hand-written
structural validator is **not** a substitute. When `udf.cpp` was first written
every descriptor tag, checksum and CRC validated and a 274-check validator
passed clean, while the kernel refused the image outright (`dmesg`: *"No fileset
found"*) because in-partition tags carried absolute sectors instead of
partition-relative blocks. `dmesg` after a failed mount is the most useful
error message available at this layer.

`--export-fdvdb` needs no Docker and no real build: fabricate `bin/` (an ELF
plus a few blobs) and a stand-in FreeDVDBoot folder holding
`VIDEO_TS/VIDEO_TS.IFO` + `VTS_01_0.IFO`, and the exporter runs end to end.
The ELF must be a **real** ELF — the exporter parses its program headers to
decide whether the disc boots the game directly or chainloads through
uLaunchELF. Test **both** arms: a small ELF (direct) and a real built game
(chainload — every Tyra ELF lands on the loader, so a fabricated small ELF
alone would never exercise the path users actually get). A fixture folder
therefore needs `VTS_02_0.IFO` too, standing in for uLaunchELF.

What this layer still cannot answer: whether the exploit actually **fires**.
PCSX2 does not emulate the DVD Player, so a real console is the only judge —
say so plainly rather than implying the feature is proven
([docs/freedvdboot.md](../../../docs/freedvdboot.md)).

## Layer 2 — codegen checks without Docker

Most features live or die in the generated code, and you can inspect it
without building:

- `--new` writes every generated file; grep them for your new constants/logic.
- For an **existing** project, `project::refreshGenerated()` runs at the very
  start of `--build`, *before* Docker is contacted — so even with Docker
  stopped, a failed `--build` still refreshes `inc/scene_data.hpp`,
  `src/gen/flow_graph.gen.cpp`, etc. for inspection. There is no
  `--no-docker` flag; the expected outcome is "Failed to start docker
  container..." + exit code 1 with fresh generated files on disk.
- When inspecting, remember the ownership split (see tyra-editor-dev): `.gen.*`
  files and `scene_data.hpp` are always rewritten — trust them after a refresh;
  `terrain_game.cpp` / `controls.hpp` / `script.hpp` regenerate only while their
  marker line is intact, so a stale-looking file there may be user-owned by
  design, not a codegen bug.
- To test a specific graph/scene shape, edit the project's `<name>.tyra` file
  directly (it is the source of truth; the editor tolerates external edits and
  discards the stale undo history in `<name>.history`), then refresh and inspect.
- `examples/script-demo/` is a checked-in generated project — a useful diff
  baseline, but only as fresh as its last regeneration. If codegen changed
  since, regenerate the sample first (its files drift silently); don't treat a
  stale copy as ground truth.

Past features were verified with throwaway "codegen harnesses" — a scratch
`main()` that builds a `Project` in code, calls `templates::generate()` and
asserts on the emitted strings. This works because `project.cpp`,
`templates.cpp` and `json.cpp` have no ImGui/GLFW dependency — they link into a
tiny host harness without the GUI. Fine pattern; keep such harnesses in the
scratchpad, not the repo.

**`App`'s own private methods are reachable from such a harness too**, which is
the difference between testing a copy of the logic and testing the shipped
function. Link every `build/CMakeFiles/tyrax-editor.dir/**/*.o` except
`main.cpp.o` (plus `libimgui.a`, glfw and `-ldl -lrt -lm -lGLX -lOpenGL
-lpthread`, `-no-pie`), and reach the members with `#define private public`
before `#include "app.hpp"`. Two rules make it work: include **every header
app.hpp includes first, normally**, so the macro only ever reaches app.hpp's own
body (libstdc++'s `<sstream>` fails to compile otherwise — *redeclared with
different access*), and neutralise whatever pulls in GL. For the Material
Editor that is `matEdPaintW_ = 0`, which makes `matEdRegenLayer` /
`matEdComposite` / `matEdSavePaintTarget` early-return, so a real
`matEdSavePreset` → file → `matEdApplyPreset` round trip runs **with no GL
context at all** (PROGRESS 223). What it cannot cover is the panel around the
call — say so rather than implying a click-through happened.

**Collaboration sessions are headless-testable the same way**: `session.cpp` +
`wire.cpp` have no GUI dependency, so a harness can run a host `Session` and a
client `Session` **in one process over 127.0.0.1 with real sockets** (drain
`drainEvents()` in a sleep loop) to test join/transfer/cache/kick/refresh, and
drive `session::diffModel`/`applyEdit` directly on two `Project` replicas for
convergence property tests (random concurrent edits + the host relay rule →
assert byte-identical serializations; that test caught two real divergence
bugs). Link the same .obj set as the model harness plus `session`, `wire`, `platform`,
and `-lws2_32` on Windows (`-pthread` elsewhere; `wire.cpp` needs no extra
library on Linux). For the interactive layer, run **two editor instances on one
machine** (the second without a project), host from A, join from B at
`127.0.0.1` — loopback is not blocked by Windows Firewall even when the LAN
prompt was declined.

## Layer 3 — full e2e: Docker build + PCSX2 boot

Prerequisites: Docker **running** (Docker Desktop on Windows, `docker` + the
compose plugin on Linux) and PCSX2 with a BIOS configured — auto-detected in
`Program Files\PCSX2`, or on Linux from PATH / flatpak / an AppImage under
`~/Applications` or `~/Downloads`. Anything else: set the path in
*Edit > Preferences*.

### Layer 3
```
TYRAX --build <projectDir> --run
```
Refresh → provision PS2DEV/VU tools → sync engine, rebuild `libtyra` if changed → rsync → `make -j` → `adpenc` sfx → sync `bin/` → close PCSX2 instances running THIS ELF → force `HostFs = true` → launch. First build downloads PS2DEV v2.0.0 (minutes); then seconds. Measure a build by what it recompiled (`grep -c 'elf-g++ .* -c -o'`; no-change build = 0). → `references/e2e-pcsx2.md`.

## Reading results

- **`bin/log.txt`** (host: fs): `TYRA_LOG` output + assertion dump between `======= TYRA =======` and `================`. Grep it; a failed assert halts quietly with the last frame up. Feature counters (`VRAMSTAT`, `FTCLIP`, `VEHCONTACT`, `ROADSTRIP`, `Replay:`, …) land here.
- **emulog.txt** (beside PCSX2.ini, `logs/`): success = `ELF <path> is executing`. **`TYRA_LOG`/EE printf never lands here.** Stops after `ELF Loading:` = path too long; `Denying access`/`Failed to read ELF` = relative `-elf`.
- **ps2link**: no `bin/log.txt`; the log is the `[ps2] …` lines (Output panel / `--run-ps2` stdout). Games built before 2026-08-06 log nothing there.
- **`--capture-frame`**: debug build + Live Debugger on; game writes `bin/frame.tga` (BGRA, bottom-up, `18 + w*h*4` bytes) from GS VRAM — the GS raster, no window, no focus, the only capture on real hardware. Space calls > 1 s apart; delete `bin/frame.tga` / `bin/livedbg.cmd` between arms.
- Host-side PCSX2.ini traps: HostFs missing → "Failed to load ...png" assert; PCSX2 rewrites the ini on exit; Documents may be OneDrive-redirected.

## Driving and capturing (no human)

- **Game pad**: `TYRAX --pad <dir> "stick r 110 0; wait 1.5; neutral"` — steps `press cross [s]`, `hold up`, `release up|all`, `stick l|r x y`, `wait s`, `neutral`, `pad 1|2`. Debug build, *Remote Pad* on. The game reads only analog sticks. On Windows read the driver's stderr + exit code; `Start-Process -ArgumentList` mangles `;` scripts. → `references/screenshots-and-pad.md`.
- **Editor UI**: `TYRAX --ui-script <dir> "frames 20; dump"` first, then `click 'Window/Label'`, `expect-checked`, `drag <target> dx dy [left|right|middle]`, `wheel`, `text`, `key`, `shot`. Menus: `click 'TyraX menu'; click Tools; click 'Remote Pad'` (the logo button; a step naming a menu opens it itself). Pair state-changing clicks with an `expect`; select tabs before their contents; `frames 60`–`90` after `wheel`. PowerShell: script in double quotes, targets in single. → `references/ui-script.md`.
- **Screenshots from outside**: Windows `scripts/screenshot-window.ps1 -ProcessId <pid> -PrintWindow -Auto [-Trim]` (`-PrintWindow` whenever anything may cover the window — GDI reads the SCREEN and once captured the owner's browser); `-Watch DIR` = contact sheet + changed-pixel table. Linux/Wayland `scripts/wayland-control.py shot|script|watch` (mutter D-Bus; no per-window capture → `--area`). Editor self-capture: `TYRAX_SHOT=<dir>`.
- **Synthetic keys into PCSX2** (only for PCSX2's own hotkeys): wayland-control.py `key`/`keydown`/`keyup` on Linux; ALT-tap + `AttachThreadInput` + verified foreground on Windows.

### The idle-control pattern (every "did input arrive" test)
idle shot → wait 3 s → idle shot (**control**, ~600 px status-bar noise) → turn (right stick ~197k px) → walk (~1.4M px; an axis-aligned walk over the checkerboard alone barely changes anything) → wait 4 s → idle shot (**release** proven). Or one `-Watch`/`watch` over the whole drive.
### Reading the results

- **emulog.txt**: success looks like `ELF <path> is executing`; failure signals
  are `Assertion` lines or an early exit. **`TYRA_LOG`/EE printf does NOT land
  in emulog** even with EnableEEConsole=true. The reliable failure signal is the
  game's own **`bin/log.txt`** (host: fs) — TYRA_LOG output plus any assertion
  dump, bracketed by `======= TYRA =======` … `================`. A failed
  assert no longer paints the screen (the engine halts quietly, leaving the last
  frame up — see tyra-engine-dev), so grep `bin/log.txt` for the banner rather
  than screenshotting for assert text; the running editor also pops that dump in
  a copyable dialog. (A screenshot still shows *where* the game froze.)
  **On a ps2link deploy there is no `bin/log.txt` at all** — the generated
  `main.cpp` logs to the EE console there instead (a host: write per line is a
  network round trip), and ps2link forwards it to `ps2client`. So the game's log
  is the `[ps2] …` lines of the runner output: the Output panel in the GUI, plain
  stdout from `--build <dir> --run-ps2 <ip>`, and the Debug window falls back to
  the same stream. A game built before 2026-08-06 logs NOTHING over ps2link (the
  EE's stdout was buffered and never flushed) — rebuild before believing silence.
- **The game can photograph ITSELF, and that is the path that never lies about
  which window it grabbed** (docs/devkit.md, "The game's own screenshot"). A
  debug build with *Live Debugger* on takes a one-shot on the same command
  channel as the VU1 capture — **flags bit 6** of `bin/livedbg.cmd`, or
  *Debugger > Screen > Capture frame* — reads its last finished frame out of GS
  VRAM and writes `bin/frame.tga`; the editor decodes that and keeps the picture
  as `screenshots/frame-<date>-<time>.png` in the project, which is what *Show
  file* opens. No desktop, no window, no focus, and it is the ONLY one that
  exists on real hardware. Reach for it whenever a host-side grab is in doubt:
  an occluded window, a locked or disconnected session, a parallel worktree's
  emulator, or a console. Headless: `TYRAX --capture-frame <projectDir> -o
  shot.png` writes the command, waits for the file and decodes it - the
  console A/B recipe is `--build <dir> --run-ps2 <ip>` (the process that stays
  up IS the host: server), `--pad` to move, `--capture-frame` per vantage.

  **It works on a console since 1.55.1 and did not before**, which is worth
  knowing when reading anything measured with it earlier: ps2sdk's
  `ps2_screenshot_file()` creates its output with `open(O_CREAT|O_WRONLY)`, and
  over ps2link that create arrives at the `host:` server as a **mkdir of the
  target name** - the host gets a DIRECTORY called `frame.tga`, the open fails,
  and the function has no failure path to report it with. The runtime writes the
  file itself now (docs/devkit.md, "Why the file is written by the game rather
  than by libdebug"). Over ps2link one capture freezes the game for about three
  seconds; in PCSX2 it lands between two frames.

  Scripted, through the editor's own encoder (the `livedbg.cpp` probe recipe
  below), it is ~10 lines: `Command c; c.seq = n; c.captureFrame = true;
  livedbg::writeCommand(bin + "livedbg.cmd", c);` then wait for `frame.tga` and
  read it. The file is an uncompressed 32-bit TGA, **BGRA, bottom row first**,
  exactly `18 + w*h*4` bytes — PIL opens it directly, and that size is also how
  you tell a finished write from a poll that landed mid-transfer (it is written
  a scan line at a time over `host:`, so mid-write reads are common, not rare —
  and over ps2link the write takes SECONDS, so decide "still writing" from the
  size still GROWING rather than from a number of tries). Its alpha is already
  opaque; a frame buffer's alpha is a working channel rather than coverage, so
  the game writes 255 instead of handing over a half-transparent picture.

  What comes back is the **GS raster**, not the television picture — no aspect
  correction, no letterbox — which is why it is also the cheapest way to read
  the real buffer geometry without touching `ScreenshotSize` in PCSX2.ini. To
  cross-check it against the emulator, crop the PrintWindow grab to its
  non-black columns and compare resized: measured **0.91/255** mean absolute
  difference on an fpp fixture, which is what a correct capture looks like.
- **Screenshots**: PCSX2's F8 via SendKeys is flaky. On Windows use the bundled
  script, which has **two capture back-ends** — and picking the wrong one is how
  a whole run becomes fiction, so read this before the flags:

  ```powershell
  powershell -File .agents/skills/tyra-testing/scripts/screenshot-window.ps1 `
      -ProcessName pcsx2-qt -OutFile <scratchpad>\shot.png              # GDI (default)
  powershell -File .agents/skills/tyra-testing/scripts/screenshot-window.ps1 `
      -ProcessName pcsx2-qt -PrintWindow -Auto -OutFile <scratchpad>\shot.png
  ```

  | | default (GDI `CopyFromScreen`) | `-PrintWindow` |
  |---|---|---|
  | reads | the SCREEN | the window's own content |
  | occluded window | **captures whatever covers it, silently** | works, fully covered |
  | focus | raises the window first (steals it) | raises nothing, moves nothing |
  | fails by | looking perfectly fine | coming back black — and saying so |

  **Use `-PrintWindow` whenever a human is at the machine, whenever anything
  might be in front of the window, and whenever you must not steal focus** —
  which on this repo's constraints is most of the time. Use the GDI default when
  the window is demonstrably clear and you want the exact path every `-Watch`
  number below was measured on. The default is still GDI for one reason: a
  renderer that refuses to redraw on demand prints black, and no flag can make
  that window's pixels appear — whereas GDI's hazard is at least fixable by
  uncovering the window. So the script MEASURES the first `-PrintWindow` grab and
  warns once if it is entirely black, rather than handing back a plausible
  screenshot of a game that looks like it never booted. It never falls back to
  GDI on its own: a silent switch to the unsafe path is the bug this exists to
  prevent.

  Verified on PCSX2 v2.3.205 (software renderer, `examples/upscaler-lab`):
  `-PrintWindow -Auto` captures the render child (958x965, `-Trim` → 958x828)
  during live 50 FPS gameplay **without the window ever coming to the front**,
  drives the whole `-Watch` path unchanged, and on an unoccluded window returns
  the same rect and the same picture as the GDI arm.

  It also works for the editor itself (`-ProcessName tyrax-editor`) — useful for
  verifying viewport rendering without a human.

  **`-ProcessId <pid>` picks WHICH instance.** `-ProcessName` takes the first
  match, and with parallel worktree sessions each running their own PCSX2 that
  silently captures somebody else's game (the script now warns when more than one
  window matches). Select the pid off the `-elf` path:
  `Get-CimInstance Win32_Process -Filter "name='pcsx2-qt.exe'" | Where-Object CommandLine -like '*<project>*'`.

  **To WATCH the game over time, use `-Watch DIR`** — the Windows twin of
  `wayland-control.py watch` (below), with the same flag names, the same output
  lines and the same diff metric, so the numbers mean the same thing on both
  OSes. It samples the window on an interval, keeps the full-resolution frames on
  disk as `DIR\frameNN.png` and reports **one downscaled contact sheet** plus a
  changed-pixel table, so a whole drive costs about as much context as a single
  screenshot instead of one read per moment:

  ```powershell
  powershell -File .claude\skills\tyra-testing\scripts\screenshot-window.ps1 `
      -ProcessName pcsx2-qt -Watch <scratchpad>\w -Auto -Trim -Every 0.9 -Count 10 -Tile 224
  ```

  Measured on the fpp fixture (1066x705 window, 831x623 picture): 10 tiles at
  224 px = a 926x576 sheet, **~711 tokens** where the ten full frames would be
  ~6 900. A frame costs ~0.1 s of work on top of the interval, so a 0.9 s
  interval is held to the millisecond. One run put the whole drive in one image:
  four idle tiles at **0.000%**, then 41.9% / 29.1% / 22.5% / 6.9% while a turn
  and a walk were held, then 0.000% again after the release — the same
  idle/drive/release shape as the pixel-counting recipe below, in a single read.

  What differs from the Wayland version, and the traps:
  - **`-Auto` is deterministic here.** Windows HAS per-window capture, so it
    takes the biggest visible CHILD window (PCSX2's render surface is a native
    child HWND) instead of hunting for motion — it works on a paused emulator, a
    parked camera or a static menu, every one of which defeats the Linux
    heuristic. Add **`-Trim`** and the black pillar bars go with it: a 1050x623
    widget came out **831x623**, exactly 4:3, the PS2 frame and nothing else.
    That crop is also what makes an idle frame measure **0 px** instead of the
    status-bar noise the whole window carries (87 px in one second here) — a
    clean instrument, so any non-zero row means the game.
  - **A GDI grab reads the SCREEN, so an occluded window captures whatever is on
    top of it** — silently, and for every frame of a long run. This has now bitten
    twice. First during development: a plain `SetForegroundWindow` from a
    background shell does nothing at all (the same trap as synthetic input
    above), and the "PCSX2 screenshot" came back as another application's window.
    The script answered that by raising the window with the ALT-tap +
    `AttachThreadInput` trick, VERIFYING `GetForegroundWindow` and **warning**
    when it still failed. Then it bit again in the field, the expensive way: with
    the owner sitting at the machine an agent captured **their browser instead of
    the emulator** and did not notice, because a wrong-window capture is a
    perfectly good-looking PNG. **That is what `-PrintWindow` is for** (see the
    table above) — it reads the window's own content, so nothing has to be in
    front and nothing gets raised. Reach for it by default when a human is
    present; keep `-NoActivate` for the case where the window is already clear
    and you merely do not want the focus stolen, and remember that `-NoActivate`
    alone removes the raise **without** removing the hazard.
  - `-Area X,Y,W,H` is **window-relative** — the coordinates you read straight
    off a capture — and it is deliberately NOT cached the way Linux caches
    `area.txt`: the window may have moved since the last run, and its geometry is
    free to ask for. The same geometry flags work for a single `-OutFile` shot.
  - `-OnlyChanged PCT`, `-IdleStop K` / `-IdleBelow`, `-Every`, `-Count` or
    `-For S`, `-Tile`, `-Cols`, `-Sheet`, `-NoFrames` do exactly what their
    `--only-changed` … counterparts below do, including the saturation trap:
    calibrate `-OnlyChanged` against a first run's column instead of guessing
    (verified at 5%, which kept 6 of 11 frames and marked the rest `-`).
    `-IdleStop 2` verified on a static window: it stopped on the second
    consecutive 0.000% frame.
  - It only CAPTURES, so it composes with whatever drives the game. A background
    `--pad` is the usual partner — one `-Watch` over a 1.5 s right-stick hold
    read **17.6 / 27.7 / 21.5%** during the turn and **0.000%** after the
    release — but mind the two Windows traps in the `--pad` bullet above (the
    unquoted `Start-Process` script, and the replace race that used to abort long
    holds); both make a working channel look dead. PCSX2's own held keys are the
    fallback, and this ini binds the left stick to **Z/Q/S/D**, not the W/A/S/D
    the section above quotes. Held keys need the window in front, which `-Watch`
    arranges anyway.

  **On Linux/Wayland use the bundled `wayland-control.py`** — screenshots *and*
  synthetic keyboard/mouse, no human in the loop:

  ```bash
  python3 .agents/skills/tyra-testing/scripts/wayland-control.py shot -o <scratchpad>/shot.png
  ```

  It talks straight to **mutter's own D-Bus APIs** (`org.gnome.Mutter.ScreenCast`
  for pixels over PipeWire, `org.gnome.Mutter.RemoteDesktop` for input). Neither
  prompts, and both work for native Wayland surfaces — which is the whole point:
  the editor's GLFW window and PCSX2's Qt window are Wayland surfaces, so X11
  tools see nothing at all (`xwininfo -root -tree` lists neither). Do not spend
  time on the paths that look obvious and are dead: `gnome-screenshot -f` exits 0
  and writes nothing, and `org.gnome.Shell.Screenshot` / `org.gnome.Shell.Introspect`
  answer `AccessDenied` to any plain session client. The mutter APIs one level
  below them are not gated. Needs `python3-gi` + `gstreamer1.0-pipewire`, both
  stock on Ubuntu GNOME.

  Drive a whole interaction with `script`, which runs it in ONE mutter session —
  a session dies with the process, so a chain of one-shot calls re-negotiates
  PipeWire every time (~0.6 s each) and drops pointer state in between:

  ```bash
  python3 .agents/skills/tyra-testing/scripts/wayland-control.py script - <<'EOF'
  key ctrl+n
  sleep 0.6
  click --at 917,382
  key ctrl+a
  type WlTest_42
  shot dialog.png --area 807,345,375,365
  EOF
  ```

  Coordinates are global screen pixels — the same space a full-screen `shot`
  returns, so read a target's position off one capture and click it in the next
  step. Verified on this box: menus and dialogs opened by clicking in the editor,
  `ctrl+n` / `ctrl+a`, typing that needs shift levels (`WlTest_42` arrives
  verbatim), right-drag and wheel orbiting/zooming the viewport, and `k` reaching
  PCSX2 as **pad 1 Cross** inside the emulated machine (the PS2 BIOS advanced
  past its language screen).

  Two limits. There is **no per-window capture**: mutter's `RecordWindow` wants a
  window id that only the denied `Shell.Introspect` hands out, and the ids are
  random-based rather than sequential (probing 0..79 matched nothing), so capture
  the monitor and `--area` crop instead — and remember an occluded window
  captures as whatever is on top of it. And a **pointer-locked** client (PCSX2
  with mouse capture on, a game grabbing the cursor) never sees absolute motion:
  use `movrel` there, not `move`.

  **To WATCH the game over time, use `watch`** — the same one-session trick
  applied to TIME. It samples the screen on an interval off the
  already-negotiated stream and reports **one downscaled contact sheet** plus a
  changed-pixel table, so a minute of gameplay costs about as much context as a
  single screenshot instead of thirty:

  ```bash
  python3 .agents/skills/tyra-testing/scripts/wayland-control.py \
      watch <scratchpad>/w --auto --aspect 4:3 --every 1 --for 20 --tile 224
  ```

  Measured on the endless-runner fixture (1920x984 screen, 1157x868 render
  area): 9 tiles at 224 px = a 696x576 sheet, **~534 tokens** where the nine
  full-resolution frames would be ~12 000, and the run costs ~1.2 s of wall
  clock per frame on top of the interval. The full-resolution crops stay on disk
  as `frameNN.png`, so the sheet is what you READ and a single interesting
  index is what you open afterwards — that split is the whole point.

  What the flags are for, and the traps:
  - **`--auto` finds the render area by MOTION** (there is no per-window
    capture, see above): it diffs four samples ~0.5 s apart and takes the widest
    and tallest contiguous band of moving columns/rows, so PCSX2's FPS readout
    loses to the picture. It reports only what MOVES — a parked camera under a
    static sky yielded `415,425,1157,536`, the ground half of the frame — so
    add **`--aspect 4:3`** to grow it back to the PS2 picture from its bottom
    edge (`415,80,1157,868` against a true `415,93,1157,868`: 13 px of menu bar
    in the tile, harmless). The rect is cached in `DIR/area.txt` and reused, so
    detection is a once-per-session cost.
  - **A still scene defeats motion detection**, and that failure had to be made
    loud: on the day-night fixture 1.5 s of a slow lighting gradient moved
    **500 pixels of 1.9 M**, and the winner was the `Speed: 64%` text — an 8x10
    box. `--auto` now refuses anything under 2% of the screen or outside a
    0.9-2.6 aspect and tells you to read the rect off one `shot` and pass
    `--area X,Y,W,H` (which is also cached). `--trim` shaves black letterbox
    borders off whatever rect you give.
  - **`--only-changed PCT`** drops frames that changed less than PCT **since the
    last KEPT frame** (they still appear in the table, marked `-`), which is how
    a long watch stays cheap. Beware that the metric SATURATES on a repeating
    scene, exactly like the axis-aligned-walk trap above: the scrolling
    checkerboard terrain never exceeded 25% between frames however long the gap,
    so `--only-changed 25` kept a single tile. Calibrate it against the
    frame-to-frame numbers of a first run, don't guess.
  - **`--idle-stop K`** ends the run after K consecutive frames under
    `--idle-below` (0.05% by default) — "watch until it settles" without a
    fixed count. Verified against a pure-black crop: three 0.000% frames and it
    stopped.
  - `--every S` / `--count N` or `--for S`, `--tile W` (tile width, the only
    real knob on context cost), `--cols N`, `--sheet NAME`, `--no-frames`.
    `wayland-control.py area` prints the detected rect and exits.

  It composes with the Remote Pad: run `--pad` in the background and `watch` in
  the foreground (or the reverse) and one sheet shows the whole drive — turn,
  walk, release — with the diff column as the numeric evidence the input
  arrived, which is the measured-not-eyeballed rule below applied to a sequence.

  **To DRIVE the editor, use `--ui-script`** (docs/ui-scripting.md) - the editor
  runs for real and holds its own mouse and keyboard, naming WIDGETS instead of
  pixels, with **no window focus needed on either OS**:

  ```powershell
  build\tyrax-editor.exe --ui-script <projectDir> `
      'frames 20; click Tools; click "Remote Pad"; shot panel.png; quit'
  ```

  `click|rightclick|hover|doubleclick|hold|drag|wheel|key|text|wait|frames|shot|dump|log|quit`
  plus `expect` / `expect-not` / `expect-checked` / `expect-unchecked`; the exit
  code is 0 only if every step passed, so a scripted GUI run gates a shell
  script. **Always start with `dump`** (`--ui-script <dir> "frames 20; dump"`):
  it prints every widget on screen with its rect AND its checked/open state, so
  you neither guess a label nor read a value off a screenshot. Four things that
  save time: a step that names a target WAITS for it (menus need no sleeps, and a
  timeout prints what was on screen instead), a target is `"Window/Label"` with
  prefix matching (`"Remote/Cross"` works, and so does a menu entry without its
  `...`) — **quoted, with either `"` or `'`** (so on PowerShell wrap the whole
  script in one kind and use the other inside; an unquoted two-word target
  arrives as two tokens and fails). Quoting also makes the target OPAQUE, which
  is the part worth remembering: a `#` or `;` inside quotes is an ordinary
  character, so a name straight out of `dump` — ImGui child regions are
  registered as `Project/##objects_DC0BCE04`, `#` and all — can be pasted into a
  script verbatim, and a window name containing `/` resolves because every split
  point is tried. `shot` writes the same self-captured framebuffer as `TYRAX_SHOT`, and
  what it CANNOT name is anything not made of ImGui widgets - the 3D viewport
  (one big item: `drag` inside it, or work through the Project panel's list), the
  imnodes flow canvas and the ImGuizmo gizmo. **The four pointing steps take an
  optional `<dx>,<dy>` offset from the target's centre**, which is how you reach
  something the editor DRAWS over a widget rather than submitting as one - a
  marker, a handle, a comment icon (docs/comments.md). Anchor on a real item
  near the picture and offset into it: `click 'Viewport/Move (1)' 545,303`
  selected a comment by its icon, with both rects read out of one `dump`. Two
  things about that measurement - take the icon's own pixels off a `shot`
  (find the colour, average it) rather than eyeballing, and pair the click with
  an `expect` that only the intended object produces (`Properties/Copy text` is
  a comment and nothing else), or "it selected something" is all you proved. Not all modals close on `escape` -
  click their `Cancel`; `dump` shows it. **A rect in `dump` is not a promise the
  click will land**: a window taller than the room it got still submits the items
  past its bottom edge, so they are listed with rects OUTSIDE the window, and
  `click` on one presses over nothing and still reports success - which reads as
  a broken feature when the code is fine. Compare the item's y against its
  window's rect (both are in the same `dump`) and **pair every state-changing
  click with `expect-checked` / `expect-unchecked`**, which turns a silent no-op
  into a failed run.

  **Combos and tabs ARE nameable now** (they were not, and both were silent
  gaps): `BeginCombo` never calls ImGui's item-info hook at all, and `TabItemEx`
  calls it BEFORE the box exists, so every combo and every tab in the editor
  dumped as `-`. `uiscript.cpp` closes both - a label reported ahead of its box is
  held until the box arrives, and a target that matches nothing by label is
  matched by RE-HASHING it the way ImGui would (`ImHashStr(label, 0,
  window->ID)`), which is what finds a widget whose label ImGui never reported.
  So `click 'Preview in'` and `click Style` work, and a combo's OPTION can be
  clicked by its own text once the dropdown is open. Two limits remain: the hash
  path needs the EXACT label (a hash has no prefixes) and only reaches widgets
  submitted at a window's own scope.

  **AND A TAB ONLY HAS CONTENTS WHILE IT IS THE SELECTED ONE. SELECT IT FIRST.**
  `BeginTabItem` returns false for every tab but the front one and its body is
  never submitted, so nothing inside it reaches the registry at all: `dump` does
  not list it, `expect` fails, `click` fails - and the failure reads as "that
  control has been removed" rather than "that tab is shut". Every script that
  drove *Project > Preferences* broke the day it grew tabs, and the fix in each
  was one step (`click 'Project Preferences/Display'; frames 5`) before the
  control. Three rules go with it:
  - **Qualify a tab with its window.** Tab labels are short common words and
    `find` takes the first match: *Project Preferences* has a `Build` tab while
    the menu bar has a `Build` menu, so a bare `click Build` opens the MENU. Its
    five tabs are `Display`, `World`, `Rendering`, `Player`, `Build`.
  - **A tab pushes an id, which moves what the hash fallback can see.**
    `BeginTabItem` ends in `PushOverrideID(tab->ID)`, so a widget submitted
    DIRECTLY in a tab is seeded by the tab and not by the window the fallback
    hashes against. Wrapping the tab body in a `BeginChild` restores it (a child
    is a window and reseeds the stack) - which is what Project Preferences does,
    verified: `click 'Project Preferences/Mode'` opens the BLSS mode combo four
    levels in. A tab body with no child needs real labels on anything scripted.
  - **A tabbed dialog stops needing `wheel` and starts needing tab clicks.** The
    trickle trap below still applies to every other long window, but Project
    Preferences no longer scrolls to reach its footer - the footer is pinned
    outside the scrolling region, so `click 'Project Preferences/Close'` lands
    from any tab. A tab BODY still scrolls: with the upscaler on, the Display
    tab's *Advanced...* button is submitted below the child's bottom edge, where
    `dump` prints a rect and NO label and a click on it lands on the footer's
    Close button instead - the clipped-item trap two bullets down, measured
    here.

  **Project Preferences is a WINDOW, not a modal, since 1.20.0.** Its footer
  button is `Close`; there is no `OK` and no `Cancel`, because every edit
  applies as it is made - so a scripted run asserts by reading the model back
  (`key ctrl+s` then grep the `.tyra`, or `--dump`) instead of pressing a
  confirm button. Nothing is blocked behind it any more: `click 'Project
  Preferences/Advanced...'` leaves it AND *Neural Upscaler (BLSS)* open and both
  take clicks, which is the end-to-end check for that change. Two consequences.
  A bare label is ambiguous with two windows up (`Use the upscaler` is in both -
  qualify it), and the upscaler window opens ON TOP, so a `click` on a covered
  Preferences item lands on the window in front; assert covered items with
  `expect-checked`, which does not click. The terrain grid (*Width (units)*,
  *Depth (units)*, *Detail (max grid cells)*) is the one thing that does not
  apply as you type - it writes back on release, so `text` needs a `key enter`
  after it (measured: an uncommitted `text 2` leaves the stored width at 100).

  **A widget whose whole label is
  hidden behind `##`** - a compact search field (`##assetsearch`,
  `##objsearch`) - still has nothing to name and dumps as `-` with a rect and
  nothing to name, so a filter row like the Scene panel's is only reachable by
  CLICKING ITS RECT: read the rect off `dump`, add the editor window's screen
  offset (compare one `dump` rect against one full-screen `shot` to get it -
  ~67,70 on this box) and drive it with `wayland-control.py click --at x,y` /
  `type`. Everything else about the run stays the same, and the assertion is
  the `shot` you crop afterwards.

  **`wheel <target> <notches>`** is how a canvas ZOOM is driven (no widget
  exposes one): it holds the cursor on the target and injects one notch per
  frame, and it is the only step that may resolve a bare WINDOW name, so
  `wheel "Flow Graph" -6` scrolls over the middle of the canvas. The way to
  verify a zoom is not a screenshot but `dump` at two zoom levels: the node
  widgets ARE ordinary items, so their rects give you the scale factor and the
  offsets between them give you whether the layout stayed self-similar
  (PROGRESS 233 measures both to under 0.1%).

  **`wheel` is also how you reach a widget below a long modal's fold - and it
  keeps scrolling for far longer than the step takes.** ImGui trickles queued
  input ONE EVENT PER FRAME (`io.ConfigInputTrickleEventQueue`), so a
  `wheel X -19` hands the window nineteen notches over the following nineteen
  frames *at least*, and a `frames 10` after it is not enough: the view is still
  moving when the next `click` computes its target, the window slides out from
  under it, and the click lands on whatever arrives there instead. It reports
  SUCCESS - the item existed when it was looked up - so this reads as "the button
  does nothing" and costs an hour. Measured driving *Project > Preferences* to its
  BLSS block: at `frames 10` the view moved another 300 px between the `dump` and
  the click and the button was never pressed; at `frames 90` two consecutive dumps
  agree and the click lands. So: **`frames 60`-`90` after any `wheel`, then `dump`
  TWICE and require the rects to agree** before clicking anything. The same
  trickle applies to `text`, which is why the chat recipe below needs its
  `frames 5`. (That measurement was taken on the one-long-stack version of
  Project Preferences; that dialog is tabbed now and its BLSS block is two
  clicks away with no wheel at all. The trap is unchanged for every other long
  window - it is about ImGui, not about that dialog.)

  **Two more `--ui-script` traps, both about a label being an id.** A label with
  an APOSTROPHE cannot be named at all - the tokenizer opens a quoted run on a
  single quote at a token boundary, so `'Will this project's frames get shorter?'`
  parses as two tokens and the step dies with *"click needs one target"*; a button
  that has to be scripted must not have one (that is why the Preferences verdict
  button reads *Will the frames get shorter?*). **An apostrophe in GENERATED TEXT
  is the same hazard wearing another hat**: an unpaired `'` (or `"`) after a
  `#error` is read by GCC as an unterminated character constant, so every
  translation unit that reads the file gets a *missing terminating ' character*
  warning on top of the real diagnostic. The BLSS interlock shipped
  "the upscaler's temporal pass" and put a bogus warning on all fourteen; the
  guard is `errorSafe()` in templates.cpp, now applied to the whole line. Reach
  for a plain word - the hazard is invisible in the C++ that writes the string.
  And **the same label in two
  different windows is legal in ImGui and ambiguous to `find`**, which takes the
  first match - a bare `click Mode` with both *Project Preferences* and the BLSS
  window open pressed the wrong one and then failed on the option that never
  appeared. Qualify as `'Project Preferences/Mode'`. The same rule catches
  `click Project`, which matches the Project PANEL'S DOCK TAB long before the menu
  bar; the menu is `'##MainMenuBar/Project'`.

  **On Windows PowerShell 5.1, put the script in DOUBLE quotes and its targets in
  SINGLE ones** - not the other way round. Native-command argument passing
  re-parses the string and eats embedded `"`, so
  `TYRAX --ui-script $P 'click "Remote Pad"'` reaches the editor as
  `click Remote Pad` and fails; `"click 'Remote Pad'"` survives intact. Both
  spellings are equally valid to the tokenizer, so this costs nothing - but it is
  the same class of mangling as the `Start-Process -ArgumentList` trap in the
  `--pad` bullet above, and it fails with the same unhelpful message.

  Two things about the node canvases specifically (PROGRESS 247, which needed a
  screenshot of a node tooltip). **A node's param widgets register only while
  its window is the FRONT tab.** Behind another tab the window is drawn with
  `SkipItems`, so `dump` lists the node rects (unlabelled - imnodes gives them
  no label) and *nothing inside them*, which reads exactly like "the canvas is
  unreachable". The Flow Graph ships docked behind Viewport in the Default
  layout, and dropping a window from the layout's `open` list does NOT help -
  Viewport is not optional and is not in that list. Set `"activeLayout"` in the
  project's `.tyra` to a layout whose recipe FOCUSES the window instead
  (`LayoutRecipe::Debugger` = index 3 focuses Flow Graph; `Procedural` focuses
  Procedural), then everything inside the nodes is nameable as
  `"Flow Graph/<Param>"`. **And `wheel` parks the cursor**, which is how you
  reach a tooltip that hangs off no widget at all: it holds the mouse at the
  target's centre while the notches arrive and ImGui keeps that position
  afterwards, so `wheel "Flow Graph" 1; wait 1.6; shot x.png` screenshots
  whatever the canvas shows for the point under the window's middle - put the
  node there (screen = canvas origin + model position x nodeScale, both readable
  off one `dump`) and you have the node-hover tooltip. What stays out of reach
  is the **add menu**, which needs a right-click on empty canvas.

  The editor can also **capture its own framebuffer** on a timer, with no
  display permissions at all: set `TYRAX_SHOT=<dir>` (and optionally
  `TYRAX_SHOT_EVERY=<seconds>`, default 2) and it writes `<dir>/shotNN.png` every
  interval (`App::captureFrameIfRequested`). It reads what the editor DREW rather
  than what was presented, so it is the one path that survives the AMD present
  quirk that leaves the window blank. It cannot click anything - before
  `--ui-script` existed the way to reach a panel behind a menu was to pre-open it
  by adding its key to the active layout's `open` list in the project's `.tyra`
  (`kLayoutWindowKeys` in app.cpp has the names - `"drone"`, `"tree"`,
  `"material"`, ...), which is how PROGRESS 210/211 verified whole tool windows.
  That trick still works and is fine for a pure "does it render" check; anything
  that needs a click or an assertion is now a UI script.

  For **editor viewport** work an **offscreen GL harness** (PROGRESS 208) is
  still the better instrument when you want numbers instead of a picture.
  A hidden GLFW window (`GLFW_VISIBLE` false, `GLFW_INCLUDE_NONE`
  before glfw3.h so the loader's symbols win), `glInit()`, a real `Viewport`,
  real `render()` calls at a real panel size, then `glReadPixels` off
  `lastImageFbo_` into a PNG through the already-linked `stb_image_write`
  (do NOT define `STB_IMAGE_WRITE_IMPLEMENTATION` — menubake.cpp.o has it, and
  stbi_load comes from app.cpp.o, so link ALL of `build/`'s objects minus
  `main.cpp.o`, `-no-pie`). That isolates the viewport image from the UI, is
  measurable (bounding boxes, bar widths, pixel ratios) rather than
  eyeballed, and works with no display permissions at all. What it cannot
  cover — the surrounding UI and anything dragged by hand — say so in the
  commit and leave it for a human.

  **A screen effect that cannot be SEEN and one that is not happening look
  identical** (retired PROGRESS entry 231). A Camera Shake at amplitude 0.05 measured **0
  pixels differing** across four captures 250 ms apart — the ease-out cuts it to
  0.03, and a 3 cm camera translation is sub-pixel at 512x448 with nothing closer
  than 5.6 m. At amplitude 2.0 the horizon swept 215 px and 545k pixels differed.
  So before debugging a subtle visual, do the arithmetic on how many PIXELS the
  effect is worth at the render resolution, and re-run the fixture with the
  effect turned up past that. The flip side is useful too: a fixture whose frames
  are otherwise byte-identical between captures is a clean instrument — that zero
  is what lets a 200-pixel horizon shift mean something.

  **A capture is worth more when it is measured** (PROGRESS 132). Whichever
  tool produced the PNG, read pixel ROWS out of it rather than eyeballing:
  plateau widths and adjacent-step sizes are what told flat shading apart from
  Gouraud on a cylinder, and two engine builds A/B'd from a frozen fixture came
  out byte-identical, which is a much stronger statement than "looks the same".
  A few lines of PIL will do it.
  Driving PCSX2 by hand (rather than through `--build --run`) inherits none of
  the launcher's setup: the Runner is what forces `HostFs` and the USB ports in
  `PCSX2.ini`, so run through the editor at least once first, and set
  `Renderer = 13` (software) in that ini while PCSX2 is **closed** — it rewrites
  the file on exit.

  **When an A/B compares two objects in ONE frame, prove which is which**
  before reading anything into it. The screen's X runs opposite to world X in
  the generated game (a Player at yaw 0 looks along +Z), so "the left one" is
  the object at *positive* X. An hour went into a banding hypothesis about the
  wrong cylinder. The cheap disambiguator: force one object's colour to
  something absurd for a single run and see which one changes.
- **A VU1 TIMING hazard is invisible in PCSX2 under EVERY renderer, and only a
  console shows it.** The rule above is about the GS; this one is about the VU,
  and switching renderers does nothing for it. PCSX2's VU does not model the
  pipeline hazards the hardware has, so a microprogram that reads a register one
  row too early runs *correctly* in the emulator. Measured the hard way: a branch
  at a label whose condition was produced in a jump's delay slot clipped against
  the wrong frustum planes on a real PS2 — triangles appearing and occluding the
  screen, changing with camera movement — while the same ELF rendered a clean
  picture in PCSX2, logged zero asserts, and passed a path-sensitive value oracle
  over 277 traces and 2631 branch conditions. Every value oracle is blind to it by
  construction: the defect changes WHEN a register is readable, not what is
  computed. If a change touches VU scheduling, latency or padding, PCSX2 is a
  smoke test and the console is the verdict. Symptom vocabulary for the related
  ADC-bit class: **stray smeared triangles at screen edges**, which the HW
  renderer also masks.
- **A temporal effect needs a SETTLE test, not a frame diff.** "The two
  captures are identical" does not mean the picture is frozen, and reading it
  that way cost a full round on the motion-blur change. Two independent reasons,
  both live on the stock `fpp` fixture: a heavy trail over a **repeating**
  pattern averages it FLAT (the checkerboard ground smeared over ten frames of a
  yaw turn is near-uniform green, and uniform green looks the same from every
  heading - the axis-aligned-walk trap one dimension over), and a long trail is
  indistinguishable from a freeze *while the camera moves* anyway. Ask instead
  whether the picture CATCHES UP: drive the motion, `neutral`, wait a few
  seconds, capture twice. A settled frame that is SHARP is a trail; one that is
  smeared - or, in the case that produced this note, still showing the **boot
  splash** thousands of frames into the run - is a freeze. One look at the image
  answers it, where three pixel tables did not. Also inspect static high-contrast
  HUD text after the idle clear: a diagonal down-right tail means the 1:1
  history sprite sampled texel boundaries instead of centres, even when point
  filtering is enabled. Motion blur's default idle
  clear is ONE sharp frame after about 0.12 seconds below its meaningful-motion
  rate threshold, not a permanent zero
  amount: after the settle capture, keep the camera parked and move an object
  across it. The object must still trail. Test the option-off arm separately
  because its 16-bit fixed-point residue is expected. Test at a forced low frame
  rate or on hardware too: a per-frame displacement threshold passed at 60 FPS
  in PCSX2 and failed at ~30 FPS on PS2 because pad drift doubled per frame.
- **Rendering correctness**: switch PCSX2 to the **software renderer** before
  judging visuals — the HW renderer masks GS raster-window wrap bugs that real
  hardware shows. Give the game a few seconds to reach a steady state, then
  screenshot; compare against a known-good screenshot when hunting regressions.
  The reverse trap bites within ONE run: **an axis-aligned walk over the flat
  checkerboard terrain is nearly invisible to a pixel diff**, because
  translating along the grid maps the repeating pattern onto itself — a 2.5 s
  forward hold from the default FPP pose changed an 11-pixel band at the
  terrain's far edge and nothing else, which reads as "input never arrived".
  Turn the camera first (right stick), then walk: the same hold then moves
  ~150k pixels.
  **A strict pixel A/B between two RUNS usually cannot work** — an orbiting or
  auto-spinning camera is at a different phase in each boot, and the
  interlaced FIELD modes alternate fields, so window captures never line up
  (a "1.7M pixels differ" result is almost always this, not your change). Two
  ways out: freeze the camera/pose in the fixture (what the VU0-skinning
  entry did), or better, **compare the DATA on the console**: log an FNV hash
  (and the first few raw bit patterns) of whatever the change produces from
  inside the game, and diff the log. For a format change you can even load
  BOTH formats in one run and compare them against each other — one build,
  no camera dependency, and it isolates host-vs-EE float differences from
  real bugs (see PROGRESS 163).
- **Performance**: PCSX2's FPS overlay, software renderer, 3+ samples. Full PAL
  frame rate is 50 FPS — the generated showcase scenes hold it. For *where* a
  frame is spent, enable the built-in **frame profiler** (debug build profile +
  *Preferences > Build > Show frame profiler*): per-phase EE ms on the HUD
  (whole frame / scene / usable-highlight / particles). For **GS VRAM**
  specifically, a debug build prints `VRAMSTAT` lines into the game's
  `bin/log.txt` (texture binds/hits/uploads/re-uploads/evictions, resident
  count, free MB, largest free block) — the honest way to tell "the scene is
  thrashing textures" from "the scene is just heavy"; see
  [docs/gs-vram.md](../../../docs/gs-vram.md). Parallel worktree sessions each
  run their own emulator, so when several are up
  `screenshot-window.ps1 -ProcessName pcsx2-qt` grabs whichever it finds first
  (it warns, but the frames are already wrong) — pass **`-ProcessId <pid>`**
  with the pid whose `-elf` path is your project. A `--build --run` used to reap
  **every** PCSX2 on the machine by name and interrupted those sessions
  repeatedly; since 1.22.0 it closes only the instance whose `-elf` names your
  own ELF, so a launch of your project no longer ends somebody else's
  measurement. Their *build* is still shared ground (one container per project
  name, one engine volume per checkout), so when another agent's session is live
  it is still politer to build with plain `--build` and launch PCSX2 yourself on
  `bin/<name>.elf` (`-logfile <path>` keeps your emulog out of theirs).
  **Adaptive BLSS needs a hardware decision gate.** PCSX2 can verify codegen,
  forced threshold transitions and the moving-picture gate, but its software
  rasterizer may never cross the real fill-bound threshold. On PS2, capture the
  same parked pose once native and once with Plain + adaptive. Require the log
  to report `Adaptive resolution: REDUCED`, capture through `--capture-frame
  <projectDir>`, and compare HUD frame/scene milliseconds. Flat scene time with
  a shorter whole frame locates the gain in GS fill. Stop the host session
  before the next boot.

  For a finer breakdown,
  the manual COP0/HUD deep-dive (own the generated `terrain_game.cpp`, bracket
  phases with `mfc0 $9`, deterministic camera orbit, in-run A/B, engine-side
  counters) is written up in [docs/profiling.md](../../../docs/profiling.md) —
  frames are almost always EE-bound; `endFrame` time is mostly vsync idle, not
  GS load. **For a real A/B in milliseconds** — an engine change, a feature that
  claims to make frames shorter — the same page's *frame-timing rig* is the
  instrument: engine counters behind `TYRA_FRAME_PROFILE` (default 0, so a
  shipped build carries nothing) and a once-a-second `FRAMETIME` line with
  mean/median/p95, plus a raw per-frame dump so two runs can be compared as
  PAIRED samples. Three rules from it that generalise: drive the camera from a
  **frame index in an object script**, not `--pad` (whose driver refreshes off
  the host wall clock, so the two runs never show the same view); turn Live
  Link / Live Debugger / Live Logic / Remote Pad / Time Machine **off** (a
  debug build polls `livepad.bin` through HostFs every frame); and **run the
  page's GS fill calibration before quoting any PCSX2 number about GS cost** —
  measured, PCSX2 under-reports fill by **76x**.
- **Testing whether a picture is STILL needs a period-2 test, not a diff** — and
  **three** instruments in a row got this wrong before it stuck, so the full
  rules live in docs/profiling.md, "The stability gate". The short form, each
  clause paid for: freeze the camera **and every emitter** (on
  `examples/upscaler-lab` the running particles change more between frames than
  the artefact does, and they bury it); point it at **textured** content (a
  quarter-pixel resample cannot change an untextured box, so a minimal fixture
  measures clean and truthfully and tells you nothing); capture **back to back**
  rather than on a stride (an even stride lands on the same phase forever);
  **never `-Trim`** and take the crop once (trimming black borders re-registers
  a shifted picture to an identical image, so a displacement becomes invisible
  by construction); report a **cross-correlation lag** as well as a pixel count;
  and cluster by pairwise difference — two balanced clusters, near-zero within
  and large between, IS the alternation. Then check the verdict against a
  labelled A/B/C where you already know the answer, rather than against a
  threshold you chose.
  And on Windows **select the PCSX2 instance by the
  project on its command line** (`Get-CimInstance Win32_Process ... CommandLine
  -like "*<project>*"`, then `-ProcessId` that pid) — `-ProcessName pcsx2-qt`
  takes the first one it finds, and with parallel worktrees running that silently
  captures somebody else's game and looks exactly like a screenshot. **A GDI grab
  reads the SCREEN**, so an occluded PCSX2 captures as whatever is on top of it
  and yields a plausible, entirely fictional "stable" table — capture with
  **`-PrintWindow`**, which cannot see anything but the window itself, and diff
  frame 0 of one arm against frame 0 of another before believing any of it.
  **And then read "The motion gate" below**: freezing the camera and the
  emitters is what made this artefact reproducible, and it is also what makes
  this instrument blind to every fault that only exists while the picture is
  moving — four of which reached the owner on this branch.

- **What is the OWNER debugging right now?** When the user asks about "my
  scene", "the last capture", "why does my model look like that", do NOT guess
  at project paths — their projects live wherever they put them, and a blind
  `Get-ChildItem -Recurse` over the disk finds nothing useful. Ask the machine:

  ```powershell
  build\tyrax-editor.exe --debug-state
  ```

  It prints, per project, the live devkit artifacts in `bin/` with **how old**
  each is, and decodes the interesting ones inline — `vucap.bin` as
  *"frame 661, flush 2/9, 16 mesh(es), 94 tris in, 512x448"*, `livedbg.bin` as
  *"frame 1111, scene 0, HALTED"*. The last line names the freshest artifact on
  the whole machine, which is almost always the thing being talked about. Then
  go in with `--dump-vucap <thatDir>` (or read `bin/log.txt`).

  Where the list comes from, and its limits:
  - **Running editors publish themselves** (`devsession.hpp`): one small file
    per process under `%LOCALAPPDATA%\tyra-editor\sessions\<pid>.ini`
    (`$XDG_STATE_HOME/tyra-editor/sessions/` off Windows), carrying the open
    project, the build profile, whether the game is live/halted and at which
    frame, and **which transport** — `pcsx2` or `ps2link`. A file per pid, so
    several editors at once each get a line. Liveness is the **heartbeat**
    (refreshed every ~4 s), not a pid probe: a session that stopped beating is
    shown as `stale` rather than hidden, because a crashed editor's last known
    project is information. This is the source that works when nothing else
    does — a project opened for the first time, or a game on real hardware with
    no local emulator process to find.
  - **`editor.ini`'s recent-project list** (`%LOCALAPPDATA%\tyra-editor\editor.ini`,
    machine-global, shared by every build and worktree). It is rewritten the
    moment a project is **opened**, so entry 0 is the last one opened — but a
    project created by `--new` and never opened in the GUI is not in it, and it
    has been seen to miss a project that WAS open (unreproduced; the session
    pointer is the reason that no longer matters).
  - **the default projects folder** (`~/TyraProjects` unless Preferences moved
    it), scanned for the projects the list misses.
  - Anything else needs the path: `--debug-state <projectDir>` reports one
    project directly.

  **A running game beats all of it** — that is a process query, not a file one:

  ```powershell
  Get-CimInstance Win32_Process -Filter "name='pcsx2-qt.exe'" | Select-Object CommandLine
  ```

  The `-elf` path is `<projectDir>\bin\<name>.elf`. Same trick for
  `tyrax-editor.exe`: its command line carries the project it was opened on,
  and its `MainWindowTitle` reads `TyraX - <project>`. And **never kill either
  process by name** — the owner may be sitting in front of one (a link step
  failing with *"cannot open output file tyrax-editor.exe: Permission denied"*
  means exactly that; ask them to close it, or link a check binary under
  another name).

  **On a real PS2 there is no game process to find, and the channel dies with
  the editor.** A ps2link deploy is served by a `ps2client.exe` that the RUNNER
  spawns (`src/runner.cpp`), so closing the editor takes the file server with
  it: the console keeps running but every devkit file freezes at its last
  write, and commands written to `livedbg.cmd` are never seen. Symptom:
  `livedbg.bin` stops advancing while the console still answers `ping`. The fix
  is a redeploy (*Run on PS2*, F6), not a retry — and it is why
  `--debug-state` reports the transport.

  **A deploy no longer kills anybody else's file server, and the story of why
  is worth keeping.** `deployToPs2`, `stopPs2` and `clean` used to run
  `platform::killByName({"ps2client"})` — `taskkill /F /IM ps2client.exe`,
  **machine-wide, by name** — so a *Run on PS2* of a DIFFERENT project (or of
  the same project from another worktree's editor, which this repo routinely
  has several of) silently took down the file server of the session you were
  watching. Diagnosed once from timestamps alone: `livedbg.bin` and
  `livetime.bin` in project A froze to the second at the moment project B was
  deployed, while `[ps2]` log lines kept scrolling in the editor's Output
  panel. **That log is the trap** — it is UDP straight from the console to
  whichever `ps2client` is listening, so it does not go through the file server
  at all and keeps arriving after the file channel is dead. Two transports, one
  dead, and only the live one is visible.

  Since 1.22.0 the Runner reaps only the servers it owns (its own by handle, a
  stale one of the SAME project by its command line, an orphan no running
  editor claims) and **refuses**, naming the project that holds the channel,
  for anything else — docs/ps2link-setup.md, "One file server at a time". So
  when a channel is dead now, ask `--debug-state`: it lists every `ps2client`
  with the console (`-h`) and the game (`execee host:<name>.elf`) its command
  line names, which is the same identity the Runner decides ownership by. If
  that ELF is not the project you are debugging, somebody else has the channel
  and your deploy will say so rather than stealing it.

  **`platform::killByName` is gone from the tree, deliberately.** Use
  `platform::processesNamed(name)` + `platform::killProcess(pid)` and decide
  ownership from the command line; a process whose command line cannot be read
  is never a target. Note the discriminator is the command line and not the
  working directory, even though cwd would be sharper (the deploy runs its
  server with cwd = `<project>/bin`): Linux answers that with one readlink of
  `/proc/<pid>/cwd` and Windows has no supported way to ask, and a key only one
  platform can compute is worse than a slightly weaker key both can.

  That leaves a bind for **scripted** hardware debugging: a probe needs the file
  server alive, but the editor that hosts it also drives `livedbg.cmd`, and two
  writers on that file is a known hazard. Break it by hosting the server
  yourself. **A game that is still running does NOT need a redeploy** — it is
  blocked on `host:` and resumes the moment a server answers:

  ```bash
  cd <projectDir>/bin && ../../tools/ps2client/bin/ps2client.exe -h <ps2-ip> listen
  ```

  `listen` serves the console's file traffic and nothing else — within seconds
  `livedbg.bin` starts advancing again and captures work.

  **Do not send ps2client COMMANDS at a console with a game loaded.** Measured
  the hard way: with a game running (or starving), any client that connects is
  immediately conscripted as its file server and the command never reaches
  ps2link — `reset` and `dumpmem` both returned -1 while the game's `host:` opens
  scrolled past. Attaching a `listen` server first does let a command through,
  and **the one that got through froze the game**. The reliable sequence is the
  runner's: nothing else attached, `reset` (exit 0 only when the link is free),
  then `execee`. And ps2link's extra commands are **not** the free lunch the
  help text suggests: on the pinned build `dumpmem` answers `EE: pkoDumpMem()
  write failed` (the destination file is created, zero bytes) and `scrdump`
  exits 0 having written nothing — vestigial pko-era plumbing, not working
  tools. Anything wanted from them is a **ps2link patch**, which is the normal
  workflow here: the console always runs OUR ps2link (`tools/ps2link/` clones a
  pinned upstream, applies `tyrax.patch` and builds it in Docker via
  `build.sh`/`build.ps1` — see docs/ps2link-setup.md).

  **ps2link is no longer hardware-only: it runs in PCSX2.** A SECOND, portable
  copy of the emulator (`-portable`, its own `inis/bios/logs`, so it cannot
  disturb a parallel session or the editor's own launches) with **DEV9 bridged**
  onto the LAN boots `ps2link.elf` and answers the real `ps2client` — same
  subnet, same ports, `reset` and `execee` included. A wedge then costs
  `Stop-Process` instead of a walk to the console, which is what makes a
  Run → Stop → Run A/B a two-minute scripted test: measured 2026-07-31, r4 falls
  through to the BIOS browser and drops off the LAN where r6 comes back and runs
  the payload again. The full recipe, the four gotchas (`[DEV9/Eth]` is the ini
  section, `EthDevice` is the bare adapter GUID, `host:` is served by PCSX2's
  HostFs relative to the `-elf` directory and NOT by ps2client, ping proves
  nothing in either direction) and the limits are in
  **docs/ps2link-setup.md — "Testing a change without a console"**. The limit
  that matters: **the emulator cannot produce an EE exception** — replayed the
  r4 `BadAddr 8` crash there and the `printf` returned normally, because main
  RAM starts at address 0, so a NULL dereference is an ordinary load. Faults,
  `crash.txt` and the crash handler stay hardware tests; sequencing, restarts,
  IOP reboots and the protocol do not.

  **ps2link is not entirely untestable any more.** `tools/ps2link/test/run.ps1`
  (`run.sh`) compiles the REAL patched `build/iop/net_fio.c` against stub
  IOP/lwip headers in `test/shim/` and drives it with a scripted fake socket —
  framing, EOF, short reads, buffer clamps. What makes it evidence rather than
  decoration is the `-Pristine` / `--pristine` mode: the same tests against the
  untouched upstream file, which must FAIL (it does, 7 of 18, three of them by
  spinning past a 2000-call `recv()` ceiling). Use this layer for any change to
  the `host:` protocol code before reaching for hardware; threads, the SIF and
  the GS are still console-only. Note the `#include "net_fio.c"` trick — the
  harness pulls the .c in so it can place `pko_fileio_sock`, which is static.

  Since r2 of the patch, several "the console is hung, hit Reset" failures are
  gone: a closed `ps2client` socket used to spin the IOP `host:` thread forever
  while holding its semaphore, an unexpected reply desynced the stream for good,
  and `pkoReset()` waited on an inverted `SifIopSync()` on every deploy. **r3**
  adds `spu2Silence()`, so the SPU2 no longer drones the dead game's voices
  through a reset — which means **"Stop on PS2" no longer deploys
  `tools/silencer/silencer.elf` and no longer sleeps ~7 s**; if you are timing
  Stop, that is why it got faster. The tool stays as a manual fallback for a
  pre-r3 console. Check the boot banner reads `TyraX ps2link r3` and the log has
  `SPU2 silenced` before blaming anything else. The
  `dumpmem`/`scrdump` uselessness above is NOT explained by any of that and is
  still open — r2 only stops the failure leaking a `host:` fd each attempt. (A
  tempting theory, recorded so it is not re-tried: that the EE side passes
  newlib `O_*` values where the wire wants `FIO_O_*` (`O_RDONLY` = 0, but
  `FIO_O_RDONLY` = 1). It is wrong — the engine's asset loads use plain
  `fopen("rb")` through the same path and work fine, so newlib values are what
  this `host:` expects.)

  (Verified: a session
  orphaned for 20 minutes came straight back, no reboot, no rebuild.) Only when
  the game is actually gone do you need the runner's two commands —
  `ps2client -h <ip> -t 10 reset`, then `ps2client -h <ip> execee host:<name>.elf`
  with `cwd = <project>/bin`, that second process being the file server for the
  whole session. Use the **main checkout's** copy of ps2client either way: a
  worktree path is a different binary to Windows Firewall and pops a prompt
  nobody is watching.

  With the server yours and the editor closed, a probe can pin each flush in
  turn and summarise the frame — which is how "my model shows 2 meshes" was
  traced to a bag flush full of terrain (PROGRESS 204). Since PROGRESS 205 the
  **flush map** makes that one read instead of a walk: `livedbg.bin` (snapshot
  **v4**) ends with a 64-byte stats block (FPS, flushes/quadwords/vertices to
  VU1, GS VRAM free/low-water/largest/resident, object counts, free EE RAM) and
  one 8-byte row per bag flush (qw, unpacks, verts, program). A ~60-line Python
  probe reads it — that is how the block was verified, cross-checking the VRAM
  figures against the game's own `VRAMSTAT` log line and the flush map's vertex
  counts against `--dump-vucap` of the same capture. **v3 snapshots still
  parse** (a console running an older build keeps working, minus stats), so
  when stats are missing the first question is "was the GAME rebuilt?".
  Free EE RAM is measured only when asked (command flags **bit 5**): the
  engine's measurement allocates every free block until malloc fails.
- **Flow-graph logic, without a pad or a screenshot**: a debug build with the
  *Live Debugger* preference on (docs/live-debugger.md) writes
  `bin/livedbg.bin` every 6 frames - per-node hit counters, a ring of recent
  fires, the flow variables and save values, the halted flag - and reads
  `bin/livedbg.cmd` (breakpoint list, halt/step, force-fire). Both are small
  fixed-layout binaries (`src/livedbg.hpp`), so **a ~40-line Python probe
  replaces the whole editor for scripted verification**: read the snapshot to
  assert which nodes ran how often and what the variables hold, and write a
  command to prove Pause freezes the counters, Step frame advances exactly
  one frame, or a force-fire runs a trigger's branch (that is how entry 191
  was verified). The key -> object/node map is `src/gen/livedbg.sym`; the
  editor and the probe must not both drive `livedbg.cmd` at once (the editor
  rewrites it whenever it goes missing or its state changes).

  **Prefer a C++ probe over a Python one here, and link the editor's own
  decoder**: `src/livedbg.cpp` has no GL/ImGui/project.hpp dependency, so a
  ~60-line `main()` compiled with **just that one file** (`g++ -std=c++20
  -static probe.cpp <repo>/src/livedbg.cpp -I<repo>/src` — `-static`, or the exe
  dies with `0xC0000139` looking for MinGW's DLLs) calls `loadSymbols` +
  `readSnapshot` and prints per-node hit counts with their node ids and types,
  every watch variable BY NAME, and the armed timers. A hand-rolled Python
  reader can disagree with the format; this one cannot. That turns "did this node
  fire, how often, and what did it leave behind" into a command — which is how
  the 84-node flow-graph expansion (entry 231) was verified: wire every new
  mechanism to an unattended trigger, have each write a **distinct predictable
  integer** into a flow variable, and read the lot back in one shot. `hashMatch`
  in that dump is the check that the ELF's symbol table is the one the editor
  thinks it is.

  Two things that dump makes clear and would otherwise read as bugs: a trigger
  whose exec output is **unwired** has a hit count of 0 (codegen does not
  instrument an empty chain) even though its bool/number outputs work fine; and
  an event's payload trailing the live counter is the **one-frame bus latency**
  showing up as a number, not a lost write.
- **Inspect what went to VU1**: arm a capture (Debugger > VU, or command flag
  bit 3 in `livedbg.cmd`) and the game writes `bin/vucap.bin`;
  `tyrax-editor --dump-vucap <projectDir>` prints the decoded chain (DMA tags,
  VIF codes, UNPACK destinations, the MSCAL entry point) and the first vertices.
  That CLI is how the decoder is verified without the GUI - a healthy capture
  shows `UNPACK V4_32 -> VU1 addr 0` for the scales, referenced `num=21` blocks
  for the double-buffered vertex data, and model-space positions with w=1.0. It
  also lists the **meshes** in the flush (a bag flush carries a dozen; the GUI
  draws one at a time), which **bag flush of the frame** the capture is, the live
  render resolution, and the findings the panel paints amber. **A project with no
  runnable flow-graph node generates no devkit layer at all**, so a scratch
  fixture needs a graph (`--apply-graph`) before it can capture anything -
  `live_debug.gen.cpp` being a 220-byte comment is the tell. Consecutive captures
  of the same draw are byte-identical in LENGTH (same bag, fixed 16 KiB memory
  tail); tell them apart by mtime or the frame in the header, never by size. A
  scripted probe selects the flush the same way the panel does: flags bit 3 arms
  a capture, bit 4 means "index in bits 8-23", and without bit 4 each capture
  walks to the next flush (that is how PROGRESS 201 was verified). **Delete
A stale `CMD_VERSION` in a hand-rolled arming script arms NOTHING, silently:
the game drops a command whose version it does not know
(`if (magic != CMD_MAGIC || version != CMD_VERSION) return;`), so the script
prints "armed" and `--dump-vucap` answers "no capture yet" - on the console
AND in the emulator, which makes it look like the transport. `arm-vucap.py`
was stuck on version 1 against a game at 2 for exactly that long. Check the
constant in `src/livedbg.cpp` before suspecting anything else, and note that
one arming that DOES land sets `vuCapPending` and the tap then refuses every
later one until the write finishes.   `livedbg.cmd` before booting a fixture** - a leftover command is applied at
  boot and eats the first capture, which reads exactly like an off-by-one in the
  walk. If
  you see tags like `refe qwc=32789` or float garbage, the walker lost sync (see
  the by-reference rule in tyra-engine-dev).
- **Symbolize an address from a running/crashed game**: `tyrax-editor
  --symbolize <projectDir> 0x...` runs the container's
  `mips64r5900el-ps2-elf-addr2line` against `bin/<name>.elf.sym`, the unstripped
  copy a DEBUG build keeps (`Makefile.base` writes it when the generated Makefile
  sets `KEEPSYM=1`; the shipped ELF is `strip --strip-all`ed, so a release
  project has nothing to resolve against). Needs the build container up.
- **Testing a crash is harder than it looks**: **PCSX2 cannot produce an EE
  exception at all**, so catching one is a HARDWARE-ONLY test (entry 246).
  Everything tried passed through unharmed there: a signed-overflow `add`, an
  illegal opcode, a write to address 0 (main RAM starts at 0) and a misaligned
  load. On a real console the reliable trigger is one line in a user-owned
  script - `volatile int a = 0x7FFFFFFF, b = 1; asm volatile("add %0, %1, %2" :
  "=r"(r) : "r"(a), "r"(b));` - which raises cause 12 and lands a real
  `bin/crash.txt`; `--symbolize` then names the exact source line. (Installing
  the handler no longer wedges anything - that was `ee_dbg_install(2)`, fixed in
  246.) What IS testable in the emulator: the report format
  (write a synthetic `bin/crash.txt` and let the editor parse + symbolize it),
  the TYRAX error block (a `.flownode` calling `TYRA_SOFT_ERROR` puts a real one
  in the game's log), and the heartbeat post-mortem (kill the game and watch the
  Debugger notice).
  The raw ps2link decoder has its own host harness: compile
  `tools/test-ee-exception.cpp` with `src/eeexception.cpp` and run it. It covers
  old/r7 line shapes, EE/IOP selection, near-null versus distant addresses and
  all 32 deterministic IDs. On hardware, r7 should add `TXE-EE-0012` to the
  forced-overflow report or `TXE-EE-0003` to a near-null write while retaining
  the original `Cause`/`BadVAddr`/`Status`/`EPC` line. That final delivery check
  cannot be claimed from PCSX2.
- **IOP compute** (docs/iop-compute.md): fully verifiable in PCSX2 - it emulates a
  complete IOP, so module load, SIF RPC, job results and the availability gate
  all exercise for real. A debug build's `bin/log.txt` carries one boot line
  (`IOP compute: ready. N job(s), ... bytes free on the IOP, round trip Nus,
  calibration Nus vs Nus on the EE`), which IS the gate reported as data - grep
  for it. **Run the negative test too**: turn the preference off, rebuild, and
  that grep must come back empty while the game still runs (the header's
  `available()` folds to a compile-time false), otherwise "the gate works" is
  indistinguishable from "the gate happened to be true". `TYRA_LOG` compiles out
  under `NDEBUG`, so a release build reports nothing by design - check a release
  build by confirming the ELF got smaller and the game still boots, not by
  looking for the line. Three claims PCSX2 canNOT settle and that must be
  written as hardware-pending rather than verified: the real EE/IOP performance
  ratio (PCSX2's IOP timing is not cycle-accurate), whether a long job makes
  audsrv audio crackle under real contention, and anything about a Deckard slim
  (PCSX2 emulates a pre-Deckard IOP). A module that loads but whose RPC never
  binds is almost always `sbv_patch_enable_lmb()` missing - see the doc; it
  reports success and loads nothing.
- **Prove a release build is devkit-free**: `tyrax-editor --audit-release
  <projectDir>` reads the built ELF and exits 0 (clean) / 1 (something leaked),
  printing text/data/bss so the debug-vs-release cost is a number. Every release
  build also runs it and logs the verdict. **Negative-test it too** - run it
  against a DEBUG ELF and confirm it fails and names the findings, otherwise a
  broken check reads exactly like a clean build (entry 193).
- **Live Logic patches without the GUI**: `livelogic.cpp` has no GUI
  dependency, so a ~100-line host harness (link it against the editor's
  `build/CMakeFiles/tyrax-editor.dir/src/*.obj` minus `app`/`viewport`/
  `gl_loader`/`main`, plus `vendor/ufbx/ufbx.c.obj` and your own
  `STB_IMAGE_IMPLEMENTATION` TU) can `project::load` a project, edit graph
  params in memory, `livelogic::compile` + `encode` and write
  `bin/livelogic.bin` - i.e. do exactly what `App::liveLogicTick` does. Combined
  with the Live Debugger's telemetry that gives a fully scripted end-to-end
  check of hot-patched logic: measure a node's fire RATE before and after the
  patch (entry 192). **When a patch half-works** (the visible effect lands but
  debug keys/state look wrong), suspect the wire STRIDE first, and check that
  `build/tyrax-editor.exe` was rebuilt before the `--build` that generated the
  game's parser - a stale editor binary generates a stale interpreter.
- **The log panels' severity split** (docs/log-panels.md): `logview.cpp` is a
  pure function of text - no ImGui, no `Project` - so which bucket a line lands
  in is checkable from a 40-line harness (`g++ -std=c++20 -Isrc harness.cpp
  src/logview.cpp`) fed a realistic build log, no editor needed. Assert TWO
  things there, because both broke while it was written: that the counts are per
  ENTRY (a gcc error plus its snippet is one error, not four), and that parsing
  the log **one line at a time** through `parse(log, from, state, out)` +
  `appendPartial` gives byte-identical results to one-shot parsing - the panels
  classify incrementally while a build streams, and the carried continuation
  state is what a chunk boundary breaks. The panel itself is then a `--ui-script`
  job (`click 'Output/3 errors'`, `expect-unchecked 'Output/Select text'`), with
  one catch: the **Debug** window is a dock TAB behind Output in every built-in
  layout, and a docked tab is an unnamed item, so no script can select it -
  verify it by temporarily pointing that layout's `pendingFocusWindow_` at
  `"Debug"`, screenshotting, and reverting.
- **The editor window sometimes renders WHITE on this machine** (title bar
  only, capture is blank) - a GL present quirk, not a code regression. The
  check that settles it costs 30 seconds: capture
  `D:	yra-editoruild	yrax-editor.exe` (the main-repo baseline binary)
  the same way. If that is blank too, GUI visual verification is unavailable
  for this session: say so in PROGRESS rather than claiming a visual check
  that did not happen.
- **Audio**: the *editor's* own audio (the Drone Generator's audition,
  `src/audiopreview.cpp`) is testable directly — a host harness can open the
  device and print peak levels (PROGRESS 210), and the generator's DSP needs no
  device at all: link `dronegen.cpp` alone, render a preset and measure the
  samples (automation included — PROGRESS 211). For the GAME's audio, EE-side
  logs are invisible, so meter the PCSX2 process instead —
  on Windows the WASAPI session peak meter (e.g. via `AudioMeterInformation`),
  on Linux `pactl list sink-inputs` (the PCSX2 sink input's volume/peak, or a
  short `parec` capture of the monitor source). Silence vs bursts at expected
  times proved music/sfx features before; a by-ear speaker check stays with the
  human.
- **Two-player modes** (docs/multiplayer.md): the split/shared toggle is
  testable with no controller at all through the Remote Pad - give the scene two
  Player objects and a pause menu with the "Player count" option block, then
  `--pad <dir> "press start; wait 0.5; press cross"` and screenshot: the frame
  visibly flips between full-screen and the top/bottom split (or the pulled-back
  shared camera). **Pad-2 hot-join is now scriptable too** (`pad 2; press
  start`) - it no longer needs a second physical pad in PCSX2's Pad2 slot, since
  the overlay is applied to the game's own second connector.
- **Flow-graph / gameplay logic**: an `On Button` / `On Action` trigger is
  reachable unattended now (`--pad <dir> "press cross"`), so prefer that over
  rewiring the behavior to `On Start` / `Every N Seconds` just to test it. What
  still needs a human: mouse FEEL, analog ramps judged by eye, and the editor's
  own on-screen pad being CLICKED (the panel writes through the same
  `livepad::write` the CLI does, but a synthetic click into the editor is its own
  problem) - say so in the commit message, that's the established convention.

### The unattended input test, end to end

The whole recipe, on Windows, with nothing focused and no human. Every step is
described above; this is the order that works, and the shape a PROGRESS entry
about a pad-driven feature should be able to quote.

```powershell
$P = "$env:TEMP\tyra-editor-test\padtest"      # short path - PCSX2 needs it
$S = "<scratchpad>"
build\tyrax-editor.exe --new padtest "$env:TEMP\tyra-editor-test" 100 100 fpp
build\tyrax-editor.exe --build $P --run        # boot it
Start-Sleep 22                                 # Tyra logo + splash + scene load
$shot = ".claude\skills\tyra-testing\scripts\screenshot-window.ps1"
powershell -File $shot -ProcessName pcsx2-qt -OutFile "$S\idle1.png"
Start-Sleep 3
powershell -File $shot -ProcessName pcsx2-qt -OutFile "$S\idle2.png"   # CONTROL
build\tyrax-editor.exe --pad $P "stick r 110 0; wait 1.5; neutral"
powershell -File $shot -ProcessName pcsx2-qt -OutFile "$S\turned.png"
build\tyrax-editor.exe --pad $P "stick l 0 -127; wait 2.5; neutral"
powershell -File $shot -ProcessName pcsx2-qt -OutFile "$S\walked.png"
Start-Sleep 4
powershell -File $shot -ProcessName pcsx2-qt -OutFile "$S\idle3.png"   # RELEASED
```

The cheap version of the same run is one `-Watch` (above) over the whole drive:
it counts the pixels for you, per frame, and hands back one sheet instead of
five images — the four bullets below still apply, they are just columns then.

Then count changed pixels between the pairs with a few lines of PIL
(`ImageChops.difference(...).get_flattened_data()`). Four things make this a real
test rather than a screenshot:

- **the idle pair is the control.** Without it "the picture changed" proves
  nothing. Measured on this fixture: 3 s of idle changes ~600 px and every one of
  them is inside PCSX2's own status bar (the FPS/EE numbers) - so anything in the
  hundreds of thousands is unambiguously the game.
- **turn before you walk.** A straight walk over the flat checkerboard maps the
  repeating pattern onto itself and can change almost nothing; the yaw turn is
  the loud signal (~197k px here, vs ~1.4M for a 2.5 s walk after it).
- **the trailing idle shot proves the RELEASE.** Back to status-bar-only
  (~1.6k px) is what shows the pad was let go rather than the input having simply
  stopped arriving - the one failure mode a "did it move?" test cannot see.
- **crop the status bar out** if you want a cleaner number: it is the only thing
  moving in an idle frame, so its rows are pure noise for every comparison.

### Recording a run and proving it reproduces (docs/input-replay.md)

The pixel-diff recipe above answers "did the game react". This answers the
harder one - "did it do **the same thing** as last time" - and it needs no
screenshots at all, because the game checks itself and the exit code is the
verdict. Requires the debug profile and `"inputRecorder": true` in the `.tyra`.

```bash
# Record. --pad takes the same script the --pad command does; --seconds is a
# FLOOR, so idle frames after the script still get recorded.
tyrax-editor --record $P recordings/smoke.tyrarep \
    --pad "wait 6; stick l 0 -127; wait 3; press cross; wait 1; neutral" --seconds 14

# Perform it again. 0 = reproduced exactly, 3 = diverged, 1 = could not run.
tyrax-editor --replay $P recordings/smoke.tyrarep ; echo "exit=$?"
```

`--replay`'s exit code is the whole point: a recording is a regression test for
a **play session**, which is the thing `--pad` alone could never be (it can
drive a game, but nothing afterwards could say whether the game did the same
thing). The game logs its own verdict, and every line it prints is prefixed
`Replay:` - one anchor for a grep over `bin/log.txt`:

```text
Replay: finished 705 frames, 0 divergences
Replay: finished 705 frames, 304 divergences (first at frame 400)
Replay: diverged at frame 400: pos (0 1.8 10.301) yaw 0 pitch 0, expected (0 1.8 10.5) yaw 0 pitch 0
```

Three checks make this a real test rather than a smoke test, and all three were
run on the branch that added it:

- **Read the recording back before trusting the replay.** A file of 705
  all-neutral frames replays perfectly and proves nothing. `--replay-dump
  <file.tyrarep>` prints the timeline without running anything - every button
  press and every jump in the fingerprint too big to have been walked, frame
  numbers on both - and with a frame range (`--replay-dump f a b`) the raw
  per-frame view, sticks included. Read it against the `Portal:` / `Pick:`
  lines the game writes into `bin/log.txt` (docs/devkit.md): that pairing is
  what turns "it sometimes throws me across the room" into "the grab is frame
  390 and frames 391-407 move 0.75 of a unit each with the stick CENTRED".
  Recordings made since 1.85.0 carry those events THEMSELVES, so the dump
  prints "grabbed object 38" beside the press with no emulator involved, and a
  replay reports a missing one by name instead of as a position delta.
  Assert the stick really left centre, a button was really held,
  and the fingerprints really move. On the FPP fixture: 208 frames with the
  stick off-centre, 7 with a button, 669 of 705 carrying a fingerprint (the first
  ~36 are boot, where scripts have not started), player z 0 -> 20.8, and `dt`
  ranging 0.020..0.080 - the loading hitches, recorded.
- **Tamper with it.** Change ONE frame's axis byte and re-encode (so the CRC
  stays valid - the test is "different input, different run", not "damaged file
  refused"). It must come back `exit=3` and name that exact frame. Measured:
  changing frame 400's left-stick vertical gave `first at frame 400`.
- **Fight it with the Remote Pad.** Run `--pad "hold left; wait 8"` from a
  SECOND process against a replaying game. It must still report 0 divergences -
  that is what proves `Pad::setState`'s overwrite beats `injectVirtual`'s
  overlay, and it is the one property a single-process test cannot see.

A fourth is worth running on any project with a runtime procedural volume set to
*a new world every run*: the seed is the one non-deterministic number the game
asks for, so grep `bin/log.txt` for `Procedural <name>: N instances, seed S`
after both runs and check S is identical. On `examples/cube`: 27 instances, seed
329243691, both times.

### The motion gate: does the picture survive being MOVED?

**Every check above this line freezes the camera.** That is what makes them
reproducible, and it is exactly what makes them blind. Four defects on the
upscaler branch reached the owner because no harness could see them:

| defect | why every gate missed it |
|---|---|
| the jitter shake | the sampler used an **even frame stride**, so every capture landed on the same jitter phase and it reported a perfectly still picture |
| terrain streaking at grazing angles | nothing ever *looked* at a moving ground plane |
| BLSS x frame extrapolation tearing | **parked, all four arms are indistinguishable**; it exists only in motion |
| black frames with triple buffering | found because a human happened to watch an agent's emulator |

**A frozen fixture buys repeatability at the price of a whole class of faults.**
The motion gate is the other half:

```powershell
# one arm = one four-leg run of the fixed route
powershell -File .claude\skills\tyra-testing\scripts\motion-gate.ps1 `
    -Project $env:TEMP\tyra-editor-test\mgate -Out <scratch>\armB -NoAnalyse
# then compare it against the arm with ONE knob changed
python .claude\skills\tyra-testing\scripts\motion-gate.py <scratch>\armB `
    --baseline <scratch>\armC --bands 8
```

`motion-gate.ps1` captures; `motion-gate.py` decides (and is the cross-platform
half - point it at any burst directory, so a Linux capture can feed it). Exit 0
= nothing flagged, 1 = something flagged, 2 = the burst is not usable. A
four-leg run is ~25 s of capture and ~1.5 GB of raw frames; analysing two arms
is ~3 min.

#### The fixture

`scripts/routecam.cpp` is the route: a **global script** (`TYRA_SCRIPT`, no
attachment) that drives `ctx.cameraOverride`/`cameraEye`/`cameraAt` from its own
**frame index**, in four 200-frame legs that close into a loop -

| leg | what it is | what it is for |
|---|---|---|
| `hold` | parked at one pose | the parked stability gate, as a leg: the noise floor, and the one place where "the picture moved" needs no argument |
| `pan` | 50 deg of yaw | a near-rigid lateral move - the cleanest case for the residual |
| `dolly` | 6 units forward, camera dropping 1.6 -> 0.9 | textured ground at a **grazing angle**, and a zoom that has no global translation at all |
| `return` | the way back | reverse dolly plus reverse pan |

Copy it into a fixture project's `src/scripts/`, fix the namespace, and set:
**`displayMode: progressive`** (interlaced alternates fields, which is a
period-2 signal by construction), **`showFps`/`showMemory`/`showProfiler` off**
(a live frame counter inside the picture is pure noise), **`liveDebug` on** (the
gate reads the game's frame counter out of `bin/livedbg.bin`), and the emitters
left **RUNNING** - one of the four faults lives in exactly that combination.
`examples/upscaler-lab` copied to a short path is the fixture this was built and
measured on.

#### Determinism: a frame-indexed route, and the pad as a ONE-SHOT trigger

The Remote Pad refreshes at 25 Hz off the **host** wall clock, so a stick lands
at a different frame offset in every run - which is why every measurement on
this branch used a frame-indexed script camera instead. This gate does the same:
the route is a pure function of the script's frame index, so two runs traverse
identical content. **The pad's only job is to zero that index once.** A one-shot
event's arrival jitter shifts the whole route equally instead of perturbing each
capture, and if the press never lands the route still runs - only its phase is
unknown. Three things fell out of building it:

- **`getClicked()` did not reach a global script from `--pad`.** Measured: a
  `press cross` reset nothing and three runs landed at three different route
  phases; the same script reading **`getPressed()` with its own edge** resyncs
  every time. `livepad::tick` raises `clicked` inside the frame it polls, so
  anything reading it on the wrong side of that call never sees a remote press
  at all. Use `getPressed()` and find the edge yourself.
- **Schedule the legs in GAME FRAMES, not seconds.** The emulator does not run
  at 100 % and its rate is not constant: this fixture measured 50-61 fps across
  its own four legs, and **28.8 fps with frame extrapolation on** (the world
  runs at half rate by design). Wall-clock scheduling walks the burst out of the
  leg it belongs to within one loop; polling `livedbg.bin`'s frame counter
  between bursts does not, and costs nothing.
- **A parked leg whose picture is bobbing measures as "moving".** Take
  parked-vs-moving from the ROUTE (the leg's name), never from the measurement,
  or the gate switches to the moving-leg statistic and discards the one finding
  that needed no argument at all.

#### The statistic, which is the hard part

Particles on `upscaler-lab` change more between frames than the artefact the
parked gate hunts, and a walking camera moves every pixel. "% of pixels that
changed" is not a signal here, it is a description of the route. So the gate
does not measure the difference between two captures - it measures **the part of
that difference that a rigid move of the whole picture cannot explain**:

```
d       global displacement, by phase correlation (integer + sub-pixel)
raw     mean |A - B|                      <- dominated by the route
mc      mean |shift(A, round(d)) - B|     <- what the move did not explain
mc/raw  the unexplained FRACTION - scale-free, so it does not care how much
        time passed or how far the camera went
```

Legitimate motion lands in `d`. Parallax, disocclusion and the emitters put a
floor under `mc`, and that floor grows with the amount of change, which is what
dividing by `raw` removes. Each defect is then something a rigid move cannot
express - and each has its own column:

- **a bob** is a displacement on top of the route. On the `hold` leg it is the
  ENTIRE displacement, reported in pixels, needing no threshold argument. `mc`
  compensates only the INTEGER part on purpose, so a sub-pixel bob stays in the
  residual rather than being absorbed by the estimator meant to find it.
- **a tear** is two displacements in one picture. Correlate horizontal BANDS and
  look for a **step**, not for disagreement: forward motion makes every band
  disagree with the whole frame (measured: dy of 0,0,0,0,+3,+6 sky to ground,
  every frame of the dolly leg), so the statistic is the largest adjacent-band
  jump *in excess of* the typical one. A band votes only when its own
  correlation is at least 0.4 as confident as the whole frame's - the good bands
  of a panning frame score 0.65-0.85 and the two that reported a bogus 30 px
  scored 0.26-0.33, so an absolute floor does not separate them.
- **a black frame** is a luma collapse. No statistic; just say it.
- **streaking** is spatial, so every residual is reported PER BAND as well:
  "the ground band is 6x the sky band" is the shape that artefact makes.
- **something that stopped being DRAWN** is a per-tile question, and it is the
  one that hands over a diagnosis. When a hardcoded `ZBUF` mask made a
  full-screen pass stamp depth through the texture heap, the tell was not the
  missing terrain everyone was looking at - it was that the **crosshair** had
  gone too, in an arm whose terrain was untextured. On the `hold` leg both arms
  are parked at the SAME pose, so their per-pixel MEDIAN frames (the median
  removes the particles) compare tile by tile with no alignment and no
  statistics: a tile that changed while its local variance collapsed **stopped
  being drawn**; a tile that changed and kept its detail merely looks different,
  and is reported as the much weaker thing it is.

**Runs are compared as DISTRIBUTIONS over the same route, per leg** - never
capture k against capture k. The captures are not frame-locked to anything (see
below), so a paired comparison would report the sampler's own phase as a
finding. **Change ONE knob between the arms** and the route, the emitters and
the reconstruction are common mode; a verdict the baseline also produces on the
same leg is dropped rather than reported.

#### Rules this branch paid for, and that the scripts encode

- **CONSECUTIVE CAPTURES, NEVER A STRIDE.** The capture loop sleeps for nothing.
  It reports the interval it achieved (measured: **48-59 Hz** through
  `PrintWindow` against a 50-60 fps game, i.e. ~1.0-1.3 game frames per capture)
  and **warns when that lands within 0.04 of a whole number of frames** - an
  even stride samples one phase of a period-2 artefact forever, which is exactly
  how the shake survived its first harness.
- **A ROUTE SAMPLED BY `--capture-frame` NEEDS A LENGTH COPRIME WITH THE
  ADVANCE.** The capture path freezes the game for a fixed spell, so the game
  advances almost exactly the same number of frames between two
  `--capture-frame` calls. Give a frame-indexed camera route a round length and
  the two are commensurate: every run walks the same handful of poses forever.
  Measured on a console A/B of `examples/showcase` - a 1920-frame route sampled
  eight distinct poses, and three DIFFERENT builds produced digit-identical
  score sequences, which reads exactly like "the change did nothing". A prime
  route length (1913 was used) walks the whole route instead, and because the
  advance is deterministic every arm still walks it in the SAME order - which
  is what makes two builds comparable frame by frame. Confirm the alignment
  rather than assuming it: search a small offset window for the minimum mean
  |diff| and check it lands on 0.
- **`-PrintWindow` by default.** A GDI `CopyFromScreen` reads the SCREEN, so an
  occluded window captures whatever is physically in front of it - that once
  grabbed the owner's browser instead of the emulator and produced a perfectly
  plausible table. PrintWindow reads the window's own content, raises nothing
  and steals no focus. **Select the emulator by the project on its command
  line** (`-Project` does it; `-ProcessName` takes the first of several
  worktrees' emulators).
- **INSTRUMENT OUTSIDE THE LOOP YOU ARE PERTURBING.** The game's frame counter
  is read from `bin/livedbg.bin` once before a burst and once after, never per
  capture, and the per-capture index is interpolated and labelled as an
  estimate. Adding 24 per-frame log lines inside the boot-banner loop moved the
  black-frame defect's trigger and made it vanish; 45 HostFs reads a second is
  the same kind of poking.
- **`Start-Process -ArgumentList` does not quote its array elements**, so a
  `;`-separated pad script arrives as loose argv and the driver dies on a stderr
  nobody reads - which looks exactly like a dead pad channel. The `--pad` call
  lives inside the `.ps1`, and **its stderr and exit code are read out loud**.
- **A frame missing geometry entirely is a different question from a frame
  drawing it wrong.** The gate writes the two frames of its worst capture plus
  the 8x-amplified unexplained residual into `<leg>/look/`, because that
  distinction discarded two wrong theories in an hour and only a picture answers
  it.
- **Take the crop ONCE** and never `-Trim`: a crop that follows the content
  re-registers a picture that slid by a line into an identical image. The crop
  is found from the first frame of the first arm and reused for both (`--box`),
  and it needs a *coverage* rule rather than a bounding box - PCSX2's own FPS
  readout sits in the letterbox, and one line of thin white text drags a plain
  bounding box back over the black bars.

#### What it caught, and what it could not (2026-08-11)

**The acceptance test is retrospective**: a gate that cannot flag a defect we
already understand is not a gate, and saying so is a better outcome than tuning
a threshold until something trips. Fixture `examples/upscaler-lab` copied to
`%TEMP%\tyra-editor-test\mgate`, PCSX2 software renderer, progressive 480p,
emitters running, 110 captures per leg. **Arm C is the reference** (BLSS on,
`blssJitter` off, no extrapolation - the shipped default) and every other arm is
**one knob** away from it.

| arm | leg | measurement | verdict |
|---|---|---|---|
| **C** reference | hold | move **0.00 px**, raw **0.120/255** | the noise floor, with the emitters running |
| | pan | move 4.12 px, mc/raw 0.514 | - |
| | dolly | no global shift at all; band mc ramps 0.22 -> 14.7 sky to ground | the zoom signature |
| | (own flag) | PERIOD-2 on `pan`, 74/34 at 0.121 | present in EVERY arm, so dropped from every comparison |
| **B** `blssJitter` **on** | hold | **5.34 px** of displacement per capture pair on a PARKED camera; mc **43.2x** the reference | `PICTURE MOVES`, `WORSE WHEN PARKED` |
| | pan | **2.41x** the reference's unexplained residual | `WORSE IN MOTION` |
| | dolly / return | mc/raw splits **53/56 at 12.1x** and **55/54 at 7.2x** | `PERIOD-2`, new against the reference |
| **D** BLSS **x** frame extrapolation | (whole run) | the world rate halves to **28.8 fps** by design | frame-scheduled legs absorbed it with no change |
| | hold | 0.24 px on a parked camera; mc **26.7x** the reference | `PICTURE MOVES`, `WORSE WHEN PARKED` |
| | return | **2.24x** in motion; band mc **0.37 sky -> 29.6 ground, an 80x ratio** | `WORSE IN MOTION` - and that ratio IS the grazing-angle ground artefact, localised |
| | dolly | mc/raw splits **50/59 at 5.3x** | `PERIOD-2`, new against the reference |

**Run to run it repeats**: a second, independent capture of arm D on the same
build read **26.93x** against the same reference where the first read 26.66x,
and 0.23 px of parked displacement against 0.24. That is the number that says
the sampler's own phase is not in the answer.

Three things in that table are worth more than the numbers:

- **The jitter shake is caught on the parked leg AND in motion**, which is the
  whole point - the parked gate could only ever see the first.
- **BLSS x extrapolation separates even PARKED, at 26.7x** - and the reason is
  the fixture rule everything else fought: the **emitters are running**. Every
  other frame is synthesised and a synthesised frame freezes the particles, so
  the arm that froze the emitters for repeatability is exactly the arm in which
  all four configurations look identical. Extrapolation is also a period-2
  process by construction (real, synthetic, real, synthetic), which is why the
  clustering comes out perfectly balanced.
- **The gate flags the reference arm's own `pan` leg** (74/34 at 0.121, 4.0x).
  That is honest and it is not the upscaler being exonerated: it is either the
  24 fps model animation stepping under a 60 fps camera or BLSS' temporal pass
  under motion, and this instrument cannot tell those apart. It is reported as
  the baseline's own flag and subtracted from every comparison, which is what
  keeps it from being read as a finding about the arm under test.

**Forcing the refused combination.** BLSS x frame extrapolation is a build-time
`#error`, and the whole refusal lives in one generated TU:
`--refresh-gen` writes `src/gen/blss_interlock.gen.cpp` (and deletes it the
moment the clash is gone). So a scratch fixture gets past it by **deleting that
file and then building in the container by hand** - `--build` would regenerate
it:

```powershell
tyrax-editor --refresh-gen $P            # prints "[blss] BUILD WILL BE REFUSED"
Remove-Item "$P\src\gen\blss_interlock.gen.cpp"
docker compose --project-directory $P -f "$P\docker-compose.yml" up -d
docker compose ... exec -T compiler sh -c "rsync -a --delete --exclude=.git --exclude=obj --exclude=bin /host/ /src/"
docker compose ... exec -T compiler sh -c 'cd /src && make -j$(nproc)'
docker compose ... exec -T compiler sh -c "rsync -ac --include=*/ --include=bin/** --exclude=* /src/ /host/"
```

**What it could NOT do.**

- **The black-frame / triple-buffering defect was not reproduced.** Its fix is
  three hunks inside `vendor/tyra`, and reverting them was out of this change's
  scope. The DETECTOR is verified instead, against a real burst with three
  captures blacked out: it named all three by capture index, route leg, time,
  game frame and file. That is a check of the test and its reporting, not of the
  defect - and the difference matters. What says the capture path would see the
  real thing is the fix's own diagnosis: three of eight consecutive PrintWindow
  captures came back black.
- **"What stopped being drawn" refuses to answer on a bobbing leg**, by design.
  A shaking picture smears its own median, local variance falls everywhere, and
  the tile test then reports the whole textured half of the frame as gone - 41
  tiles on the jitter arm, none of which stopped being drawn. So it prints
  `NOT ASKED` above 0.5 px of bob. Fix the bob, then ask.
  Even below it, read the tile list as a SHAPE rather than a count: a handful of
  scattered tiles in the sky and at the edges is the translucent particle field
  reconstructing differently between two arms (three GONE and three NEW on the
  extrapolation arm, all of them haze), while the case this exists for - the
  terrain, or a crosshair - is a contiguous block or a lone tile that holds a
  sprite. `--tiles-x/--tiles-y` set the grain; 24x18 is ~40 px here.
- **It cannot separate "the scene legitimately animated" from "the
  reconstruction hiccupped"** inside one arm - see the reference arm's own `pan`
  flag. The arm comparison is what makes a finding, and that needs a second
  build.
- **PCSX2 only.** Admissible for correctness (which is all this measures);
  never quote a GS-fill or per-function number from it.

### Measuring a console-only flicker: the failure-rate fixture

Some corruption exists only on a real PS2 and only in SOME frames of a static
scene (the 1.81.1 slot-pool race: a lamp's corona as a sliver in 4-19 of 30
frames, never in PCSX2). A single `--capture-frame` per build is then a coin
toss dressed as a verdict, and two builds photographed once each will "differ"
for no reason. The fixture that works:

1. **Pin the run**: an input replay (`bin/replay.in`, docs/input-replay.md)
   pins `dt`, and a tiny script parks the camera on a fixed pose from a frame
   number on (`examples/showcase`'s `vantagecam.cpp` shape: pose A until frame
   1400, pose B for ever after). The same pose then renders for the rest of
   the run, so every capture is of the same picture.
2. **Sample, don't shoot**: wait for `--debug-state` to report a frame past the
   park, then take 24-30 free-running `--capture-frame`s a few seconds apart.
3. **Score each against ONE reference** of that pose (a build known good, or
   PCSX2) with the HUD rows masked (`d[:70,:] = 0`; the FPS/MEM text differs
   between builds), and report `pixels > 40` per sample. The number is the
   **rate**, and the distinct values tell you how many interleavings there
   are (a race gives a small discrete set; garbage gives all different).
4. **Bisect with barriers, not theories**: an arm per synchronisation point
   (GS FINISH after every bag, a VIF1 FLUSH packet the EE waits for, a FLUSH
   in the VIF stream only, one wait at one suspected site), 24+ samples each,
   read the FPS off the HUD too. In 1.81.1 only the arms where the EE waited
   fixed it - that single fact located the writer.

Three traps: the fixture compares CONTENT, so both arms must be the same
project directory (two scratch copies with a moved object "differed" by exactly
one "PICK UP" prompt and cost a day); `--capture-frame` resumes a halted game,
so never mix it with halt/step walking inside one sample series; and
`--debug-state` reads `bin/livedbg.bin`, which the PREVIOUS run left behind at
its last frame - delete it before launching or the "past the park" wait
returns at once and the series photographs the moving camera.

### The shadow A/B rig: one command per switch

Dynamic shadows (docs/shadows.md, docs/flashlight.md) are the case the layers
above are awkward for: the change is a **switch**, the evidence is **where the
picture got darker**, and the honest test is the same authored frame rendered
twice with one setting moved. Two scripts make that one command.

```powershell
# 1. the fixture, once - headless, no Docker, SHORT path
powershell -File .claude\skills\tyra-testing\scripts\make-shadow-fixture.ps1 `
    -Editor build-dev\tyrax-editor.exe -Force

# 2. the A/B, per switch
powershell -File .claude\skills\tyra-testing\scripts\shadow-ab.ps1 `
    -Editor build-dev\tyrax-editor.exe `
    -Project $env:TEMP\tyra-editor-test\spotab `
    -Vantages $env:TEMP\tyra-editor-test\spotab\vantages.json `
    -Toggle spotShadowVolumes -Values true,false `
    -OutDir <scratchpad>\spotab
```

`-Toggle` is any key the manifest writes on a line of its own —
`spotShadowVolumes`, `flashShadowVolumes`, `blobShadows` — and it is **inserted**
when the file does not carry it, which every project that never touched the
setting does not. **`bakedShadows` is the one toggle that needs a step in
between** (docs/shadows.md): it reads a CACHE, so patching the key alone
switches a feature the project has no bake for. Run
`tyrax-editor --bake-shadows <project>` once with the key true, then A/B it —
the cache is content-hashed and survives the toggle going false and true again,
so one bake serves every row of the run. For each (value x vantage) the rig patches the setting and the
Player's pose, runs `--build --run` under a hard timeout, waits `-Settle`
(14 s), screenshots **the emulator whose command line names this project**,
greps the game's own `bin/log.txt` for `Assertion` / `=======` banners, and
writes `report.md` with a per-row table plus a delta table. Build logs and a
copy of each boot's `log.txt` land beside the screenshots.

**The fixture** (`%TEMP%\tyra-editor-test\spotab`, from the `fpp` template):
flat 100x100 terrain, **two** lamp+caster+wall groups 20 u apart — a spot light
4 u up (half-angle 30, radius 12, `"shadowVolumes": 0` so the PROJECT switch is
what decides), a 1.5 u box 0.9 u off the cone axis, an 8x4x1 wall 3 u behind it
— and a frozen Player with the flashlight on. Two groups because the
interesting failure of a per-light feature is not "does one lamp work" but
whether the second one starves: the count band is one buffer for the whole
frame. `vantages.json` frames lamp 1 from 8 u, **both** groups from 20 u back
midway between them (from 8 u they are 51 degrees off the axis and a 60-degree
frame holds neither), and lamp 2 from 8 u.

Five things it had to get right, each of which produced a confident, wrong
answer first:

- **A torch that sits on the eye casts no visible shadow at all.** The camera
  occludes exactly what the light does, so every shadow hides behind the thing
  casting it and both switch positions photograph identically — measured, with
  the volumes demonstrably working: **d centre 0.004, d lower third 0.000**. The
  fixture drops the torch by the clamp's full metre (`offsetDown`) and 0.6 m to
  the side, which puts the caster's shadow on the wall as a band ABOVE its own
  silhouette. Same trap for a spot: a light co-located with the camera is not a
  test.
- **A new project applies an AMBIENCE PRESET on top of its settings.** `--new`
  ships one ("Default", blue sky, ambient 0.55) with `defaultAmbience: 0`, so a
  manifest that says `ambient: 0.1` still renders a sunny afternoon and every
  shadow is washed out. The fixture sets `defaultAmbience: -1`.
- **`-Trim` cannot be used, and neither can a plain content bounding box.** The
  crop is found from the FIRST capture and reused for every one after it (the
  motion gate's rule: a crop that follows the content re-registers two different
  pictures into the same rectangle). Finding it needs a **coverage** rule rather
  than a bounding box — PCSX2 paints its own `FPS 58.35 [P]` overlay inside the
  black letterbox, and that one line of thin text stretched the measured picture
  from 959x691 to 959x829, which put the FPS-strip region on pure black.
- **`powershell -File` does not split `-Values true,false`**, so the rig gets one
  string, writes `"key": true,false,` into the manifest, and the build fails with
  `spotab.tyra is malformed` — which points at nothing. It splits on commas
  itself now.
- **A region metric reports 0.0000 for "nothing changed" AND for "the subject
  was not in my rectangle."** The `between` vantage frames two lamp groups, so
  both sit at the EDGES: its centre region read exactly 0.0000 for a switch the
  whole frame scored 0.00005 on, against a 0.00000 control. There is a
  whole-frame column for that reason — read it first, then the regions to say
  *where*.

**Read the numbers, not the pictures.** Each row reports the mean luma (0..1) of
the **whole frame**, of the **centre region** (the caster and the wall behind
it) and of the **lower third** (the ground), plus the **ink coverage of the FPS
strip** — which is a liveness check and NOT a reading of the counter: a black
window measures as a beautiful shadow everywhere, and 0.000 ink is what catches
it.

**Pass the same value twice for the noise floor.** `-Values true,true` boots one
configuration twice; the delta table is indexed by variant, so the second row is
what two boots of an unchanged project differ by. A delta smaller than that is
not a finding. Measured on this fixture (frozen camera, `progressive` display,
`--pad` never touched) the noise floor is **exactly 0.00000** — nine boots
across three vantages produced byte-identical means for the two `false` arms, on
every region. That zero is what makes a 0.0134 mean something.

**Pass ONE value and a line of vantages and the same rig is a WALK** — which is
how you answer "from where does this shadow stop being drawn at all", a question
no A/B of a switch can reach. The vantages are then not three views of one
subject but one subject seen from a sequence of standpoints, and the column to
read is `centre mean` against the vantage name. That is how the projected-shadow
slot flicker (1.70.1) was found: `examples/night-walk` copied to a short path,
its twelve `projShadow` casters left alone, the Player walked sideways past the
shed at x = 0, 4, 6, 7, 7.5, 8, 9, 10 with each pose aimed at the shed's base,
`-Toggle showFps -Values true` (a no-op key set to what it already was, so the
rig runs exactly one arm). The shed's ground shadow is a hard-edged black quad
through x = 7.5 and entirely gone at x = 8.0 — frame mean 0.10289 → 0.11360,
centre 0.187 → 0.216, the picture getting BRIGHTER as the shadow left. Half a
unit sideways, and the numbers say which half-unit. Two things that made it
work: aim every vantage at the same world point (compute the pitch and yaw per
standpoint rather than reusing one rotation, or the subject walks out of the
measured region and a real change reads as a confident 0.0000), and RENAME the
scratch copy's project, because a Docker container is named after the project
and the owner may be building the original in their own checkout at the same
time (renaming means fixing the namespace in `src/scripts/*.cpp` too, or the
Runner's pre-flight refuses the build).

**Everything that can reach Docker is bounded** and killed with its children on
timeout, because a `docker` call on this machine blocks forever instead of
failing. And nothing is ever killed by name: the emulator the rig captures and
closes is the one whose `-elf` names the project, the same discriminator
`Runner::killEmulatorsFor` uses — a parallel worktree's PCSX2 is neither
captured nor reaped.

**Windows only so far**, like `motion-gate.ps1`: the capture is
`screenshot-window.ps1`, the measurement is System.Drawing and the emulator is
found through `Win32_Process`. Nothing in the design is platform-specific — a
Linux twin swaps the first for `wayland-control.py shot --area`, the second for
ten lines of PIL and the third for `/proc/<pid>/cmdline`. Say which OS a
reported number came from.

#### Proven on the flashlight (2026-08-21)

The spot runtime does not exist yet, so the rig was proven on
`flashShadowVolumes`, whose volumes have worked since 1.62.0. Nine boots
(`-Values true,false,false` — the repeated value is the control), three
vantages, PCSX2 software renderer, 959x691 picture, **all nine logs clean**:

| vantage | frame mean, `true` -> `false` | d frame | d centre | control (arm 2 - arm 1) |
|---|---|---|---|---|
| lamp1-8u | 0.14608 -> 0.14846 | **+0.00238** | **+0.0134** | 0.00000 |
| between  | 0.11111 -> 0.11115 | +0.00005 | 0.0000 | 0.00000 |
| lamp2-8u | 0.13705 -> 0.14004 | **+0.00299** | **+0.0173** | 0.00000 |

Turning the volumes OFF makes the picture BRIGHTER, which is the right sign:
the shadow is what was removed. The control column is the load-bearing one —
the two `false` arms came back byte-identical on every region of every vantage,
so the fixture is deterministic to the digit and the deltas are the switch and
nothing else. `between` is the honest 0: at 20 u the torch barely reaches those
casters, and that vantage exists for the SPOT test, where each lamp lights its
own group regardless of where the camera stands.

The screenshots show it as plainly as the numbers do: with the switch on, the
box lays a hard-edged rectangle across the wall and a wedge across the ground;
with it off, the wall is evenly lit and there is no shadow anywhere.

**`-Toggle spotShadowVolumes` is already wired end to end on the same fixture**,
even without a runtime: flipping it and running `--refresh-gen` moves
`SPOT_SHADOW_VOLUMES_USED` in `inc/scene_data.hpp` between `false` and `true`
(the two lamps resolve the predicate). So when the runtime lands, the rig is a
one-liner away from a number — see docs/backlog.md, "Run the shadow A/B rig
against the spot runtime".

## Verifying the AI Assistant (docs/ai-chat.md)

An AI feature looks untestable and is not: three of its four layers need no
backend at all, and the fourth needs no tokens.

**0. Is the documentation searchable?** `TYRAX --search-docs "<query>" [page]` runs
the assistant's `search_docs` over the pages baked into the exe and exits 1 when
nothing matches - so a doc-facing change ("does anything still say
`--max-turns`?") is one command, no project and no backend.

**1. What is it told?** `TYRAX --chat-prompt [projectDir]` prints the whole system
prompt - the tool catalog built from `aichat::tools()`, the documentation index
derived from `docs/*.md`, the object type/property tables and the live project
context. This is the `--list-nodes` trick applied to the chat, and it is the
check for anything prompt-shaped ("is my new tool described?", "did that doc page
join the index?", "how big is the prompt?"). With no project argument you get the
no-project-open variant.

**2. The pure half, from a harness.** `aichat.cpp` has no ImGui, no GL and no
`App`, so the doc index, the reply parser, argument validation, every read tool
and the transcript trimming can be exercised from a host `main()`. The cheapest
way to link one is to reuse the objects a dev build already produced:

```bash
OBJS=$(ls build-dev/CMakeFiles/tyrax-editor.dir/src/*.o | grep -v /main.cpp.o)
g++ -std=c++20 -O0 -I src -I build-dev/generated -I vendor/imgui -I vendor/imguizmo/src \
    -I vendor/imnodes -I vendor/stb -I vendor/ufbx -I vendor/miniaudio \
    harness.cpp $OBJS build-dev/CMakeFiles/tyrax-editor.dir/vendor/*/*.o \
    build-dev/CMakeFiles/tyrax-editor.dir/vendor/ufbx/ufbx.c.o \
    build-dev/libimgui.a build-dev/vendor/glfw/src/libglfw3.a \
    -ldl -lrt -lm -lGLX -lOpenGL -lpthread -o harness
```

(Everything but `main.cpp.o`, plus a harness with its own `main()`. The GUI code
comes along unused - it costs a link, not a display.) The same recipe works for
any host-only module that a plain `g++ aichat.cpp` cannot link on its own because
it reaches `project.cpp`. **On Windows** it is `src/*.obj`, no `main.cpp.obj`,
and the libraries CMake links: `-static -lopengl32 -lgdi32 -lcomdlg32 -lshell32
-lole32 -luuid -lws2_32 -limm32` (miss `comdlg32` and the only error you get is
`GetOpenFileNameW` from `platform.cpp`, which says nothing about a file dialog).
That harness is how the procedural read tools were checked without a backend -
`runReadTool` for `get_proc_graph` / `list_proc_nodes` over
`examples/procedural`, plus a `procGraphJson` -> `parseProcGraph` -> `procGraphJson`
round trip over all six of its volumes, which must come out **byte-identical** or
`set_proc_graph` loses whatever differs.

**2b. A malformed reply is its own test, and it needs no editor at all.**
`aigen::repairJson` + `json::parse` are the path a model's broken envelope takes
(a bare `"` left in prose is the common one, and it makes the whole document
unparseable). Copy `repairJson` and `extractJsonObject` into a scratch file next
to `src/json.cpp` and assert on the recovered `say` and on whether the tool calls
SURVIVED - that second half is the one that catches the interesting bugs, because
salvaging the prose while silently dropping the calls looks fine on screen and
ends the turn. Cases worth having: a clean envelope (must be untouched), a stray
quote with and without calls, a lone backslash, a markdown fence, `\uXXXX`
escapes (they must come out as UTF-8, not `?`), and plain prose (must NOT parse
as an envelope). Reuse ONE `json::Value` across the failed parse and the retry,
too - that is exactly how the stale-partial-parse bug in `json::parse` surfaced.

**3. The whole loop, with a FAKE backend and no tokens.** The backends are
external commands found on `PATH`, so a shell script called `claude` earlier on
`PATH` IS a backend. Have it drain stdin, count its invocations in a state file
and answer from a canned sequence, and the multi-step tool loop becomes
deterministic and free:

```sh
#!/bin/sh
cat > /dev/null                                     # the prompt arrives on stdin
n=$(cat "$STATE" 2>/dev/null || echo 0); n=$((n+1)); echo "$n" > "$STATE"
case "$n" in
1) echo '{ "say": "Placing it.", "calls": [ { "tool": "add_object", "args": { "type": "box", "name": "lever", "position": [4, 0, -6] } } ] }' ;;
*) echo '{ "say": "Done." }' ;;
esac
```

A fake is also the only convenient way to feed the window a reply that is
BROKEN in a specific way - answer with an unescaped quote (`{ "say": "the "main"
scene" }`) or a lone backslash and check that the window shows prose rather than
JSON, which is what the repair path exists for.

Drive the window with `--ui-script` (no focus needed, see above) and check the
RESULT in the project rather than on screen - that is what makes it a test:

```bash
STATE=/tmp/fake PATH=/tmp/fakebin:$PATH TYRAX --ui-script <proj> "
frames 20; click Tools; click 'AI Assistant'
click 'AI Assistant/Allow project edits'      # see the trap below
click 'AI Assistant/##chatinput'; text 'add a lever'; click 'AI Assistant/Send'
wait 12; key ctrl+s; shot /tmp/chat.png"
TYRAX --dump <proj>                            # is the lever there?
TYRAX --refresh-gen <proj>                     # did its graph compile?
```

A fake can also drive paths a real backend reaches only after a long, expensive
session: have it answer with a HUGE tool result (`read_doc` of the biggest page)
to push the conversation over its budget, and have it recognise the compaction
request by its prompt (`grep -q "You are compacting a conversation"`) so the whole
compact-then-continue loop runs deterministically. That is how the context meter
and compaction were checked - 63.6k of context down to 5.8k, verified in the saved
chat file (`role: ['summary', 'user', 'assistant']`) rather than by eye.

The same trick reaches the tools that are expensive or destructive: a canned
`build_game` proves the park-and-resume (the turn stops, the Runner runs for real,
the outcome is appended to the tool result already in the transcript and the loop
continues - measured end to end with one Docker build), and a canned `set_section`
that sends an EMPTY list proves the shrink guard refuses it, then that
`confirm_replace` gets through. Check the destructive ones against the SAVED
project (`--dump`, the `objects/*.json`, the manifest) rather than the chat: the
tool result says what it did, the file says what happened.

Worth building canned replies that MISBEHAVE, because that is the half a real
backend will not reproduce on demand: a fenced envelope with prose around it, a
`name`/`arguments` spelling instead of `tool`/`args`, an invented node type, an
unknown property, a wrong object name. All of those have honest paths and the
transcript's tool rows say which fired.

**Two traps specific to testing anything that RUNS the game from a chat.** A
hermetic `XDG_CONFIG_HOME` isolates PCSX2 as well - its BIOS, memory cards and
settings live under `$XDG_CONFIG_HOME/PCSX2`, so the emulator either fails to
start or comes up unconfigured and the run looks like a broken feature. Symlink
the real one into the scratch config (`ln -sfn ~/.config/PCSX2 $CFG/PCSX2`) and
keep the editor isolated. And remember that **a build compiles the IN-MEMORY
model**: an assistant that added an object and built it produced a correct ELF
while the `.tyra` on disk still knew nothing about it, so the NEXT session's build
regenerated an empty debug runtime and no channel ever appeared - which reads
exactly like a broken devkit. A multi-session test has to save.

**Four traps this cost.** Set `XDG_CONFIG_HOME` (or `LOCALAPPDATA`) to a scratch
directory for any run that touches the chat: history files and `editor.ini` both
live there, so a hermetic run neither pollutes the machine's config nor inherits
whatever the last run left switched. **A popup's items live in a window of their
own** (`##Popup_<hash>`), so `dump` lists them under that name and not under the
window that opened it - a `dump | grep` that stops at the first screenful will
miss them and read as "the popup never opened"; grep for the LABEL, and confirm
with `shot` before believing a popup is broken (that cost an hour here, and the
popup was working the whole time). And uiscript's `text` needs the widget to have
processed the keystrokes before the button that consumes them is clicked -
`ImGui::BeginDisabled` on an empty field means a Send clicked too early is a
no-op that still reports success, so put a `frames 5` between typing and
clicking. `chatAllowEdits_` is persisted in `editor.ini`, so a run
that toggled it leaves it that way for the NEXT run - a scripted click on the
checkbox is a toggle, not an assignment, so assert with `expect-checked` right
after (a whole loop reading `[failed]` on every edit is that switch, not a bug).
And the reply is consumed by `aiChatTick`, which runs from `drawUI` whether or not
the window is open - so a `wait` long enough for N backend invocations is what a
multi-step turn needs, and closing the window mid-turn does not strand it.

## Verifying the packages and the update check (docs/updates.md)

Both halves are checkable on the machine you are on - neither needs CI, and
neither should be believed without this.

**The pure half first.** `update::compareVersions` and `update::parseRelease`
have no ImGui, no GL and no `Project`, so they take a 40-line harness (the
treegen/placement pattern):

```bash
g++ -std=c++20 -I src -I vendor/glfw/include harness.cpp \
    src/update.cpp src/json.cpp src/platform.cpp build/vendor/glfw/src/libglfw3.a \
    -o uh.exe -lshell32 -lole32 -luuid -lws2_32 -lcomdlg32 -lgdi32
```

Feed `parseRelease` a REAL payload, not only a hand-written one -
`curl -sL https://api.github.com/repos/<any>/releases/latest` is one command and
it is what proves the asset picker survives GitHub's actual shape. The same
harness can call `fetchLatest()` for the live path; against a repository with no
releases the honest answer is *no releases have been published yet*, which is a
state and not a failure.

**The UI half** is an ordinary `--ui-script` run - the modal is reachable with
no network luck involved, because a failed check opens it too:

```bash
./build/tyrax-editor.exe --ui-script "frames 10; click Help; click 'Check for updates'; wait 3; shot upd.png; dump"
```

The automatic startup check is deliberately skipped while a UI script is running
(`uiScriptActive_`), so no unattended run can have a dialog open itself mid-step.

**The installer is verified by installing it**, and that is worth the five
minutes because the thing it can silently get wrong is the LAYOUT. Note the
first trap: a silent install started from a console-attached shell just sits
there until something kills it - drive it with `Start-Process -Wait`.

```powershell
./installer/build-installer.ps1 -SkipBuild
Start-Process dist\TyraX-Setup-<v>.exe -Wait -ArgumentList `
  '/VERYSILENT','/SUPPRESSMSGBOXES','/CURRENTUSER',"/DIR=$env:TEMP\tyrax-test","/LOG=$env:TEMP\ins.log"
```

Then prove the installed tree WORKS rather than merely exists, which is two
commands and covers every exe-relative lookup at once:

```powershell
$env:TEMP\tyrax-test\bin\tyrax-editor.exe --vu-check           # finds <exe>/../vendor/tyra
$env:TEMP\tyrax-test\bin\tyrax-editor.exe --new t $env:TEMP    # then grep the engine path
Select-String tyrax-test $env:TEMP\t\docker-compose.yml        #   in the generated compose
```

Finish with `unins000.exe /VERYSILENT` and check that the directory, the Start
Menu folder and the `HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall`
key are all gone - an installer that cannot uninstall itself is a worse bug than
one that cannot install.

**The Linux packages are the same idea and cost less.** All three come out of
one staged tree, so the tarball is the one to unpack and RUN - it proves the
layout for the other two:

```bash
./installer/build-package.sh --skip-build --all --out-dir /tmp/pkg
tar xzf /tmp/pkg/tyrax-<v>-linux-x86_64.tar.gz -C /tmp/pkg
/tmp/pkg/tyrax-<v>/bin/tyrax-editor --new t /tmp/pkg   # then grep the engine path
grep engine-src /tmp/pkg/t/docker-compose.yml          #   in the generated compose
```

That last line is the whole point: it must name the UNPACKED tree's
`vendor/tyra` and not your checkout's. `--deb` needs `dpkg-deb`
(`apt-get install dpkg-dev`), `--rpm` needs `rpmbuild` (`apt-get install rpm`);
inspect what they declare rather than trusting the spec - `dpkg-deb -I`/`-c` and
`rpm -qip`/`-qRp`/`-qlp` print the metadata, the dependency list and the file
list, and a missing `zenity | kdialog` there is an editor whose Open button does
nothing.

**The self-update is testable without a release**, and it should be, because
every branch of it is a refusal:

```bash
g++ -std=c++20 -I src harness.cpp src/update.cpp src/json.cpp src/platform.cpp -o uh
```

Put that binary at `<root>/bin/`, write a `.tyrax-package` marker beside it and
call `update::installKind`/`selfInstallBlocked` for each word: `tarball` (empty
= the button appears), `deb`, `rpm`, no file at all (source checkout), and
`tarball` in a `chmod a-w` directory. Then drive the real thing - build a
throwaway "new release" tarball of the same harness, call
`update::runInstaller` on it, and check afterwards that the tree carries the new
files, that a file the new release does NOT contain survived (the overlay is
deliberate) and that the binary was relaunched.

## Choosing the right depth

| Change | Minimum honest verification | read |
|---|---|---|
| Editor UI (panel, dialog, toggle) | Layer 0 + `--ui-script` that opens it, does it and ASSERTS (`expect`/`expect-checked`) + a `shot`. Either OS, no focus | ui-script.md |
| Editor viewport rendering | Layer 0 + capture of the panel (`shot`, `TYRAX_SHOT`, or from outside) — measure pixels; offscreen GL harness for numbers | screenshots-and-pad.md, host-harnesses.md |
| Serialization (`.tyra`) | `--new` + reopen; `--resave` round-trip diff; migration gate tests | cli-and-codegen.md |
| Codegen / templates | Layer 2 grep or harness, then one Layer 3 boot | cli-and-codegen.md |
| Engine (`vendor/tyra`) | Layer 3 always — native backend (Docker too if compatibility-sensitive); SW-renderer capture for visuals; VU scheduling → console | e2e-pcsx2.md, vu-and-blss.md |
| VU1 microprogram | `--vu-check` (falsified red first), Layer 3, console for timing | vu-and-blss.md |
| Audio | Layer 3 + peak meter on the PCSX2 process; ADPCM header bytes | acceptance-physics-procedural-import.md |
| Anything a player DOES (buttons, walking, menus, two players) | Layer 3 + `--pad` with idle control / release shots; `watch`/`-Watch` sheet | screenshots-and-pad.md |
| "Does it do the same thing as last time" | `--record` + `--replay` exit code, plus tamper + fight checks | screenshots-and-pad.md |
| How a frame is BUILT or PRESENTED (upscaler, pacing, extrapolation, buffer counts, full-screen pass) | Layer 3 + **motion gate**, two arms one knob apart (parked A/Bs miss motion-only faults) | motion-and-ab-rigs.md |
| Dynamic-shadow switch | Layer 3 + **shadow A/B rig**, deltas vs a same-value control | motion-and-ab-rigs.md |
| Performance claim | Instrumented fixture with fresh assets + generated code from the editor under test; profile stated; console for absolute ms | performance-and-profiling.md |
| Package / update check | Harness for the pure half, `--ui-script` modal, real install + `--vu-check`/`--new` FROM it, uninstall / driven self-update | ai-and-packages.md |
| ISO export | `--export-iso` on a REAL example (Showcase), boot the ISO in PCSX2 with the IOP console logged, zero `open fail` on assets | e2e-pcsx2.md |

## Index — read `references/<file>` when you verify…

| file | when |
|---|---|
| `editor-build.md` | editor build failures, deps/pinned SHAs, platform parity, build timing, native incremental-build regressions, scene-object iteration |
| `cli-and-codegen.md` | `--new` fixtures, `--refresh-gen` vs `--build` (texbake!), GI / bake-status / model AO / pre-lit bakes, vehicle + procedural bakes in refresh, far vehicle tier, codegen inspection, format versioning & migrations |
| `host-harnesses.md` | link lines for scratch `main()` harnesses: pure modules, `App` privates, offscreen GL viewport, menu styles + Classic pixel identity, collaboration sessions, log panels, Live Logic, editor audio |
| `vu-and-blss.md` | `--vu-check` (falsify it), 2x2 skew rule, `--vu-replay`, VU1 packet capture (`arm-vucap.py`, `--dump-vucap --full/--peek`), verifying the upscaler (codegen greps, frozen-camera `upscaler-lab` A/B), interlock |
| `e2e-pcsx2.md` | Layer 3 pipeline, host prep, ADPCM loop byte, toolchain image, incremental-build evidence, PCSX2.ini/path traps, emulog vs log.txt, `--capture-frame` details, rendering-correctness rules, settle tests, savestates/GS dumps (`pcsx2-capture.py`), crashes |
| `screenshots-and-pad.md` | `--pad` (and its Windows traps), synthetic input, `screenshot-window.ps1` (GDI vs PrintWindow, `-Watch`), `wayland-control.py` (shot/script/watch), `TYRAX_SHOT`, unattended input test, record/replay, two-player |
| `ui-script.md` | `--ui-script` steps, targets, tabs/combos, Project Preferences, clipped items, trickle/wheel timing, quoting, node canvases |
| `devkit-and-ps2link.md` | `--debug-state`, Live Debugger probes, the script debugger (hidden PINE rig, `--debug-serve`, GDB batch/MI, cpptools over DAP), `--audit-release`, ps2link deploy/stop/ownership, hosting `ps2client listen`, ps2link in PCSX2 + its unit tests, IOP marker, console race vs wedge |
| `performance-and-profiling.md` | frame profiler, `TYRA_FRAME_PROFILE` levels, devkit costs on console, clean console measurement, render cost, hardware timeline, adaptive BLSS gate, fixture hygiene (stale assets/sources/editor binary, ELF hashing), removed benchmark tooling |
| `acceptance-renderer-pipeline.md` | removal visibility, scene-data identity, LOD/impostor pops, skip-when-unchanged, StaPip retained/baked stream/content-version/bbox cache, culling pricing, static submission batch, hull/reflection proxies, first-entry HUD, hybrid triple buffer |
| `motion-and-ab-rigs.md` | period-2 stability gate, motion gate (`motion-gate.ps1/.py`, `routecam.cpp`), console flicker failure-rate fixture, shadow A/B rig |
| `acceptance-rendering.md` | animated GI / RGB SH, skeletal animation timing, impostors (views, GPU bake, picking), triangle strips |
| `acceptance-vehicles-roads.md` | vehicle damage/contact/rendering/editor/inheritance, vehicle sounds + sfx conversion, road/terrain strips, road height index, spans, junctions, road editing, the road network (nodes, kerbs, rails, details, furniture, traffic, road textures, bridges, Draw road, streaming + tables on disk, weather + lamps, breakable furniture), static-batch oracle |
| `acceptance-physics-procedural-import.md` | physics, particles, procedural placement + frozen bake, model import + picker (fake `zenity`), game audio metering |
| `ai-and-packages.md` | AI Assistant (prompt, harness, fake backend, traps), update check, Windows installer, Linux packages, self-update |

Bundled scripts (`.agents/skills/tyra-testing/scripts/`): `screenshot-window.ps1`, `wayland-control.py`, `arm-vucap.py`, `pcsx2-capture.py`, `motion-gate.ps1` + `motion-gate.py` + `routecam.cpp`, `make-shadow-fixture.ps1` + `shadow-ab.ps1` (+ `shadow-ab.lib.ps1`).

## TyraX 2.0 integration

The editor is 2.0.0; the combined project format is 114. Read
[TyraX2 integration notes](references/tyrax2-integration.md) before changing
frame ownership, pipeline recording or the associated acceptance tooling.
The TyraX2 performance investigation is closed: the notes summarise its
conclusions and pitfalls, and its lab scripts and raw evidence are only in
git history.

The Character Generator needs NO fetched data: its kit
(`resources/chargen-kit.bin`) is committed and linked into the editor. Test it
headless with `tyrax-editor --chargen <recipe.json|preset:N|random:SEED> out.glb`
(prints triangles / parts / bones / clips / textures and the build time; add
`--variants N` for crowd colour variants beside it) and
LOOK at the result: import the .glb in Blender and render it (a contact sheet of
several `random:N` characters catches most regressions - a shell that misses a
crotch, a mesh item that crumbled, paint bleeding across atlas islands). For the
console, the `examples/character-generator` copy + `--build --run` +
`--capture-frame` recipe applies unchanged; the six characters there are
regenerated from their `.chargen.json` recipes with the same command.
The in-game creator is tested the same way: add `"options": [...]` to a
recipe, `--chargen ... --variants 3`, open the screen from a scratch script
(`openCharacterCreator(ctx, -1)` at frame 60; log `ctx.objects[i].look` on
change) and drive it with `--pad "press right; wait 0.3; press down; ..."` -
the D-pad works there, unlike in the walkers.
Custom hair: `tyrax-editor --chargen-reference <dir>` writes the reference
bodies; a recipe's `"customHair"` / `"customWear"` paths are PROJECT-relative
under `--chargen` too (the nearest folder up holding a `.tyra`; the recipe's
own folder outside a project). To LOOK at a generated character, Blender renders work well
(import the .glb, set the action, frame the bones); remember a .glb carries no
spring simulation - what Blender shows is the clip, i.e. the far-instance look.
Rebuilding the kit itself is tools/chargen-kit/README.md.

| Editor UI (a panel, a dialog, a toggle) | Layer 0 + a `--ui-script` run that opens it, does the thing and ASSERTS it (`expect`/`expect-checked`), plus a `shot` to look at. No focus, no coordinates, either OS |
| Editor viewport (rendering) | Layer 0 + a screenshot of the affected panel (`shot` from a UI script, `TYRAX_SHOT` on a timer, or `screenshot-window.ps1`/`wayland-control.py` from outside) - and measure the pixels rather than eyeballing |
| Serialization (`.tyra`) | Layer 1 `--new` + reopen; round-trip save/load diff |
| Codegen / templates | Layer 2 grep or harness, then one Layer 3 boot |
| IOP compute (`iop/`, the txiop codegen) | Layer 3 in PCSX2 (it emulates a full IOP) + the `bin/log.txt` boot line, AND the preference-off negative test. Performance ratios, audio contention and Deckard slims are hardware claims - say so |
| Engine (`vendor/tyra`) | Layer 3 always — compile happens only in Docker; SW-renderer screenshot for anything visual |
| Audio | Layer 3 + peak-meter check |
| Anything a player DOES (buttons, walking, menus, two players) | Layer 3 + `--pad` (see the recipe above) — an idle control shot, then drive, then measure. No human, either OS |
| ISO export | Export + mount the ISO on the host + boot it in PCSX2 |
