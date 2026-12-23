# TyraX documentation

![TyraX editor overview](img/editor-overview.png)

User-facing guides for what TyraX — the engine and its editor — can do, written
for people building games with it. Internals live in code comments, the git log
(commit messages carry what changed and how it was verified) and the
`.claude/skills/` developer guides. What's queued is in [Backlog](backlog.md).

A menu path in these guides, like *Tools > Remote Pad*, starts at the TyraX
logo in the top bar's left corner: it opens the editor's menus (File, Edit,
View, Layout, Scene, Project, Build, Session, Tools, Help), and so do F10 and
a lone tap of Alt. The search field in the middle of the bar (Ctrl+K, Cmd+K on
a Mac) finds any command, object or window by name.

- [TyraX 2.0](tyrax-2.0.md): the combined interface, renderer and mainline integration, source heads, project compatibility and release scope.

**World & objects**

- [Animated models (.glb / .fbx)](animated-models.md) — authoring in Blender, import,
  clip playback, flow nodes and the script API, the PS2 memory budget.
- [Importing animation from another file](animation-import.md) — borrow clips
  from a second rigged file (a Mixamo download, another export) onto a model you
  already have: name-based bone matching, the translation policy that keeps your
  character's proportions instead of the source's, root-motion retargeting.
- [Skinning animated characters on VU1](vu1-skinning.md) — the PS2 blends a
  character's corners by its bones on VU1 instead of the main CPU: when the
  generated game uses it, how the skin step works, measured gain and limits.
- [Importing models](model-import.md) — one importer for `.obj`, `.glb` and
  `.fbx`: preview, split a pack into separate models, pivot, real-world size,
  clean-up and reduction; always an `.obj`/`.mtl`/PNG set; the Model and
  Animated model entities and their picker.
- [Static models: the .tmdl pipeline and mesh LOD](model-pipeline.md) — why the
  game reads a binary model instead of your `.obj`, distance LOD with authored
  or auto-decimated tiers, and the triangle strips the build ships beside the
  triangle list so a shared corner costs one VU1 package instead of three.
- [Seeing how static objects batch](static-batching.md) — which objects merged
  into one submission and which did not, with the reason named for every object
  that stayed solo; what a batch costs in VU1 packages against its members
  drawn separately, why the merged box is the number to look at, and the
  per-object opt-out for when one outlying member keeps a whole group drawn.
- [Sharing model geometry between instances](instance-sharing.md) — every
  copy of an imported model draws one model-space mesh under its own matrix
  and keeps only its lit colours, pooled by content; what it saves against
  static batching (measured on the big city), who stays solo and why, the
  `MEMSTAT` log line, and the `std::shared_ptr` semaphore trap.
- [World scale: units, meters and imports](world-scale.md) — what a unit is
  worth, why imports land several times too small, and the tools that tell you.
- [The terrain, and building without one](terrain.md) — the per-scene ground
  plane is optional; what "no terrain" means in the editor and in the game.
- [Terrain painting](terrain-painting.md) — blending grass/rock/path layers
  with a brush, two-pass GS splatting, stochastic tiling.
- [Ground cover](ground-cover.md) — grass cards that grow by themselves on a
  painted terrain material: seeded per 2 m tile, densest at the camera and
  thinned with distance on VU1, 8 m blocks replayed as baked VIF streams, and
  a ragged fade at the edge instead of a line. Settings, how it works, PS2
  costs and limits.
- [Terrain distance detail (LOD)](terrain-lod.md) — far tiles built from fewer
  heightmap samples, stitched so no crack shows; what makes a big map drawable.
- [Road traffic](traffic.md) — ambient AI cars that drive the road network by
  themselves: a lane graph baked from the roads, stop lines and give-way
  priority from the same rule that paints them, working traffic lights on the
  street furniture's signal heads (three phases at a T, a per-junction
  Control), lane changes on multi-lane roads, headlights at night, the On Red
  Light Run flow node, spawning around the player and a cheap
  far-car path. View > Lanes, `--road-lanes`, the costs and the checks.
- [Roads](roads.md) — spline streets glued to the terrain: a handful of authored
  points and one texture become a tessellated, terrain-projected ribbon, built
  at scene load by a twin of the editor's own tessellator, shipped as triangle
  strips, and reduced laterally against a published surface and UV budget.
- [Road textures](road-textures.md) — the Road Texture Generator: asphalt,
  setts, gravel, dirt, paving slabs or brick pavers, with lane markings laid out
  across the road (or none, for junction patches and pavements), baked into
  `res/materials/roads`; a new project starts with six ready materials, and
  `--road-texture` is the headless twin.
- [Areas (invisible volumes)](areas.md) — the box that replaces hand-typed
  distances: streaming zones, catch lists for mirrors/portals/feeds, the In
  Area trigger, reverb rooms.
- [Comments (editor notes)](comments.md) — a note pinned to a place in the
  scene, drawn as an always-visible message icon; editor-only, any length.
- [Selecting objects](object-selection.md) — visible mesh priority, AABB fallback, full-model selection outlines, and reaching an object inside or behind another (click cycling, the right-click stack menu, the status line).
- [Placing objects: surface snapping and deferred paste](object-placement.md) —
  objects that rest on what's below them, `End` to drop, paste that follows the
  cursor.
- [Orthographic and axis views](orthographic-views.md) — the six locked views,
  the axis gizmo, and why a parallel view draws what's behind the camera.
- [PS2 output in the viewport](ps2-viewport.md) — see the scene the way the
  console rasterizes it, field rendering included.
- [TV safe areas](safe-areas.md) — viewport guides for what a real television
  will not crop, plus the one case where PAL shows more than NTSC.
- [Rigid-body physics](physics.md) — physics bodies as real rigid bodies: a baked
  convex hull per mesh, contact points, impulses with friction and restitution,
  and what it costs on the EE.
- [Particle library](particles.md) — particle effects defined once in the Particle
  Editor and linked from emitters and vehicle tyre smoke, additive fire and
  sparks, and procedural smoke / flame / glow textures.
- [Collision boxes](collision-boxes.md) — what actually stops the player, why
  it's nowhere near the object's centre, how to see it, a model's own smaller
  box (a lamp's post) and what mesh collision costs.
- [Prefabs](prefabs.md) — reusable object groups (flow graphs included),
  stamped, scattered or spawned.
- [Asset Browser](asset-browser.md) — a real file manager over `res/` that
  knows who references every asset and moves files with their references.

**Materials & look**

- [Materials: model preview, duplication and texture painting](material-painting.md) —
  the Material Editor's live preview, duplicating with textures, painting
  straight onto the mesh through its UVs.
- [Material map baking (matbake)](material-baking.md) — the UV-space raytraced
  baker (AO, bent normals, thickness, curvature...) and the high-poly cage.
- [Texture atlasing](texture-atlasing.md) — packing small textures into shared
  256x256 pages and what that reclaims in GS VRAM.
- [Texture filtering](texture-filtering.md) — Smooth, Pixel (point sampled) and
  Pixel close-up per project and per texture, what stays smooth, and why atlas
  pages can mix filters at no cost.
- [Emissive materials (glow)](emissive-materials.md) — self-lit materials, the
  white-hot core, bloom threshold and spread, and baked emissive light.
- [Pre-lit models (light baked into the texture)](prelit-models.md) — per-pixel
  static light on a TEXTURED model, the way the PS2 era did it, why the lightmap
  cannot do it, and how a scene's pre-lit objects are tracked, batch-baked and
  reverted.
- [The flashlight](flashlight.md) — the player's torch: the per-vertex cone, the
  projected ground pool, and the gobo texture that decides its shape.
- [Shadows](shadows.md) — the three shadows an object can cast (a blob, a real
  projected silhouette, or one **baked into a projected decal** — the static
  one that reaches textured walls and imported models, and costs one draw call
  per atlas page however many you have), and the shadow volumes a scene's spot
  lights can carve — with the reason only one spot casts per frame, and how the
  four silhouette slots change hands without blinking.
- [Reflective materials (sphere-mapped "chrome")](reflective-materials.md) —
  the PS2-era fake for car paint, static or re-rendered from the live sky, with
  a reuse budget stated in pixels of the probe's own target.
- [Raytraced reflections (VU0, experimental PoC)](raytraced-reflections.md) — a
  Mirror whose reflection is actually ray-traced per pixel, and what it costs.
- [Live texture feeds (CCTV + mirror streams)](texture-feeds.md) — any surface
  showing a live camera render or a mirror's image.
- [Portals](portals.md) — the linkable surface that shows a live through-view
- [World detail dial](world-detail.md) — one number blurs or sharpens every world texture at runtime (GS automatic mipmaps); characters stay sharp
  and teleports whatever walks in, velocity included.
- [Baked ambient occlusion (contact shadows)](ambient-occlusion.md) — soft
  shadows where geometry meets, and the knobs; plus **Model AO**, each `.obj`
  model's own self-occlusion baked automatically into the texture it already
  ships, for no extra VRAM.
- [Interleaved passes](interleaved-passes.md) - the static batch and road
  draws fed into the object loop so EE and VU1 work overlap; Auto / Always /
  Off, the whole-loop auto tuner, the blend gate and the PS2 numbers.
- [Conservative occlusion culling](occlusion-culling.md) — build-time inner
  proxy boxes, the runtime CPU visibility buffer, safety refusals and per-object
  opt-outs.
- [Baked global illumination + light probes](global-illumination.md) — a
  multi-bounce lightmap plus a probe grid, traced on your desktop so the
  console pays nothing.
- [Day / night cycle](day-night-cycle.md) — the time-of-day slider the whole
  bake follows, sun and moon arcs, the runtime clock.
- [Weather and lit street lamps](weather.md) — rain around the camera, dark
  wet asphalt from one colour a frame, and street lamps that light the road at
  night: host-baked pools streamed with the furniture, halos, and wet
  reflection streaks; puddles that fill as the road soaks, and every lit car's
  lamps mirrored in the wet road. The Set Weather node (hot-patchable by Live
  Logic), the state machine the editor and
  the game share, and what it all costs on a 1.4 km city.
- [Painted sky](sky-texture.md) — a 360-degree panorama on the sky dome, tinted
  by the day/night cycle and reflected in car paint.
- [Color grading](color-grading.md) — full-screen looks the GS applies with a
  few sprites; the window's before/after preview, quick looks and what the GS
  can and cannot do.
- [Motion blur](motion-blur.md) — the previous frame smeared over this one, for
  one full-screen blend and no VRAM; what the amount means, why it belongs under
  the HUD, and the Set Motion Blur node.
- [Custom screen effects](custom-screen-effects.md) — your own full-screen post
  effects in `.screenfx` text files, no editor rebuild.
- [The upscaler (BLSS)](upscaler.md) — draw part of the frame into a reduced GS
  target and blow it back up with one bilinear pass, for fill-bound scenes
  (smoke, haze, fire): *Particles only* (emitters at the reduced raster over a
  full-resolution scene, combines with everything) or *Whole 3D scene*; the
  adaptive switch, the Set Upscaler (BLSS) node / `ctx.upscaler`, VRAM cost and
  why the old neural mode was removed.

**Gameplay & logic**

- [Object scripts (Unity-style components)](object-scripts.md) — C++ scripts on
  objects: lifecycle, ScriptContext reference, globals, performance.
- [Script API (`tyrax::`)](script-api.md) — the C++ library every script can
  call: what the flow nodes do (objects, raycasts against the real collision
  boxes, sounds, events shared with graphs, save data, HUD, scenes) plus
  vectors, easing, random numbers and timers, with the project's names as
  typed constants (`tyrax::Sounds::Door`); `[[tyra::prop]]` public fields
  set per object in Properties.
- [Script cookbook](script-cookbook.md) - a working snippet for every
  script API helper, every kind of public field and every callback, section
  by section, each one a station of the playable script-cookbook example.
- [Script extensions](script-extensions.md) — folders of reusable scripts and
  flow nodes under `src/extensions/` that move between projects as a copy:
  manifest, portable `TYRAX_NAMESPACE_BEGIN` code, `include =` for a node's
  C++, the Extensions page and CLI, and the shipped *Essentials* library.
- [The Plugins tab](plugins.md) - every extension of the project, and the
  plugins of a finished PC game, with a switch to turn each one on or off.
- [Plugins for your game](plugins-for-games.md) - folders that add to a
  finished PC game without building it again: the five that come ready made
  (conversations, cameras, minds, treasures, command window), your first one,
  its own models, pictures and sounds, and every call a script has.
- [The Flow Graph window](flow-graph.md) — giving an object behaviour: the
  graph that follows the selection, the add-node search, compact nodes with an
  inspector, problems, Frame all / Tidy, and the live-debugging view.
- [Custom flow-graph nodes](custom-flow-nodes.md) — your own action nodes in
  `.flownode` text files: inline C++ or a real function with typed pins.
- [Streaming layers](streaming-layers.md) — GTA3-style interior streaming:
  layers the game loads and unloads at runtime.
- [Conversations](conversations.md) - people who talk, answers to pick, and what
  the game remembers of it, on PS2, Xbox and PC: the window, conditions, voice
  recordings, the text-file form.
- [The Story Map](story-map.md) - conversations and quests as boxes with lines
  between them, for a game that keeps its story in files of its own.
- [World Facts](world-facts.md) — named, typed, documented game state in one
  catalog: fact types, four persistence tiers, queries, rules, live watch.
- [Endless scroller](endless-scroller.md) — the conveyor belt that tiles
  authored segments forever; the train-window level generator.
- [Two-player games](multiplayer.md) — shared or split screen, pad-2 hot-join,
  and what the second player costs.
- [Vehicles](vehicles.md) — model import, the Vehicle Editor, driving, sounds,
  damage, effects and verification.
- [Bring a vehicle from Blender into TyraX](blender-vehicle-modeling.md) — a
  short visual checklist for adapting an existing model, exporting it, and
  checking the import; the editable Ravager scene is an example.
- [NavMesh + NPC AI](navigation-ai.md) — the host-side navigation bake, A* on
  the EE, and the guard-wiring flow nodes.
- [Configurable buttons & keys](input-bindings.md) — named actions, binding
  presets, the in-game rebind menu, the On Action / On Key nodes.
- [Where the player starts](player-start.md) — position, starting height, and
  heading + pitch from the Player object's rotation; how to freeze the camera
  for a repeatable screenshot.
- [Player speeds: walk, run and sprint](player-speeds.md) — the three movement
  tiers of a Player object, how the stick's deflection ramps walk into run while
  the sprint button pins the top flat, and what an unset tier inherits.
- [Font Manager](font-manager.md) — the project's typefaces: a specimen over
  a scene, on black or drawn from the baked glyph atlas, the atlas itself with
  its VRAM cost, and the Display Text look (colour, shadow, palette depth).
- [Text icons (button glyphs in text)](text-icons.md) — `{{cross}}` /
  `{{action:jump}}` placeholders that draw pad glyphs inside any text.
- [Keyboard & mouse](keyboard-mouse.md) — USB keyboard and mouse on the
  console, editor-side preferences and the flow nodes.
- [Sound: voices, priority and who gets cut off](sound.md) — the SPU2's fixed
  voice budget and what happens when it runs out.
- [Reverb (rooms for the sound effects)](reverb.md) — the console's hardware
  reverb wired to an Area: presets, transitions, dry pockets.

**Generators & cinematics**

- [Procedural generation (scatter graphs)](procedural-generation.md) — the node
  graph that fills a region with instances and bakes them to ordinary chunk
  meshes; the PS2 never sees a graph.
- [Runtime procedural generation](procedural-runtime.md) — the same graph
  evaluated on the EE at load, plus Blocks Fill for block worlds.
- [Distant model impostors](impostors.md) - offline tree captures and distance-based model replacement.
- [Rendering directions](rendering-directions.md) - assessed priorities for a PS2 visual showcase.
- [Tree Generator](tree-generator.md) — procedural low-poly trees baked to
  ordinary `.obj` + textures.
- [Character Generator](character-generator.md) — rigged, dressed, animated
  people from sliders: the embedded CC0 kit, the PS2 atlas, shell and mesh
  garments, motion-captured clips, recipes and `--chargen`; plus phone motion
  capture and the Mocap window.
- [Drone Generator (ambient music)](drone-generator.md) — the built-in ambient
  generator: signal chain, gliding chords, timeline automation, seamless loops.
- [Cutscenes](cutscenes.md) — the Cutscene Director (a full-height timeline with
  shots as clips and object tracks that open into channels and axes, per-channel
  keys, the shot over the key / sequence inspector) and its options: hiding
  the HUD (and the USE prompt with it), widescreen bars and fades, and skipping
  — instantly or through an authored confirmation screen.
- [Camera takes (phone-recorded 6DoF moves)](camera-takes.md) — importing a
  real ARKit camera move into a Cutscene Director track.
- [Phone camera (live viewfinder)](phone-camera.md) — the companion iOS app:
  live viewport stream on the phone, its pose driving the editor camera,
  recorded straight into keyframes.

**The game around the game**

- [Animated HUD](hud-animation.md) — live health/stamina/progress bars,
  per-element looped motion, show/hide transitions and one-shot effects.
- [Loading screens](loading-screens.md) — named screens with real progress
  bars, per-scene or project-default, and the start scene.
- [Credits rolls](credits.md) — scrolled or card-mode credits from a text file,
  and the VRAM budget that decides how long a roll can be.
- [Menu stylesheets](menu-styles.md) — a menu's look as a CSS-shaped
  `.menustyle` file, baked to sprites on the host.
- [Save Editor](save-editor.md) — memory card saves in one window: browser
  title, real 3D icon, slot sizes, save values, RAM checkpoints.
- [TyraX Omni changes](omni-changes.md) — what this fork (TyraX Omni) adds
  or changes compared with upstream TyraX, one line per merged pull request.
- [Classic or Modern, and the modern look](modern-view.md) — the engine choice
  of a project, and the viewport drawn by the Vulkan PC build: shadows, grass,
  water, and a character to walk about with.
- [Sound in a Modern game](modern-sound.md) — the mixer of Modern PC games:
  sounds in full quality from a place in the world, walls, rooms, loops, and
  people who speak.
- [What Classic and Modern share](classic-modern-shared-code.md) — the code both
  engines depend on, what a change there can break, and the check that keeps
  Classic games the same.
- [The painterly look: the rules](pc-style.md) — what makes everything in the
  modern look belong together, and where its numbers live.
- [The PC target (prototype)](pc-target.md) — the same engine built for
  Windows/Linux/macOS with OpenGL and GLFW under it: what runs on PC today,
  how to build the hello sample, the keyboard map, and the rule that the PS2
  build's machine code does not change.
- [Modern assets on the PC target](pc-modern-assets.md) — what stops a
  high-poly model with large textures from loading on PC today, where each
  limit lives in the code, measured costs, and the order to lift them in
  without touching the PS2 build.
- [Soak runs](soak-runs.md) — leaving a game playing itself for hours on PC:
  `TYRAX_SOAK=<seed>`, the `soak.log` lines (PROFILE, per minute, crash,
  hang) and how its memory figure compares with the PS2's.
- [The Xbox target (proof of concept)](xbox-target.md) — the same engine
  built for the original Xbox with nxdk (never the XDK) and pbGL: how it reuses
  the PC layer, how to build the bootable ISO, what is still missing, and the
  shared plans for per-platform button prompts and an optional hard-drive
  install.
- [The PS3 target (experiment)](ps3-target.md) — the same engine built for the
  PlayStation 3 with the open-source PSL1GHT kit (never Sony's SDK): what runs
  in RPCS3 today, how to build a game for it, the Modern look, work for the
  SPUs, and what is different on that console (byte order, hardware addresses,
  memory).
- [The Xbox 360 target (experiment)](xbox360-target.md) — the same engine built
  for the Xbox 360 with the open-source xsdk kit (never Microsoft's SDK): what
  runs in Xenia today, how to build a game for it, and what is different there.
- [Optional hard-drive install](hdd-install.md) — `platform/install.hpp`: a
  game's "Install to hard drive" option (works on Xbox; the PS2 HDD cache
  will answer the same calls), and how a half-done copy is never used.

**Iterating on a running game**

- [Full-asset PS2 performance recheck](performance-hardware-recheck.md) — corrected
  hardware tests after detecting missing textures and models in agent fixtures.
- [Static submission batching](static-submission-batching.md) — the
  retained-stream ownership contract, safe resident-texture boundaries and the
  physical-PS2 measurements, image checks and eviction/pipeline stress behind
  bounded StaPip DMA submission.
- [Retained static geometry command data](retained-static-commands.md) — a
  wholly visible static bag's VU1 command block and the clipping constants are
  captured once and replayed with a memcpy, so only the MVP, the picked light
  and the visibility classification stay per-frame; why copying finished DMA
  tags is safe, and what invalidates a block.

- [The devkit, and its zero-cost promise](devkit.md) — the live channels, crash
  reporting, the VU1 inspector, and the release audit that PROVES a shipped ELF
  carries none of it.
- [Live Link (edit the running game)](live-link.md) — moves, recolors, adds and
  deletes streamed into the running game, no rebuild.
- [Live Logic (edit a flow graph with no rebuild)](live-logic.md) — the
  flow-graph interpreter debug builds carry, and what still needs a build.
- [Live Debugger (step through the running game's logic)](live-debugger.md) —
  breakpoints on flow nodes, pause/step, watches, the execution timeline.
- [Script debugger (GDB / VS Code in PCSX2)](script-debugger.md) — stop the
  running game on a line of a C++ script, step, read and change locals and
  fields, from VS Code's F5 or any GDB; a BREAK handler in the game, the
  editor's GDB server over PCSX2's PINE socket, no modified emulator.
- [The time machine (put the running game back)](time-machine.md) — periodic
  captures of everything the game mutates, pushed back on demand.
- [Remote Pad (hold the running game's controller)](remote-pad.md) — a
  clickable DualShock in the editor and a scriptable `--pad` CLI, no window
  focus needed anywhere.
- [devlink (the devkit's channel through the IOP)](devlink.md) — on a console,
  the IOP receives the editor's datagrams and leaves them in EE RAM, so a
  channel costs the game no network round trips; the plan for moving every
  devkit channel off `host:` files, and the Remote Pad as its first one.
- [Input recorder (record a session, perform it again)](input-replay.md) —
  every frame's input written to a small committable file, replayed over the top
  of a real controller; `--replay` exits 0 when the run reproduced exactly.
- [UI scripting (drive the editor without a human)](ui-scripting.md) —
  `--ui-script` clicks widgets by name, with assertions; where every unattended
  editor test starts.
- [The log panels (errors, warnings, verbose)](log-panels.md) — Output and
  Debug classify every line by severity, count them, and let you hide a level.
- [Running and debugging on a real PS2](ps2link-setup.md) — the one-time
  console setup for F6: our patched ps2link, flashing, ports, and a table of
  every failure message.
- [Disc layout](disc-layout.md) — what goes on the PS2 disc in which order,
  grouped by load stage, drag-to-reorder, the disc map, whether it fits a CD-R
  or DVD-5, and Export ISO.
- [Disc images and the title ID](disc-image.md) — what *Export PS2 ISO*
  writes and why: SYSTEM.CNF, how files are stored so the console's CD driver
  can see them (bucket folders + `TYRAFS.MAP`), the retail-shaped title ID that
  names the boot file and the save folder, and how to verify an image.

**Team, AI & housekeeping**

- [Live collaboration sessions](collaboration.md) — multi-user editing over the
  LAN: join codes, what syncs, how conflicts resolve, the trust model.
- [The AI Assistant window](ai-chat.md) — the in-editor chat that answers from
  these very pages and edits the project with tools.
- [AI flow-graph generation](ai-flow-graph.md) — describe game logic in plain
  language, let a backend build the graph.
- [AI-agent CLI tools](ai-tools.md) — the headless commands that let an AI
  assistant inspect and modify a project without the GUI.
- [AI support in projects](ai-support.md) — the assistant guidance files
  installed into generated projects, and their ownership rule.
- [The VS Code extension](vscode-extension.md) — highlighting, snippets and
  validation for `.flownode` / `.screenfx`.
- [The start page, New Project and opening a project](start-page.md) — what
  the editor shows with nothing open: recent projects, the bundled examples
  opened as a copy, the setup checks, the New Project dialog and the loading
  card.
- [Editor Preferences](editor-preferences.md) — the machine-wide settings
  (theme, projects folder, PCSX2, ps2link IP, build backend, session name, AI
  backend, updates): seven pages, search, applied as you change them.
- [The editor's look: themes and the interface font](editor-theme.md) — the
  seven themes, the opening, and why the choice is machine-global.
- [Project format versioning & migrations](format-versioning.md) — what happens
  when you open an older or newer project, `--migrate`, and the bump rules.
- [Installing TyraX and keeping it up to date](updates.md) — the Windows
  installer, the Linux tarball/`.deb`/`.rpm` and which of them can update
  itself, the layout they all lay down, the startup update check and how to
  switch it off, and how every push to `main` becomes a release.
- [Animated models (.glb)](animated-models.md) - authoring animations in
  Blender, importing them, clip playback, flow-graph nodes and the script
  API, PS2 memory budget, troubleshooting.
- [Static models: the .tmdl pipeline and mesh LOD](model-pipeline.md) - why
  the game reads a binary model instead of your `.obj`, what that means for
  your files and the disc, distance mesh LOD for static geometry, and
  authoring your own LOD meshes instead of letting the build decimate.
- [World scale: units, meters and imports](world-scale.md) - what a unit is
  worth in this project, why a model or a camera take can land several times
  too small, the per-asset real-world size recorded at import, the viewport
  measuring tape and the object Size readout, and how to work out the scale
  your world is actually at.
- [Object scripts (Unity-style components)](object-scripts.md) - writing
  C++ scripts and attaching them to objects, the ObjectScript lifecycle
  (`self`, onStart/onUpdate/onUsed), ScriptContext reference, Empty
  objects, global scripts, performance, troubleshooting.
- [Streaming layers](streaming-layers.md) - grouping objects into layers
  the game loads/unloads from memory at runtime (GTA3-style interior
  streaming): the Layers panel, the Load / Unload / Is Layer Loaded flow
  nodes, the corridor trigger pattern, what gets freed, troubleshooting.
- [Areas (invisible volumes)](areas.md) - the box-shaped object that has no
  geometry in the game and replaces hand-typed distances: streaming-layer
  zones that bound height too, mirror / portal / camera-feed target lists
  picked up by volume instead of one name at a time (optionally re-tested
  every frame, so things that move join and leave), and the In Area trigger
  (rising edge + a live "inside" bool). Also: which radii deliberately stay
  radii.
- [Orthographic and axis views](orthographic-views.md) - the viewport's
  parallel projection and the six locked Top/Bottom/Front/Back/Right/Left
  views: the clickable axis gizmo in the corner, the other three ways to
  switch (button, View menu, numpad), what orbiting an axis view does, and
  why a parallel view draws what is behind the camera.
- [PS2 output in the viewport](ps2-viewport.md) - looking at the scene the way
  the console draws it: rasterized at the GS framebuffer size of the display
  mode, point scaled into the TV's 4:3 / 16:9 picture, field rendering's halved
  vertical resolution, and why GS pixels are 16.7% too wide. Pairs with the
  [safe areas](safe-areas.md), which draw the same rectangle as a guide.
- [Placing objects: surface snapping and deferred paste](object-placement.md) -
  inserted and pasted objects resting on the terrain or on the object below
  instead of sinking into it, the `End` drop-to-floor command, and the paste
  that follows the cursor until you click it down.
- [Custom flow-graph nodes](custom-flow-nodes.md) - defining your own Flow
  Graph action nodes in `.flownode` text files (no editor rebuild): inline C++
  snippets with `{placeholders}`, or `call = fn` nodes backed by a real
  function in `flow_nodes.hpp` with input/output pins of any kind (object
  outputs work as runtime refs into built-in nodes), and how to copy a node to
  another project.
- [Loading screens](loading-screens.md) - defining named loading screens
  (background, images, baked texts, continuous/quantized progress bars),
  assigning them per scene or as the project default, how the progress bar
  tracks real load work, and the built-in fallback.
- [Credits rolls](credits.md) - end-credits screens: headings, role/name rows,
  wrapped lines, images and page breaks, scrolled or shown as cards over music,
  with a skip button and a finish action (resume / scene / menu / flow event);
  importing a roll from a text file, and the page-texture VRAM budget that
  decides how long a roll can be.
- [Custom screen effects](custom-screen-effects.md) - defining your own
  full-screen post effects (like the built-in bloom / film grain) in
  `.screenfx` text files (no editor rebuild): a small manifest plus a raw
  low-level GS-blit body, positioned in the UI Editor screen stack with numeric
  parameters, and how to copy an effect to another project.
- [Emissive materials (glow)](emissive-materials.md) - making a material light
  itself so it keeps its own color in a pitch-black scene: the `Ke` brightness
  floor baked into the vertex colors (free at runtime), the white-hot core (why
  "more glow" past full strength can only mean whiter), the bloom
  **bright-pass threshold** and **spread** that turn the frame-wide soft glow
  into a halo, and **baked emissive light** - the emitter lighting the terrain,
  walls and props around it, the ambient-occlusion machinery in reverse.
- [Drone Generator (ambient music)](drone-generator.md) - the built-in
  ambient/drone generator: the oscillator/air/bell signal chain, chord
  progressions that glide, the LFO + arc modulation matrix, the FDN reverb and
  its shimmer, why a seamless loop ADDS the tail over the head instead of
  crossfading, the **timeline** (keyframes written by turning a knob, one lane
  per parameter, a playhead that seeks the audition), live audition and the
  UI/audio-thread hand-off, and the re-editable `.drone` patch sidecar.
- [Asset Browser](asset-browser.md) - the file manager over the project's
  `res/` tree: folders, thumbnails, type filters and search, the reference
  census that says who uses an asset (and which ones nothing does), moving
  files with their references following, drag & drop into the scene, safe
  renames, and why a texture never moves away from its material.
- [Materials: model preview, duplication and texture painting](material-painting.md) -
  the Material Editor's live preview on your own .obj models, duplicating a
  material together with its textures, and painting color or tiled-pattern
  strokes straight onto the mesh through its UVs (the flat PNG is the bake).
- [The terrain, and building without one](terrain.md) - the per-scene ground
  plane is optional: the New Project / New scene "Create terrain" checkbox and
  the Terrain Editor's toggle, what "removed" means in the editor and in the
  game (no mesh, no ground textures, no lightmap - and no floor: things stand
  on the geometry you place and fall through the void), what the scene size
  still means, and the limits (navigation AI needs a terrain).
- [Terrain painting](terrain-painting.md) - blending several terrain layers
  (grass/rock/path, each an `.mtl`) by painting their weights with a brush on
  the terrain in the Terrain Editor; two-pass GS splatting (vertex-alpha, full
  tiled texture detail, cost only on painted chunks), stochastic tiling
  (build-time texture bombing that breaks the tiled-grid repetition), the
  storage/undo model, and why the baked-composite approach was abandoned.
- [Procedural generation (scatter graphs)](procedural-generation.md) - the
  node graph that fills a region with instances (forests, rock fields, fence
  posts, a ring of columns): the Procedural volume, the node library
  (surface/grid/volume/curve sources and a single placed point, noise and
  terrain masks, slope/mask/distance/avoid filters, Array / Radial Array for
  exact repetition, weighted asset pools, transform variation), the Object
  Settings node that applies properties to everything the volume bakes,
  per-instance hand edits that survive re-evaluation, the live triangle budget,
  and the bake that merges instances into ordinary static chunk meshes so the
  PS2 never sees a graph.
- [Runtime procedural generation](procedural-runtime.md) - the same graph
  compiled into the game and evaluated on the EE instead: what the console can
  and cannot run (and why the window says so up front), what a runtime volume
  costs in load time and RAM, where the per-run randomness actually comes from,
  the Generate Volume node, and Blocks Fill - the block-world source that emits
  only visible blocks, tells the merge which faces to draw, and publishes its
  solid field as the world's collision.
- [Prefabs](prefabs.md) - reusable groups of scene objects (their flow graphs
  included) stamped by hand, scattered by a graph or spawned at runtime: the
  local-frame model, why instances are not linked back, and the merge/spawn
  split that decides what an instance costs on this machine.
- [The VS Code extension](vscode-extension.md) - syntax highlighting, snippets
  and validation for the `.flownode` and `.screenfx` text files: what it does,
  how the editor installs it automatically (and how to package a `.vsix` by
  hand), and how to keep it in sync when you add header keys or placeholders.
- [Live Link (edit the running game)](live-link.md) - streaming object
  moves/rotations/scales/recolors AND object adds/deletes into the game
  running in PCSX2 or on a real PS2, with no rebuild: the debug-profile
  requirement, the clickable LIVE toolbar chip (per-project on/off), what
  updates live vs what needs a build, and how the host-filesystem transport
  and the spawn-pool cloning work.
- [Running and debugging on a real PS2](ps2link-setup.md) - the one-time
  console setup for the F6 network deploy: building the TyraX ps2link (the only
  one supported - a pinned upstream plus our patch, built in Docker), flashing
  it with an `IPCONFIG.DAT`, the editor's IP preference, what the deploy
  actually does step by step, the ports a firewall has to let through, what
  differs from PCSX2 when debugging, and a table of every failure message. Plus
  the loop for changing the patch, because we will.
- [The devkit, and its zero-cost promise](devkit.md) - the live channels, the
  crash reporting, the VU1 packet inspector, and the release audit; the live
  channels (Live Link / Live Debugger / Live Logic / Remote Pad) as one
  development kit, what a debug
  build actually costs in code and RAM, and the release audit that PROVES a
  shipped ELF carries none of it (`--audit-release`, run automatically after
  every release build).
- [Booting on an unmodified PS2](freedvdboot.md) - why a burned disc normally
  does nothing, and the one path that still works: the DVD Player's own IFO
  parser. What `Export FreeDVDBoot ISO` writes (a UDF/ISO9660 hybrid - UDF for
  the DVD Player's `VIDEO_TS`, ISO9660 for the game's `cdrom0:`), why the
  exploit files are downloaded rather than shipped, the ELF memory ranges that
  hang the console, and why PCSX2 cannot test any of it.
- [IOP compute (run your own code on the PS2's other CPU)](iop-compute.md) - the
  R3000A that exists so a PS2 can be a PS1, used for gameplay work Sony's
  documentation reserves for I/O: a project builds its own IRX from its own C
  and the EE hands it integer jobs over SIF RPC. Why the availability gate is a
  MEASUREMENT and not a console-identity check (`rom0:ROMVER` tells you nothing
  under an emulator), the measured round-trip and throughput numbers and what
  shape of work they justify, what PCSX2 can prove and what needs a real fat
  console, and the `sbv_patch_enable_lmb()` trap that makes a module load report
  success and load nothing.
- [The time machine (put the running game back)](time-machine.md) - the game
  captures everything it mutates a few times a second, the editor keeps a
  history of those captures in memory, and pushing one back puts the console
  where it was: what a capture holds (and what it does not yet), why the history
  never touches the disk, and the layout hash that stops a capture from landing
  in a differently built world. With Live Logic below: rewind, fix the graph,
  watch the fix play out on the situation that broke.
- [Live Logic (edit a flow graph with no rebuild)](live-logic.md) - the
  flow-graph interpreter debug builds carry: what the editor can hot-patch into
  a running game and what still needs a build, the pre-resolved instruction
  format, how a patched graph shares state (and debugger keys) with compiled
  ones, and the cost.
- [Live Debugger (step through the running game's logic)](live-debugger.md) -
  breakpoints on flow-graph nodes, pause/step/step-node of a game running on
  the console, the live node highlighting and hit counters in the Flow Graph,
  the watch table (flow variables + save values), the rewindable execution
  timeline, firing a trigger from the editor, and the file channel + symbol
  table it all rides on.
- [UI scripting (drive the editor without a human)](ui-scripting.md) - the same
  idea one level up: `--ui-script` runs the real editor and holds its mouse and
  keyboard itself, naming WIDGETS instead of pixels (`click "Remote Pad/Cross"`),
  with no window focus, no DPI arithmetic and assertions on widget state. How the
  item registry falls out of ImGui's own test-engine hooks (no imgui_test_engine
  dependency), why `dump` is where every script starts, and what it cannot reach
  (the viewport, imnodes, the gizmo).
- [Remote Pad (hold the running game's controller)](remote-pad.md) - the input
  direction of the same channel: a clickable DualShock in the editor (plus a
  keyboard mode) and a scriptable `--pad` CLI that drive the game **with no
  window focus anywhere** - what the little script language does, why the state
  expires when a driver stops refreshing it, the second `injectVirtual` overlay
  slot, and how to write an unattended input test around it.
- [Live collaboration sessions](collaboration.md) - real-time multi-user
  editing: hosting a project, joining over the LAN with a code, what syncs
  live and how conflicts resolve (host-ordered last-write-wins), presence
  highlights, the joined-project cache and mid-session file refresh, the
  host-owns-saving rule, and the trust model / v1 limitations.
- [NavMesh + NPC AI](navigation-ai.md) - the build-time navigation-grid bake
  (walkability rules, the AI navigation preferences, the viewport overlay),
  the A*-on-EE runtime, and the AI flow nodes (Patrol Waypoints / Chase
  Player / Flee From Player / Stop AI / On Player Seen) with the classic
  guard wiring, plus the deliberate era-appropriate limitations.
- [Weapons and combat](weapons.md) - firearms (hitscan and projectile) and
  melee with configurable damage, ammunition, recoil and blast radius; the
  shared one-shot particle-burst pool behind muzzle flashes, impacts, blood
  and tracers (and `ctx.spawnFx`, open to any script); the viewmodel-is-a-
  scene-object decision and its two animation modes (procedural motion with
  one-click presets, or your own clips off an animated model);
  per-object health, death actions and NPC auto-fire;
  the fourteen Combat flow nodes and their trigger timing; the procedural
  weapon-model generator; and exactly what a project without combat pays.
- [Configurable buttons & keys](input-bindings.md) - the Input Map: named
  actions instead of hardcoded pad buttons, per-project binding presets, the
  in-game *Rebind key* menu row (capture mode, overrides persisted in save
  values), the configurable sprint, and the On Action / On Key / Set Input
  Preset flow nodes. Pairs with [keyboard & mouse](keyboard-mouse.md).
- [Text icons (button glyphs in text)](text-icons.md) - `{{cross}}` /
  `{{action:jump}}` placeholders that draw a pad-button glyph inside any text:
  the seeded DualShock set the editor draws itself, overriding one with your own
  PNG, and the two paths (composited into baked sprites, blitted from a sheet in
  runtime text).
- [The editor's look: themes and the interface font](editor-theme.md) - the seven
  interface themes in *View > Theme*, the opening that plays when the editor
  starts, why the choice is machine-global rather than project data, the fonts,
  and - for developers - the
  "ask for a meaning, not a colour" rule that keeps a status chip's green from
  staying green in a violet editor.
- [TV safe areas](safe-areas.md) - the viewport guides (behind the gear) for
  framing something a television will not crop: the console's picture rectangle,
  action- and title-safe insets, and the one case where PAL really does show more
  than NTSC.
- [Camera takes (phone-recorded 6DoF moves)](camera-takes.md) - importing a
  real ARKit camera move (CamTrackAR `.hfcs` or the app-agnostic CSV) into a
  Cutscene Director camera track: the canonical take space, the mapping and
  decimation controls in the import modal, and the acquisition/bake split the
  live link below plugs into.
- [Phone camera (live viewfinder)](phone-camera.md) - the companion iOS app as
  a viewfinder: the editor hosts a LAN link, the phone shows a live JPEG stream
  of the viewport and its ARKit pose drives that camera, and the Cutscene
  Director records the move into keyframes at a chosen density. Covers pairing
  and firewall, the mapping controls, the recording options and table-size
  budget, the WebSocket protocol, and the built-in browser test client.
- [AI flow-graph generation](ai-flow-graph.md) - describing game logic in
  plain language and letting an AI backend (Claude CLI, Copilot CLI or the
  OpenAI API) build the graph: backend/model/thinking preferences, what the
  model is told, validation, and the cancelable in-editor flow.
- [AI-agent CLI tools](ai-tools.md) - the headless commands
  (`--dump`, `--list-nodes`, `--dump-graph`, `--apply-graph`,
  `--refresh-gen`, `--ai-graph`) that let an AI assistant or script inspect
  and modify a project without the GUI.
- [AI support in projects](ai-support.md) - the "Add AI support" option
  (New Project / Project Preferences): assistant guidance files (Claude Code
  skills + `CLAUDE.md`, Copilot instructions) installed into a project, and
  the marker-based ownership rule for refreshing them.

Developer design docs (internals, not user guides):

- [Physical PS2 hardware timeline](hardware-profiler.md) — bounded RAM captures, hierarchical elapsed-time accounting, actual render jobs and compile-out/runtime observer controls; legacy editor view, HTML/Perfetto export and same-ELF startup ring control.
- [Hardware profiler findings](hardware-profiler-results.md) — seven full-asset physical PS2 controls separating host I/O, framebuffer depth, raster area and additional-pass costs.
- [VU1 arithmetic and DMA cache-flush cost](vu1-and-dma-cache-cost.md) — what a
  VU1 cycle per triangle is worth in frame time on real hardware, why ps2sdk's
  two cache primitives are both wrong for a DMA packet, and why neither answer
  is a reason to fork the SDK.
- [What one StaPip bag costs the EE on a PS2](stapip-bag-cost.md) — per-route
  and per-stage EE cost of one bag on a physical PS2, measured with COP0 laps
  and the EE PMU: 25 µs for a stamp, ~147 µs for a bag crossing the frustum,
  almost all of it cache misses. Covers the kept classification cut for the
  partial replay and the measured dead ends.
- [Data-oriented draw submission](dod-submission.md) — the plan and running
  record of the rebuild that makes StaPip read compact, contiguous per-draw
  records instead of scattered bag data (frame recording, stage-major flush,
  hot records, scratchpad streaming), phase by phase with PS2 measurements;
  since 2.12.0 the stamp record and stamp pass, their input epochs and the
  revision contract every new writer must keep; since 2.13.0 the crossing
  pass (crossing bags classified in one pre-pass and sent from a per-bag
  record).
- [Record renderer](record-renderer.md) - the rewrite of StaPip submission
  into a retained, record-based renderer: persistent draw records per
  drawable, changes reported by the game instead of every draw submitted,
  stage-major passes over contiguous records, multi-view reuse; phase by
  phase with its contract, verify builds and PS2 measurements.
- [Frame preparation audit](frame-prep-audit.md) — a stage-by-stage audit
  (2026-11-07) of where the EE still prepares a frame the PC way: who runs
  each stage, its data layout and measured cost, five ranked candidates with
  their skip-it probes, the PS2 tricks frame preparation does not use, and
  the stale "the EE clips" notes it corrected (clipping is VU1-only on the
  default `vu1` mode; physics does not use VU0).
- [How TyraX uses the PS2's hardware](ps2-hardware-utilisation.md) — what
  each unit (EE, VU0, VU1, GS, DMA channels, scratchpad, IOP) does in a
  gameplay frame, three rebuild directions priced on a physical PS2 (the frame
  recorder, VU1 clipping instead of EE classification, VU1 skinning) and the
  remaining projects ranked by the size of their prize.
- [The EE pays 147 cycles per triangle](ee-submission-rearchitecture.md) — the
  plan for the next round: why an immediate-mode static pipeline cannot reach
  60 Hz whatever its constants are, the baked VIF stream that would replace it,
  and what is already measured NOT to be the lever. The two bounding probes
  have now been RUN on hardware and both capped what they were aimed at:
  per-package frustum rejection buys more than it costs so the redesign must
  keep it, coarsening the classification is a net loss, and dropping
  `FlushCache` corrupted the picture even with the packet allocated uncached.
- [A baked VIF stream per mesh](baked-vif-stream.md) — the spike behind that
  plan's central change: the exact quadword layout of a package's pure-VIFcode
  block, why one DMA `REF` may replay it, the three facts that turn out to be
  bake-time (the GIFtag, the Z scale and the `MSCAL`), and the memory it costs
  — about as much again as the vertex arrays it duplicates.
- [The content version](bag-content-version.md) — the contract that unparked
  that spike, and the reason it is a TYPE rather than a rule. The baked
  stream's cache key could not see a caller re-shading per-vertex colours in
  place, because `bboxVersion` is a statement about the bounding box; the
  adversarial arm caught it 1 438 times, only while the camera moved. The
  generated game's arrays are now a `BagArray<T>` whose `data()` is const and
  whose every mutation stamps, so a write that forgets to invalidate does not
  compile — with a negative test that was falsified before it was believed, the
  one engine exception named rather than implied away, and the second caller
  the arm then found (the vehicle paint pass, `const_cast`-ing past the array).
- [The acceptance gate for a restructured static pipeline](baked-stream-acceptance-gate.md)
  — the gate every earlier renderer round used pins `packetFlushes`, and a run
  of packages under one `REF` tag cannot cross a flush boundary, so that gate
  pins the prize. This designs the replacement: a canonical, NOP-normalised hash
  of the word stream VIF1 actually receives, with texture mutations interleaved,
  plus byte-identical pixels over a pose sweep — why the VU1 packet tap is the
  right seam but the wrong shape, and the one hole (DMA lifetime on a frozen
  fixture, which PCSX2 cannot see at all) that no gate on this fixture closes.
- [Does the renderer work generalise?](engine-performance-on-a-second-map.md) —
  the control for six rounds of performance work driven by one scene: a second
  map with no content in common gains 8.9% of its work from the same engine.
- [Attributing render submission](render-submission-attribution.md) — the
  opt-in counters that close the gap between the static pipeline's three
  telemetry brackets and the whole `beginFrame`..`endFrame` block, what the
  unmeasured remainder turned out to be, and what the hooks themselves cost.
  Round two splits `bounds` and the package-creation box the same way: it
  exonerates the bbox cacher, prices a caller's per-frame `bboxVersion` bump at
  0.618 ms, and finds 22% of `bounds` in a per-bag fan-out to thirty-two
  qbuffers that reads as three stores.
- [Not re-baking wheels that did not move](wheel-rebake-skip.md) — the vehicle
  wheel batch keeps the vertices of a rig whose inputs did not change and stops
  bumping `bboxVersion` when its buffer is byte-identical, plus the fixture
  hazard that makes a parked benchmark flatter any skip-when-unchanged change.
  Since 2026-10-13 each batch owns its bag (stamps), and a MOVING car's wheels
  ride a matrix over an immutable local array (-0.8 ms on the PS2 night drive).
- [Physical PS2 test farm](physical-ps2-test-farm.md) — lease several real
  consoles behind one host, multiplex ps2client safely, recover a wedged slot
  through its real Power/Reset button and expose only an authenticated API.
- [Profiling the generated game](profiling.md) — the built-in frame profiler,
  the COP0 deep-dive technique, and the frame-timing rig.
- [Emulator captures](emulator-captures.md) — unattended PCSX2 savestates and
  GS dumps from a private emulator instance (no focus, no global input), the
  analysers that read them (GS buffer formats, dithering, fill per target, DMA
  chains left in EE RAM), and a 60 Hz commercial title's measured frame shape
  as a yardstick.
- [The VU framework](vu-framework.md) — describe a microprogram in C++,
  generate both sides, run it in the host simulator with no PS2.
- [VU0 macro mode: the engine's SIMD math](vu0-macro-mode.md) — why GCC never
  vectorizes for the EE, the operand rules that keep a hand-written COP2 block
  from being miscompiled once it is inlined, the VU0 register conventions, what
  inlining `Vec4`/`M4x4` measured, the MMI 128-bit helpers, and a VU0 frustum
  kernel that was measured and not built.
- [Authoring VU programs](vu-authoring.md) — composing VU1 programs and VU0
  kernels out of stages, no assembly.
- [The native PS2 toolchain](native-toolchain.md) — the default Docker-free
  build, first-run setup, caches, vendored sources, licences and Docker fallback,
  plus the game's C++ standard, extra compiler/linker flags and `user.mk`.
- [The toolchain image](toolchain-image.md) — where the optional Docker image is
  compiled in comes from, and the long measured account of replacing Sony's
  unlicensed `vcl` with `openvcl` so the image can be published at all:
  seventeen miscompiles, what each one broke, and the VU1 latencies measured on
  a real console rather than assumed.
- [What to send upstream to openvcl](upstream-openvcl.md) — the openvcl defects
  that work found, each with the mechanism and a reproducer that fires on the
  stock commit, plus the density flags, ready to hand over.
- [VU1 clipping and the guard band](vu1-clipping.md) — how the static pipeline
  routes geometry between the cull and clip programs, why edge-of-screen
  geometry needs no clipping at all (the GS scissor crops it), and the measured
  cost of getting that decision wrong.
- [GS VRAM residency](gs-vram.md) — where the 4 MB goes, 16-bit frame buffers
  and dithering, the hybrid mode (draw 32-bit, show a dithered 16-bit copy,
  optionally queued through two display buffers), what a texture really costs, the texture heap and its eviction
  policy, the residency census that names what is resident, the Motor District
  garage inventory, measured before/after numbers.
- [Frame extrapolation](frame-extrapolation.md) — synthesising an extra frame
  by re-drawing the last one under a newer camera: 25 Hz world, 50 Hz picture.
- [Frame pacing](frame-pacing.md) — the vsync cliff and the triple-buffered
  present that removes it.
- [A binary format for static models (.tmdl) + static mesh LODs](static-model-format-plan.md) —
  the design behind the format; the user guide is [model-pipeline.md](model-pipeline.md).

## Object groups

[Object groups](object-groups.md) keep assemblies together for selection, rigid transforms, independent copying, deletion and ungrouping.

## Editor viewport performance

[Editor viewport performance](editor-performance.md) explains conservative offscreen model rejection and how to compare navigation costs without changing visual quality.

## TyraX2 frame pipeline

[Frame pipeline flow nodes](frame-pipeline-flow-nodes.md) expose a deferred setter and a getter for the engine request. Requests apply before the next frame, repeated values skip the engine setter, and compatibility fallback can keep overlap inactive. Both nodes require a game rebuild.

[TyraX2](tyrax2.md) documents the ordered frame recorder: one native VIF1
chain per frame, two owned banks so the EE prepares frame N while VU1/GS draw
frame N-1, the compatibility and overflow fences that fall back to synchronous
submission, and how projects opt in or out (enabled for new projects since
1.171.0).

## TyraX2 performance investigation (closed)

From late September to October 2026 a long series of experiments tried to get
Vehicle Playground and Motor District to a stable 60 fps on a real PS2. The
investigation is closed. Its main finding is that the frame is EE-bound: the
cost is per-bag, per-frame preparation on the EE and runtime lighting of
static content, while VU1 is idle for about half of each frame. The changes
that paid off are now in the engine and the generated game; the rest were
measured and rejected. The [backlog](backlog.md#tyrax2-performance-investigation-closed-2026-10-22)
summarises the outcome and the pitfalls. The raw evidence (fixtures, logs,
captures, measurement files and the lab scripts) was removed from the
repository when the investigation closed and is only in git history. The
write-ups below are kept for reference:

- [Architecture audit (2026-10-20)](tyrax2-architecture-audit-2026-10-20.md) - the best single summary: where the frame worked "the PC way", and what was shipped or rejected for each item.
- [Architecture audit, EE submission items](tyrax2-arch-audit-ee-submission-2026-10-20.md) - the four audit items about how the EE submits packets.
- [Investigation register](tyrax2-performance-investigation.md) - the running decision log of questions asked and answered.
- [Closeout](tyrax2-closeout.md) - final checks of the dynamic-light receiver option, night dressing and motion/portal cadence.
- [Critical path and VU offload](tyrax2-critical-path.md) - why the daytime drive still misses refreshes, and why no single EE, VU or GS bottleneck explains it.
- [Offline world compilation](tyrax2-offline-world.md) - exporting terrain geometry and materials before gameplay; too small a gain to adopt.
- [Offline final VIF geometry](tyrax2-offline-vif.md) - building final terrain packets before gameplay; about 0.05 ms saved for 2.8 MB of tables.
- [Night EE investigation](tyrax2-night-ee-2026-10-12.md) - where the EE spends the night frame, and the generic per-bag work that was trimmed.
- [Scene work audit](tyrax2-scene-work-audit.md) - what Vehicle Playground asks the renderer to do per owner, view and pass.
- [Scene preparation isolation](tyrax2-scene-isolation.md) - a frozen scene's full render path versus its EE packet preparation alone.
- [EE preparation and VU0](tyrax2-ee-vu0.md) - snapshot, conversion and wait attribution, and what VU0 already does.
- [EE performance audit (2026-10-05)](tyrax2-ee-performance-audit-2026-10-05.md) - a source audit of EE preparation hot spots.
- [PCSX2 debugger execution map](tyrax2-pcsx2-debugger.md) - using the emulator's debugger to pick suspects before measuring on a PS2.
- [Selected physical scopes](tyrax2-minimal-scopes.md) - timing terrain, wheels and Core preparation on a PS2.
- [Batch, texture and program scopes](tyrax2-batch-texture-scopes-2026-10-04.md) - the cost of per-bag texture and program setup.
- [Core prefix partition](tyrax2-core-prefix-partition.md) - splitting the static renderer's preparation prefix into parts.
- [Core preparation experiments](tyrax2-core-preparation-experiments.md) - matrix-key and clip-plane shortcuts; none kept.
- [Producer attribution](tyrax2-producer-attribution.md) - which scene producer creates the most renderer work (terrain).
- [Terrain strip subranges](tyrax2-strip-subranges.md) - sending only the visible part of a terrain strip; shipped in 1.173.2.
- [Coarse native-strip submission](tyrax2-coarse-strip-2026-10-11.md) - coarse routing of partial strips; measured, kept private.
- [Prepared world stream](tyrax2-world-stream-2026-10-11.md) - precompiled world geometry with live uniforms; correct but not promoted.
- [Fixed-view static batch plans](tyrax2-static-plan.md) - reusing static batch decisions for a fixed view; hundredths of a millisecond.
- [Full-throttle vehicle trial](tyrax2-full-throttle.md) - the driving workload behind partial baked replay and the expansion cache (shipped 1.173.1).
- [Vehicle-free camera rotation census](tyrax2-motion-census.md) - whether camera rotation alone increases EE work.
- [Parked vehicle reflection turn](tyrax2-reflection-turn.md) - reflection cost while the camera turns around a parked car, and a VU paint prepass.
- [Road-free reflection isolation](tyrax2-road-free-reflections.md) - reflection capture cost with roads removed.
- [Road-free hitch](tyrax2-road-free-hitch.md) - the ground-shadow texture loads inside the frame that caused a 40 ms hitch.
- [Interrupted-PC sampling](tyrax2-pc-sampling-2026-10-11.md) - sampling the EE program counter on a PS2 to see where time goes.
- [Hybrid double/triple buffering](tyrax2-hybrid-triple-2026-10-11.md) - triple buffering improves cadence but not EE work.
- [Ready-presentation](tyrax2-ready-present-2026-10-11.md) - publishing a finished frame early; slower, rejected.
- [Paint offload under triple buffering](tyrax2-paint-triple-2026-10-11.md) - VU paint combined with triple buffering.
- [Automatic interleave attribution](tyrax2-interleave.md) - how the draw-order selector must sample under the frame pipeline.
- [Joint night ablation](tyrax2-night-ablation.md) - removing night effect families to see what the night frame costs.
- [Night producers](tyrax2-night-producers.md) - which night preparation scopes are actually active while driving.
- [Night-shift follow-ups](tyrax2-night-shift.md) - cycle reuse, object-data attribution and light-result reuse; all too small.
- [Fixed-hour day/night clock](tyrax2-paused-clock.md) - pausing the clock at a fixed hour instead of overwriting it every frame.
- [Sky retint](tyrax2-sky-retint.md) - keeping sky geometry when only its colours change (about 0.8 ms at night).
- [Player-only light receivers](tyrax2-player-light-receivers.md) - the experiment behind the public receiver option.
- [Far-light gate](tyrax2-far-light-gate.md) - rejecting distant lights early; slower, rejected.
- [Main-only night batching](tyrax2-main11-batch.md) - batching the eleven night-only boxes; the batches never activated.
- [Pool2 colour table](tyrax2-pool2-colors.md) and [Pool2 EE producer](tyrax2-pool2-ee-producer.md) - light-pool colour representations; small gains, kept private.
- [Pool lattice](tyrax2-pool-lattice.md) - shared-grid light pools; slower.
- [GS SPRITE coronas](tyrax2-gs-sprite-coronas.md) - drawing coronas as GS sprites; within drift.
- [Unconventional experiments](tyrax2-wild-experiments.md) - a fifteen-idea review, including frustum planes on VU0.
- [Claude proposal trials](tyrax2-claude-trials.md) - validation bypass and owned TEX1 preparation; not promoted.
- [Scratchpad staging](tyrax2-spr-staging.md) and [SPR/CALL runtime trials](tyrax2-spr-call-runtime-2026-10-04.md) - scratchpad staging and CALL/RET replay; both slower on hardware.
- [Lab cleanup (2026-10-12)](tyrax2-lab-cleanup-2026-10-12.md) - what was removed from the separate lab checkout.
