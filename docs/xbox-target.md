# The Xbox target (proof of concept)

The Xbox target builds the in-tree Tyra engine for the original Microsoft
Xbox (2001), so a game made for the PS2 can also ship as an Xbox disc. It uses
[nxdk](https://github.com/XboxDev/nxdk), the open-source Xbox toolchain, and
never Microsoft's XDK. It is a **proof of concept**: the engine, the PC target's hello sample
and editor-made games compile, link and pack into an Xbox ISO that boots in
xemu with a real console's BIOS. What runs and what is still missing is in
[Status](#status).

The PS2 stays the reference. As with the [PC target](pc-target.md), the Xbox
work must not change a byte of what the PS2 build produces.

## How it fits

The Xbox is the PC target's close cousin. It runs the same engine sources
through the same seam (`platform/pc.hpp`: `initWindow`, `beginFrame`,
`endFrame`, `drawStaticBag`, `drawSprite`). The Xbox build defines `TYRA_PC`
**and** `TYRA_XBOX`, reuses every PC stand-in that does not touch a window or
a GPU, and puts only the console-specific parts in `vendor/tyra/xbox`:

| File | What it does |
|---|---|
| `vendor/tyra/xbox/CMakeLists.txt` | Builds the engine, the shared PC layer and this folder into `tyra_xbox`, links the sample, then runs nxdk's `cxbe` (EXE to XBE) and `extract-xiso` (folder to ISO). `tyra_xbox_game()` does this for any game. |
| `vendor/tyra/xbox/src/xbox_platform.cpp` | The seam's hooks on **pbGL** (OpenGL 1.x over nxdk's pbkit, the NV2A GPU's command layer): 640x480 video mode, clear and flip, the static pipeline's draw and 2D sprites, and the render targets (below). Unlit bags go to the GPU's fixed transform unit; lit bags run the NV2A vertex program below (transform + directional lighting on the GPU). Each draw is one push-buffer span: formats, `BEGIN`, an inline array, `END`. The GS's "texel x colour / 128" is the texture combiner at 2x. |
| `vendor/tyra/xbox/src/xbox_pad.cpp` | `libpad` from the Xbox controllers through nxdk's USB host and XID driver (no SDL): controller 1 is port 0, controller 2 is port 1. The controller's own report gives the analog face buttons, so A/B/X/Y, White/Black and the triggers arrive as DualShock 2 pressure (0-255) on Cross/Circle/Square/Triangle, L1/R1 and L2/R2; rumble goes to the two motors. Plugging in and out is logged. |
| `vendor/tyra/xbox/src/xbox_system.cpp` | The console: the cycle counter (performance counter scaled to the EE's 294.912 MHz), `nanosleep`, `memalign`, `getcwd` (`D:\`, the disc), a small `open`/`read`/`write` layer for memory-card saves, mounting `E:` (the hard disk), free RAM (logged at start: `64 MB RAM` or `128 MB RAM`), thread exit. It is the one file that includes `<windows.h>`. |
| `vendor/tyra/xbox/shim/` | `xbox_compat.h` (included before every source: the POSIX calls above, and the PS2-vs-Win32 `CreateThread`/`ExitThread`/`GetThreadId` names kept apart), plus `syslimits.h`, `memory.h`, `fcntl.h` and `sys/stat.h`. |
| Shared with PC, unchanged in behaviour | `pc_kernel.cpp` (threads, semaphores), `pc_memcard.cpp` (saves, here in `E:\UDATA\54595258`), `pc_hw_shadow.cpp`, `ps2sdk_stubs.cpp`, `pc_audio.cpp` (miniaudio, silent device for now), `disc_map_pc.cpp`, `vu0_raytracer_pc.cpp`, `pc/shim/`. |

| `vendor/tyra/xbox/src/xbox_install.cpp` | The optional hard-drive install ([hdd-install.md](hdd-install.md)): copies the disc to `E:` on a background thread, and redirects reads of `D:\` paths to the copy once it is complete. |
| `vendor/tyra/xbox/src/xbox_dxt.cpp`, `xbox_dxt.hpp` | Compressed, mipmapped textures for the 3D draws: see "Textures" below. |
| `vendor/tyra/xbox/shaders/xbox_skin.vp`, `src/xbox_skin.cpp`, `engine/inc/platform/xbox_skin.hpp` | Skinning on the GPU: see "Skinning" below. |
| `vendor/tyra/xbox/shaders/xbox_lit.vp` | The lit-bag vertex program (NV_vertex_program 1.0 assembly), compiled at build time by nxdk's `vp20compiler` into `xbox_shaders/xbox_lit.inl`. See "Vertex program" below. |
| `vendor/tyra/xbox/src/xbox_strtod.cpp` | Real `strtod`/`strtof`/`strtold` (nxdk's are `assert(0)` stubs): every float read from text goes through them. |
| `tools/xbox/pdclib_float.py`, `pdclib_float.c` | Run by `setup.sh`: give PDCLib's `printf` family `%f`, `%e` and `%g`. |
| `tools/xbox/pbkit_surface.py`, `pbkit_surface.c` | Run by `setup.sh`: give pbkit `pb_target_surface` / `pb_target_back_surface` (anti-aliasing). |
| `tools/xbox/normal_from_color.py` | Makes `xbox-res/<path>.nrm.png` normal-map twins from colour textures (bump mapping). |
| `tools/xbox/xbe_flags.py` | Run after `cxbe`: clears the XBE's "limit to 64 MB" flag, so a console with a 128 MB upgrade gives the game all of it. A 64 MB console runs it as before. |

### Vertex program (GPU lighting)

On the PS2, VU1 transforms and lights each vertex. The PC does it in a GLSL
shader. On Xbox, `xbox_lit.vp` does the same on the NV2A's vertex unit:

- Constants (15, loaded per draw from slot 96 = the program's `c[0]`):
  `c[0..3]` the full transform (viewport x projection x model), `c[4..6]` the
  model's 3x3 rotation, `c[7..9]` the three light directions transposed,
  `c[10..12]` their colours, `c[13]` ambient, `c[14]` (light floor, 1, colour
  scale, alpha).
- It divides x, y, z by w itself (pbGL sets the viewport to offset 0, scale 1,
  so the program's output is in screen pixels), rotates the normal, sums
  `max(0, N.L) x colour` plus ambient, and scales to the combiner's range
  (1/256 textured, 1/255 untextured; textured alpha 127/255 as the GS).
- Normals are a third vertex attribute (slot 2), so a lit textured vertex is
  8 words in the inline array.
- The program is loaded once at start; each lit draw switches the GPU to
  program mode and back to fixed function in the same span, so pbGL's own
  state stays valid.

`-DTYRA_XBOX_CPU_LIGHTING=ON` keeps the old path (the lighting macro on the
CPU into vertex colours) to compare. The hello sample (lit crate and pine)
gives the same picture both ways; the roads example, whose bags are pre-lit,
went from ~32 to ~36 fps in xemu from the one-span draws.

### Video modes (480p, 720p, widescreen)

The Xbox dashboard stores what the player's TV takes: widescreen, and
which HDTV modes (480p, 720p, 1080i) are allowed. `initWindow` follows it:

- **720p** when the dashboard allows it (and the HD AV pack is in): a
  1280x720 buffer, 16:9. It costs fill rate (3x the pixels of 640x480) and
  ~10 MB more memory for the bigger colour, depth and render-target
  buffers (the roads example's MEM line went from 10.8 to 24.9 MB).
  `-DTYRA_XBOX_NO_720P=ON` keeps a game at 640x480.
- Otherwise **640x480**, which nxdk turns into **480p** by itself when the
  dashboard allows it and the cable is component, else 480i.
- **Widescreen** (dashboard setting) at 640x480: anamorphic, like the PS2's
  widescreen. `initWindow` returns 16:9, so the engine widens its
  projection (`RendererSettings::setWidescreen`), and `drawStaticBag`
  squeezes the picture by the TV's shape (`screenAspect`) instead of the
  buffer's; the TV stretches it back.
- The log prints the mode and the dashboard flags, e.g.
  `video up, 1280x720 720p, 16:9 (dashboard flags 004b0104)`.

Testing in xemu: the flags live in the EEPROM's user section (offset
0x94, then the section's checksum at 0x60), and `[sys] avpack = 'hdtv'` in
`xemu.toml` plugs in the HD AV pack. `-DTYRA_XBOX_TEST_VIDEO_FLAGS=0x...`
makes a build pretend other flags (720p still needs the real ones, since
nxdk checks them when it sets the mode).

### Anti-aliasing

At 640x480 the frame is drawn into a **multisampled surface**: 4 samples a
pixel by default (the NV2A's `SQUARE_OFFSET_4`, memory 1280x960), or 2
(`CENTER_CORNER_2`, 1280x480). The draws do not change: viewport, clip and
clear rectangles stay in screen pixels and the GPU spreads them over the
samples. `endFrame` then averages the surface into pbkit's back buffer with
one full-screen quad that reads it as a linear texture (`LU_IMAGE_A8R8G8B8`,
texel coordinates) with the bilinear filter, each pixel sampling the exact
middle of its samples, so all of them weigh the same. The HUD and sprites
are drawn into the same surface, so they are smoothed with the scene.

- `-DTYRA_XBOX_AA=4` (default), `2`, or `0` (off). Off at 720p, where
  there is no memory or fill rate to spare.
- Memory: colour + depth in samples, ~9.4 MB at 4x (~4.7 MB at 2x).
- pbkit only targets its own screen-sized buffers, so `setup.sh` adds
  `pb_target_surface` / `pb_target_back_surface` to it
  (`tools/xbox/pbkit_surface.c`). The frame's depth is the surface's own;
  render targets (`beginTarget`) use pbkit's depth buffer, so a feed no
  longer clears a corner of the main view's depth.
- In xemu (software GL in the cloud) the roads example runs ~25 fps with
  4x and ~27 with 2x against ~37 without: xemu copies the surface through
  its surface cache. On a real console the cost is GPU fill rate; measure
  there before changing the default.

### Textures (DXT and mipmaps)

The PS2 keeps 4- and 8-bit palettized textures in its 4 MB of VRAM. The
Xbox has no VRAM of its own: textures come out of the 64 MB the game uses.
pbGL stores them as 32-bit RGBA without compressed formats, so the 3D
draws' textures go around it (`xbox_dxt.cpp`):

- At first use each texture is encoded once on the CPU into **DXT1** (every
  texel opaque or clear: cutouts keep a 1-bit alpha) or **DXT5** (smooth
  alpha), with **every mip level** down to 1x1. Cutout mips keep clear or
  opaque texels and average only the opaque colours, so leaves neither
  fade nor grow dark fringes far away.
- The blocks sit in contiguous memory the NV2A reads directly. The draw
  binds a 2x2 stand-in through pbGL (so pbGL sets the combiner up for a
  textured draw), then writes texture unit 0's registers itself inside its
  own push-buffer span, and unbinds afterwards so pbGL resends its own
  texture next time.
- Filtering is trilinear with a mip bias of -0.5: plain trilinear read as
  soft next to the PS2, which draws without mipmaps.
- `forgetTexture` (a texture's destructor) queues the compressed copy; it
  is freed after the next swap, when the GPU is done with it.
- Sprites, fonts and render targets (camera feeds, mirrors) stay on pbGL's
  uncompressed path. So does a texture that is not a power of two or is
  under 4 texels on a side.
- The log line every 5 s adds `N DXT textures X KB (RGBA Y KB)`. The roads
  example: 42 textures in 1.0 MB instead of 3.1 MB, mips included; the
  character-generator example: 1.5 MB instead of 4.7 MB. Encoding quality
  on the roads and character textures: 32-45 dB PSNR.
- `-DTYRA_XBOX_RGBA_TEXTURES=ON` keeps the old uncompressed path to
  compare.

**Sharper textures than the PS2's.** A game can give any 3D texture a
higher-resolution twin that only the Xbox disc carries:

- Put it in the project's `xbox-res/` folder, at the same path the texture
  has under `bin/`, with `.hd` before the extension:
  `bin/textures/wall.png` (the PS2's, at most 512x512) gets
  `xbox-res/textures/wall.hd.png`. The Xbox build copies `xbox-res/` over
  `bin/` onto its disc; the PS2 and PC builds never see it.
- When the engine first draws `wall.png` in 3D it looks for `wall.hd.png`
  next to it, and encodes that instead (DXT + mips, as above). Sides must
  be powers of two from 4 to 2048; the shape may differ from the PS2 copy,
  since UVs are 0..1. The log names each one:
  `D:\textures/wall.hd.png 512x512 (PS2 copy 128x128)`.
- Sprites and fonts keep the PS2 copy (their sizes are in its pixels).
- Memory: a 1024x1024 texture is ~0.7 MB as DXT1 with mips (1.4 MB as
  DXT5). Encoding runs at load on the CPU, so large sets lengthen loading.

### Skinning (GPU)

On the PS2, `SkelInstance::skinParts` blends the joint matrices on VU0 for
every vertex, every frame. On Xbox the NV2A does it in `xbox_skin.vp`:

- Once per model part (`xbox_skin.cpp`): the bind pose repacked as the
  program's vertex words (position, four weights, normal, four joint slots
  as shorts, 12 words a vertex), the part's own joint list (local numbers
  keep the constants small) and each joint's bind-pose box.
- Each frame, per part, `skinParts` calls `Platform::XboxSkin::skinPart`
  (under `TYRA_XBOX` only) instead of the vertex loop: it copies the joints'
  three matrix rows and grows the skinned bounds by each joint's box moved
  by that joint (every skinned vertex lies inside), so culling still sees
  the pose. No per-vertex work on the CPU.
- The part's output arrays then hold the **bind pose**, marked by a tag in
  vertex 0's `w` (1.0 plus a counter in the last mantissa bits). The draw
  finds the registered part by that array, uploads the joint rows from
  constant slot 32 and the lighting to `c[81]..c[95]`, and runs the program
  (loaded at instruction 40, after the lit one). A pass that cannot use the
  program (an unlit draw) skins the positions on the CPU from the same rows.
  A copy of some of the array's corners has another address, so whoever makes
  one takes them moved (`XboxSkin::find` + `skinPositions`), as
  `compactSkinOverlay` does for grime and damage.
- Limits: 48 joints per part (constant memory); a part with more, and every
  part with `-DTYRA_XBOX_CPU_LIGHTING=ON`, is skinned on the CPU as before.
  Code that reads a GPU-skinned part's vertices on the CPU sees the bind
  pose (the VU0 raytraced mirror's proxies, the projected-shadow floor
  clamp; neither is on Xbox yet).
- The joint rows overwrite constant slots 32..176, part of the fixed
  pipeline's context (lights, texture matrices, texgen, fog). The Xbox draws
  use none of those; whoever adds fixed-function fog or lights must mark
  pbGL's state dirty after a skinned draw.

The character-generator example draws the same picture both ways; in xemu
it went from ~70 to ~87 fps, and `skinParts` left the profile.

Normals now go to world through the bag's light matrix where it has one
(an animated part's `animLightMat`), as VU1 does, in both programs and the
CPU path.

### Fog and dynamic lights

**Fog** is the GS's: `F = clamp(w * scale + offset, 0, 255)`, 255 = no fog,
on the vertex's clip w (`RendererCore::setFog`, per-bag `fogDisabled`).
The NV2A's linear fog computes `p0 + d * p1 - 1` on a distance `d`, so
`p1 = scale / 255` and `p0 = offset / 255 + 1`. The vertex programs hand it
clip w (`o[FOGC]`); the fixed-pipeline draws send a per-vertex fog
coordinate (attribute 5, `FOG_GEN_MODE` = `FOG_X`) computed on the CPU.
pbGL's fog has neither a distance mode nor a fog term in its final
combiner, so each fogged draw sets the fog registers and the final
combiner (`out = fog.a * colour + (1 - fog.a) * fog.rgb`) in its own span
and turns fog off after it, keeping pbGL's sprites and text unfogged.

**Dynamic lights** (spot and point: the flashlight, lamps; up to 5 per bag,
`RendererCoreSpotLight`) are added as the PC's vertex shader adds them: on
unlit, non-env bags, cone and distance falloff on top of the vertex
colour, no N.L. They run in the CPU colour loop those bags already have.

### Bump mapping (normal-map twins)

A 3D texture `x.png` with an `x.nrm.png` twin in the project's `xbox-res/`
folder (beside `x.hd.png`, Xbox disc only) is drawn bumpy under spot and
point lights. The twin is an ordinary tangent-space normal map, OpenGL
convention (green = up the image), encoded DXT like any other texture and
bound on texture unit 1.

- Per draw, the light that reaches the bag best (cone x distance falloff x
  colour, sampled over its vertices) is picked; the others stay in the
  per-vertex colour as before ("Fog and dynamic lights").
- The CPU builds each triangle's tangent frame from positions and UVs and
  sends the light direction in that frame as the vertex's specular colour.
- Register combiners: `colour = texture * 2 * (vertex + lightColour *
  dot(normal, lightVector))`. The vector's length carries the falloff and
  its z component equals it, so a flat texel gets exactly the light the PS2
  adds (no N.L there); bumps only tilt it brighter or darker.
- Lit (vertex-program) bags and the lightmap-style projected pools
  (a flashlight drawn as a gobo pool) are not bumped yet.

`tools/xbox/normal_from_color.py <project> <paths under bin/>` makes a twin
from a colour texture's brightness (`--strength`, `--size`, `--invert`).
A real normal map (for example a CC0 set's `_nor_gl` file) is better: copy
it to `xbox-res/<path>.nrm.png`.

### Shiny surfaces and the room probe

A reflective material whose reflection is live (`refl ... @sky`, see
[reflective-materials.md](reflective-materials.md)) reads a **cube map of
the room** on Xbox instead of the PS2's sphere map. Painted sphere maps
(`refl ... chrome.png`) keep their look.

- **Capture.** Each frame one of the cube's six 128x128 faces is redrawn:
  every bag the main view draws that reaches that face is drawn a second
  time into a small surface of its own (colour and depth), and after the
  swap the CPU swizzles it into the cube. A face is six frames old at most.
  Draws inside render targets, other reflection passes, backdrops that ride
  on the camera (a sky dome) and `AllPass` bags stay out; the probe's clear
  colour is the frame's. It only runs while live reflections are on screen
  (and 2 s after), and costs about one extra draw of a sixth of the scene.
- **Lookup.** Per vertex the CPU sends the reflection vector (camera to
  vertex, mirrored about the normal) as a 3D texture coordinate; the
  texture shader's cube-map stage reads the cube per pixel. Across a flat
  surface that vector changes linearly, so every pixel gets its true mirror
  direction. "Rounded normals" (a PS2 trick for flat faces) are replaced by
  the triangle's own normal where they lean over 25 degrees.
- **Room mode** puts the probe at the camera. **Floor mode** is used when
  every live reflective surface of the last frame is one level floor below
  the camera (the top faces of a slab count): the probe then sits at the
  camera mirrored under the floor, which makes the cube looked up with the
  reflection vector the exact mirror image of what stands on the floor.
  Bags entirely at or under the floor stay out, and the floor is the near
  plane (an oblique projection), so a room below cannot block the view.
- Off: `#define TYRA_XBOX_PROBE 0`.

Left: one probe for the whole view (two shiny surfaces at different
heights fall back to room mode), 128 px faces, the sky dome is not
reflected (the clear colour stands in), and the game's own reflection pass
(the PS2 sphere-map render) still runs on Xbox though nothing reads it.

### Shadow volumes (the stencil mask)

The engine's shadow mask (`RendererCoreAlphaMask`: on the PS2 a bit in the
framebuffer's alpha that light passes test with TEST.DATE) runs on the
NV2A's stencil buffer, the same arrangement as the PC (`pc_platform.cpp`):
bit 7 is the mask bit (1 = shadow), bits 0-6 count.

- `alphaMask` steps: `Begin`/`MaskClear` zero bit 7, `CountBegin` zeroes
  bits 0-6, `CountResolve` sets bit 7 wherever the count is not zero (an
  OR, like the GS's resolve sprite). A CLEAR_SURFACE always takes all
  eight bits, so these partial clears are a full-viewport quad with only
  the stencil written.
- Volume bags (drawn between `Begin`/`End` or `CountBegin`/`CountResolve`)
  write only the stencil: convex volumes set or clear bit 7 by their
  vertex alpha, counted volumes add (front faces) or subtract (back faces,
  `subtractiveBlendFix`). The count saturates at 0 like the GS's, and in
  xemu the wrapping ops left stray counts where the saturating ones match
  the PC picture.
- Light passes with `dateLit` draw only where bit 7 is 0. In the room
  probe's redraw they draw ungated (the probe has no mask).
- pbGL keeps the stencil state but never sends `STENCIL_FUNC_REF`, so the
  reference goes out as a raw method.
- The 5-second log line counts `shadow-mask draws a frame`.
- Debug: build with `TYRA_XBOX_MASK_DEBUG` defined to paint the mask red
  after every count resolve.

Checked in xemu on the lighting example: the volumes are no longer drawn
as visible geometry (they were the "lamp post drawn twice"), and the lit
pedestal and post match the PC picture.

### Projected light pools

Light pools (a lamp's or the flashlight's pool, projected shadows) carry
S, T, Q texture coordinates, which the GS divides per pixel (Q is 1 for a
plain texture). The fixed-function path hands Q to the NV2A as the fourth
texture coordinate (S, T, 0, Q): texture stage 0's 2D program is
projective and divides per pixel too. The vertex-program and bump paths
divide per vertex. Before this the pools tiled across the floor as a
repeated highlight.

Pools are added with the GS's blend FIX, which goes up to 255 (x2). The
NV2A's blend constant stops at 1.0, and pbGL turns a constant over 1.0 into
a byte that wraps (a FIX 129 pool vanished), so the blend constant is
clamped to 1.0 and the rest of the FIX rides in the vertex colour.

Checked in xemu on the lighting example: the lamp pool, the cyan point
pool and the lit block match the PC picture
(`xemu-shadows-and-light-pools.jpg` in the project's shots).

### Spot light shadow map (the torch)

The engine's spot light (the torch the player carries) gets a hardware
shadow map, something the PS2 has no room for. Each frame:

1. Every bag that can cast into the cone (not sky, not blended, not
   skinned, bounding sphere within reach of the cone, radius under 4 m so
   floors and long walls are left out, nothing wrapped round the torch
   itself) is kept, positions and matrix.
2. At the end of the frame they are drawn depth-only into a 256x256 Z24S8
   surface from the torch's point of view, in one surface switch.
3. Next frame, the torch's beam passes (the additive pools the engine draws
   on every receiver, told apart by their Q = depth along the torch) read
   that surface on texture unit 1 as a depth texture. The NV2A compares
   each pixel's distance from the torch with the stored one; the register
   combiners multiply the beam by the result. On real hardware the
   bilinear filter softens the edge (percentage-closer filtering); xemu
   gives a hard edge.

The map is one frame behind the casters. The lookup pulls each point 2%
toward the torch so a lit surface does not shadow itself. When no beam
read last frame's map, the casters are redrawn only every 8th frame.

A torch at the camera hides most of its own shadows behind the casters,
as a real flashlight does; they show once the light sits off the eye (an
over-the-shoulder camera). `-DTYRA_XBOX_TORCH_DEBUG=ON` shows the comparison
as white beams and makes the map 3 m to the side, so the shadows are easy
to see; `-DTYRA_XBOX_TORCH_SHADOW=OFF` turns the map off.

Cost: in xemu, rendering to the surface and then reading it as a texture
makes the emulator copy it back, ~30 to ~21 fps on the lighting example
and 13 to 9 fps on an 80,000-vertex test room (most of it the copy, not
the casters). On the console both live in the same memory, so the cost is
the caster vertices (a few thousand a frame). Measure on hardware before
trimming.

### Glow and colour grading (post effects)

The engine's post effects (`RendererCorePostFx`) are GS framebuffer blits
on the PS2. On the PC seam, `RendererCore::applyPostFx` (mid-frame, and
whatever is left at `endFrame`) hands the passes to
`Platform::Pc::postFx`, and the Xbox redraws two of them with the same
arithmetic:

- **Bloom** (glow round lights and bright surfaces): the frame (the
  anti-aliased surface or the back buffer, read as a linear texture) is
  downsampled into a 1/8-size buffer, the threshold is subtracted
  (reverse-subtract blend, clamped at 0), each spread round blends four
  offset taps into the other buffer (blend constant 64/128, 43/128,
  32/128, as the PS2), and the result is added back x strength / 128
  (two quads above 128, where the NV2A's blend constant stops at 1.0).
  The taps sit round the texel, so the halo stays on its light (the PS2
  centres its taps too since fork PR 62).
- **Colour grading**: gain as one multiply blend (`ZERO, CONSTANT_COLOR`,
  all three channels at once) plus `DST_COLOR, ONE` for channels above
  1x, lift as add / reverse-subtract quads, mix as an alpha blend. Alpha
  writes are masked. Checked in xemu against the same grade done on the
  CPU from an ungraded shot: mean colour within 2/255.

Motion blur, depth of field, god rays and film grain are not drawn on Xbox
yet. Cost in xemu: each surface switch and frame read makes the emulator
copy the surface back (lighting example ~21 to ~16 fps with bloom 15);
on the console it is a few small fills.

### Heat haze

`RendererCorePostFx::setHeatHaze(strength)` plus up to 8 sources
(`setHeatHazeSource(i, x, y, z, radius, strength)`, world space, strength
0 = off; set them every frame to flicker). The pass is `PassHeatHaze`:
generated games apply it with depth of field and god rays, before the HUD.
On Xbox each source's sphere becomes a screen box; the box is copied out
of the frame into a screen-sized buffer, then drawn back as an 8 x 16 grid
whose texture coordinates wobble sideways in rising bands (about 2.5
pixels at strength 128 / 128, more above), still at the box's edge so no
seam shows. It needs the camera, which is taken from the frame's own 3D
draws: on a frame with no 3D (a boot splash) the pass draws nothing
(`getViewProj` asserts there). Not drawn on PS2 or PC yet.

### Render targets (mirrors, camera feeds)

On the PS2, the env map and the camera feed (CCTV monitors, the hand mirror)
redirect the GS into a 128x128 VRAM target. `RendererCoreEnvMap` calls the
seam's `beginTarget`/`endTarget`/`showTarget` under `TYRA_PC` instead (the
PS2 machine code is unchanged). On Xbox the target is pbkit's extra buffer:
the NV2A draws into its top-left square, `endTarget` waits for the GPU,
copies the square into a texture, then clears that corner's depth and
stencil, since the extra buffer shares the frame's depth buffer. Mirror
objects re-draw geometry and need no target; both work. The raytraced mirror
is traced on the CPU since 2.29.4 (`vu0_raytracer_pc.cpp`, shared with PC); its
cost on the Xbox has not been measured.

The Xbox is a 32-bit x86 machine (733 MHz Pentium III, 64 MB shared RAM, an
NV2A GPU of the GeForce 3 family). Being 32-bit, the engine's pointer-in-`u32`
spots that need `-fpermissive` on a 64-bit PC are harmless here.

nxdk compiles with clang for the Windows-style i386 target. That brought a few
portable engine edits, all checked to leave the PS2 machine code identical:

- `float x[4] alignas(16)` (alignas after an array name) is now written
  `alignas(16) float x[4]`. Clang rejects the old order; GCC reads both the same.
- `alignas(16) M4x4` is `TYRA_M4X4_ALIGN16 M4x4`. An M4x4 is 64-byte aligned,
  so a weaker alignas is ill-formed: clang refuses it, while GCC accepts it
  and really lays the object out at 16. The macro keeps that on GCC.
- nxdk's libc++ has no iostreams and its libc no `mallinfo`, so the start-up
  banner's console text and `Info::getFreeRAMBytes` have NXDK branches.
- The MSVC-style C++ ABI puts a variable's type into its symbol name, so the
  VU program stand-ins in `ps2sdk_stubs.cpp` match the engine's declarations
  exactly under NXDK.

## Building

```sh
tools/xbox/setup.sh             # once: nxdk, pbGL and ps2sdk headers, pinned
export NXDK_DIR=~/.config/tyra-editor/toolchain/xbox/nxdk PATH=$NXDK_DIR/bin:$PATH
cmake -S vendor/tyra/xbox -B build-xbox \
      -DCMAKE_TOOLCHAIN_FILE=$NXDK_DIR/share/toolchain-nxdk.cmake \
      -DTYRA_PS2SDK_SRC=~/.config/tyra-editor/toolchain/xbox/ps2sdk \
      -DTYRA_PBGL=~/.config/tyra-editor/toolchain/xbox/pbgl
cmake --build build-xbox -j
```

The host needs `git make cmake clang lld llvm bison flex`. A clean build
takes under a minute on eight cores. The result is `build-xbox/tyra-xbox-hello.iso`,
with `build-xbox/tyra-xbox-hello-disc/` (the XBE and the game files) next to it.
`-DTYRA_XBOX_GAME=<project>` builds an editor project the same way, from its
`bin/` folder (build the project for PS2 first so its assets are baked).

`setup.sh` also patches nxdk's C library twice (real float `printf`, weak
`strtod` stubs; see the traps table). An nxdk set up before those patches
stops the configure with a message: re-run `tools/xbox/setup.sh` (it patches
in place and rebuilds the libraries) and delete the build folder.

To run it: xemu (`flatpak install flathub app.xemu.xemu`) with an MCPX boot ROM,
a flash BIOS and a hard-disk image, then *Machine > Load Disc* the ISO. The
BIOS files must come from a console you own and never go into this repository.
A modded Xbox runs the same ISO or the `-disc` folder.

The game writes its console output (`TYRA_LOG`, warnings, the assert text) to
`E:\tyrax-log.txt` (stderr to `E:\tyrax-err.txt`), flushed to disk twice a
second and on `exit()`. A failed assert calls `exit()`, and on an Xbox that
reboots into the disc again, so a crash looks like a game stuck on the logo.

### xemu without a screen (cloud, CI)

The scripts used for every check below are in `tools/xbox/xemu/` (README there).

- Run it under Xvfb with `LIBGL_ALWAYS_SOFTWARE=1`. The flatpak needs a system
  D-Bus (`mkdir -p /run/dbus; dbus-daemon --system --fork`) and is started with
  `dbus-run-session -- flatpak run app.xemu.xemu -s`. Screenshot the window
  whose title starts with `xemu | `, not the root window (that one is black).
- Hard-disk image: an 8 GB sparse file formatted with
  [fatx](https://github.com/mborgerson/fatx)'s `libfatx` (retail layout). Make
  a fresh one each run: the kernel updates a file's size only on close, so a
  copy read back from an old image shows a stale log. Reading the raw image
  for the log text works at any time.
- A controller: put `[input.bindings]` with `port1_driver = 'usb-xbox-gamepad'`
  and `port1 = 'keyboard'` near the top of `xemu.toml` (xemu rewrites the file
  and drops sections it does not expect lower down). `[sys] mem_limit = '128'`
  gives the machine 128 MB.
- `-s` opens a GDB stub on port 1234. With a link map
  (`-DCMAKE_EXE_LINKER_FLAGS=-map:<file>`) it answers "where is it stuck":
  sample `eip` a few times, or `hbreak *<main>` to see whether the game keeps
  rebooting. The hello sample's "60 frames then nothing" was a reboot loop
  found this way.

## nxdk and pbGL traps

Each of these cost a debugging session; the fix is in the tree.

| Trap | What happens | Fix here |
|---|---|---|
| nxdk libraries build at `-O0` | libc, libc++, SDL and pbkit run unoptimised | `tools/xbox/setup.sh` passes `CFLAGS=-O2 CXXFLAGS=-O2` |
| PDCLib's `memcpy`/`memset`/`memmove` copy one byte at a time | every buffer copy is slow (very slow in xemu) | `xbox/src/xbox_memops.cpp` (`rep movsd`) |
| `fopen`/`ifstream` pass `/` to the kernel, which wants `\` | `D:/crate.mtl` fails to open, the model asserts, the console reboots | `xbox/src/xbox_open.cpp` replaces `_PDCLIB_open` |
| PDCLib `printf` has no `%f` | `%f`/`%e`/`%g` print nothing and leave the double on the argument list, so every later argument is read from the wrong place (the debug HUD showed `FPS /`) | `tools/xbox/setup.sh` splices a float formatter (`tools/xbox/pdclib_float.c`) into PDCLib's `_PDCLIB_print.c`: 17 significant digits, later digits print as 0 |
| nxdk's `strtod`/`strtof`/`strtold` are `assert(0)` stubs | reading any float from text (`stream >> float`, `std::stof`, `atof`) reboots the console: the roads example stopped on its loading screen | `xbox/src/xbox_strtod.cpp` (decimal parser, no hex floats); `setup.sh` marks nxdk's stubs weak so it wins at link time |
| pbGL vertex arrays | the pointer's low 26 bits go to the GPU as a physical address (heap memory reads garbage); stride 0 is passed through as 0; even fixed it drew nothing in xemu | each draw is an NV2A inline array (`NV097_INLINE_ARRAY`) written straight into the push buffer between pbGL's `glBegin`/`glEnd` (`drawInline` in `xbox_platform.cpp`) |
| pbkit's push buffer: 512 KB, rewound only at the swap | pbGL's immediate mode spends ~17 words a vertex, so past ~7,700 vertices a frame it ran off the end (texture-feeds is 13,600) | 4 MB buffer (`pb_size` before `pbgl_init`), inline arrays at 6 words a textured vertex, and a draw that would not fit rewinds first |
| `pb_reset` | stops waiting for the GPU after 100 ms and returns: with the GPU further behind, new words land on ones it still has to read (xemu ends with "Reserved pb command" or "Dma value is out of range") | `reservePush` waits for `pb_busy` to clear first, as pbGL's swap does; wait like that before any `pb_reset`. `reservePush` runs before every inline draw and every sprite: a page of text, one sprite a letter, does not fit in the slack |
| Opening the sound device from a second `std::thread` | the game never got past a black screen (every run in xemu, 2.23.0 and 2.24.0); the log stops after "video up" | `audsrv_init` in `pc_audio.cpp` opens it on the calling thread under `TYRA_XBOX`; only PC uses `startSound()` |
| `pbgl_init` returns 0 on success | treating it as a bool exits on success | checked as an error code |
| SDL's Xbox joystick driver | turns the analog face buttons into on/off; `SDL_Init` can stall in USB set-up | `xbox_pad.cpp` reads the XID report itself; USB starts on a background thread |
| `printf` inside a USB transfer callback | the callback runs in interrupt context: the game hangs | callbacks only copy the report; logging happens in the game thread |
| `cxbe` sets "limit to 64 MB" | a 128 MB console still gives the game 64 MB | `tools/xbox/xbe_flags.py` clears it after every build |
| A stock (retail) BIOS | uses 64 MB even on an upgraded board (xemu with `mem_limit = '128'` too) | 128 MB needs an upgraded console with a 128 MB-capable modded BIOS |
| pbGL `glViewport` | rows count from the bottom (GL style), and it only scales: the NV2A does not clip to it | targets use `glViewport(0, 480 - size, ...)` plus `glScissor` as the real clip |
| `SET_TRANSFORM_CONSTANT` is a 32-word method window | a 60-word burst ran past it into the back-light methods; xemu stopped with "Invalid back light type" | constants go in bursts of at most 32 words; the load cursor moves on by itself |
| pbGL's `glBegin`/`glEnd` each kick the push buffer | a draw paid for several DMA kicks | a draw is one `pb_begin`/`pb_end` span after `pbgl_state_flush()` |
| `-stack` default 64 KB | the engine overflows the main thread's stack | `-stack:1048576` |
| The engine records a frame's 3D (`Vif1Queue`) and plays it at the next "foreign" GS work | with the frame pipeline on (the roads example), the scene was drawn after the swap, under the next frame's clear: a sky-coloured screen with only the HUD | `endFrame`, `drawSprite` and `alphaMask` call `Vif1Queue::beforeForeignWork()` first, as the PC does |
| CMake does not relink when nxdk's libraries change | a re-patched `pdclib.lib` is not picked up | delete the build's `.exe` (or the build folder) after re-running `setup.sh` |
| pbkit draws only into its own screen-sized buffers | no way to point the GPU at a multisampled (bigger) surface | `setup.sh` appends `pb_target_surface` / `pb_target_back_surface` to pbkit (`tools/xbox/pbkit_surface.c`); they leave pbGL's depth/stencil test flags alone |
| pbGL fog | no distance or start/end setting, no fog term in its final combiner, and `glFogfv` packs the colour red-high where the NV2A wants red in the low byte | fogged draws set `FOG_MODE`/`FOG_GEN_MODE`/`FOG_PARAMS`/`FOG_COLOR` and the final combiner themselves, then switch fog off ("Fog and dynamic lights") |
| pbGL `glStencilFunc` | stores the reference but never sends `STENCIL_FUNC_REF`: every stencil test compared against 0 | the mask code pushes `NV097_SET_STENCIL_FUNC_REF` itself |
| A CLEAR_SURFACE of the stencil | clears all eight bits, whatever the stencil write mask | partial clears (the mask bit, the count bits) are a full-viewport quad with only the stencil written |
| pbGL `glBlendColor` | converts each float to a byte without clamping: 1.0078 (GS FIX 129) wrapped to 1/255 | the constant is clamped to 1.0; FIX above 128 scales the vertex colour |
| `pb_target_surface` (copied from pbkit's `set_draw_buffer`) | and pbkit's own target calls set `CONTROL0` bit 16: the surface is w-buffered, so depth is the distance in whole units. The torch map shadowed everything, floors showed stripes of the ground below, faces showed through heads | `targetSurface`, `targetBackSurface`, `targetBackBuffer` and `targetExtraBuffer` push `CONTROL0` without that bit after every switch; never call pbkit's directly |
| `SHADOW_COMPARE_FUNC` values | nxdk's `nv_regs.h` names 3 GEQUAL; xemu reads the GL order (NEVER 0, LESS 1, EQUAL 2, LEQUAL 3, GREATER 4, NOTEQUAL 5, GEQUAL 6, ALWAYS 7) | 6 = lit where the stored depth is at least the pixel's |
| A depth texture on the 2D stage program | xemu compares the texel with 0, not with r/q | unit 1 uses stage program 2 (PROJECT3D), which compares with r/q |
| Swizzled depth textures (`SZ_DEPTH_X8_Y24_FIXED`) | xemu logs "unimplemented texture color format" and the game hangs | the map is linear (`LU_IMAGE_DEPTH_X8_Y24_FIXED`) |
| `RendererCore3D::getViewProj` on a frame with no camera | asserts (a reboot: the game sat on its boot logo) when a post pass asked for it during the splash | the view-projection is kept from the frame's own 3D draws |
| PDCLib `floor`/`ceil` (x87 asm) | `andl`/`orl` 32 bits on the 16-bit stack slot that holds the FPU control word | the haze code rounds with integer casts |
| A busy-wait on another thread's flag | single core: the waiter spins until the scheduler's quantum ends | `TYRA_PC` branch in `Vif1Queue::start`; the DMA stand-in sleeps |

## Status

| Part | On Xbox |
|---|---|
| Engine, PC layer, hello sample: compile and link with nxdk | Works (2.7 MB XBE) |
| Boot in xemu with a real console's BIOS | Works: logo, then the hello scene at a steady 60 fps |
| Static pipeline: colours, textures, directional lighting, depth modes | Works, drawn as inline arrays, lighting in an NV2A vertex program; env pass, add/sub blending written, not yet seen. The log prints `N fps, V vertices a frame, R push rewinds` every 5 s |
| Editor-made games (texture-feeds, mirror-room, vehicle-playground examples) | Boot and draw; vehicle-playground (roads, traffic, 65,000 vertices a frame) matches the PC picture at ~32 fps in xemu |
| Mirrors (re-drawn geometry) and camera feeds (render to texture) | Work, matching the PS2 pictures; raytraced mirror is traced on the CPU, built but not run here |
| Sprites (the logo) | Works; animated boot splashes (flipbooks) play |
| Video modes | 480i/480p, 720p and widescreen from the dashboard settings ("Video modes" above); checked in xemu |
| Anti-aliasing | 4x (or 2x) multisampling at 640x480 ("Anti-aliasing" above); checked in xemu |
| Textures | 3D textures DXT1/DXT5 with mipmaps ("Textures" above) |
| Controllers | XID driver: a controller plugs in under xemu and its reports arrive; button and pressure mapping not yet checked with a pad (xemu ignored synthetic key presses) |
| 128 MB consoles | The XBE asks for all memory; needs an upgraded console + modded BIOS to get it |
| Install to hard drive | Works in xemu: copies the disc to `E:`, the next boot reads from it ([hdd-install.md](hdd-install.md)) |
| Memory card saves on the hard disk | Written; not yet run |
| Audio | SDL2 audio device under the shared mixer; not yet listened to |
| Billboard bags (rain, particle sprites) | Expanded into quads on the CPU like the PC (`platform/billboard_expand.hpp`); built, not yet seen in xemu |
| Ground cover (grass cards) and the GS alpha test | Grass expanded on the CPU like the PC ([ground-cover.md](ground-cover.md) "PC and Xbox"); clear cutout texels dropped with `GL_ALPHA_TEST` (GEQUAL 1/128); the grass test project builds as an ISO, not yet seen in xemu |
| Skinned characters (SkelInstance) | Work, skinned on the GPU ("Skinning" above); the character-generator example matches the CPU-skinned picture |
| Fog, dynamic lights (spot, point) | Work ("Fog and dynamic lights" above); checked in xemu on the lighting example |
| Bump mapping | Works under spot/point lights from `.nrm.png` twins ("Bump mapping" above); checked in xemu on a mansion test scene (80,000 vertices, 20 bumped draws a frame) |
| Live reflections (`@sky` materials) | A cube map of the room, one face redrawn a frame, mirror-true on floors ("Shiny surfaces and the room probe" above); checked in xemu on a test floor and the mansion test scene |
| Shadow volumes (stencil mask, `dateLit` light passes) | Work ("Shadow volumes" above); checked in xemu on the lighting example against the PC picture |
| Projected light pools (S/T/Q) | Work ("Projected light pools" above); the lighting example matches the PC picture |
| Spot light shadow map (torch) | Works ("Spot light shadow map" above); checked in xemu on the lighting example with the debug view |
| Post effects: bloom, colour grading | Work ("Glow and colour grading" above); checked in xemu on the lighting example |
| Heat haze | Works ("Heat haze" above); checked in xemu with a source on the lighting example's block |
| Packed meshes, motion blur / depth of field / god rays / grain, lamp shadow maps | Not yet |

## Plan from here

1. ~~First boot in xemu~~ (done, 2026-12-21).
2. **A generated game** (the showcase example), as the PC target did.
3. **Sound**: an SDL2 audio device under the shared miniaudio mixer.
4. ~~Real pressure buttons~~ (written, 2026-12-21; check with a real pad).
5. **Shader path.** Lighting runs in an NV2A vertex program (done,
   2026-12-21), and so does skinning (done, 2026-12-21). Next: register
   combiners for the PC's per-pixel effects.
6. **Shared features**, built once for every target:
   - *Button prompts per platform*: the game asks the engine which button set
     it runs on (PS2, Xbox, PC keyboard, PC pad) and shows prompts and
     controller pictures drawn for the project, never copied.
   - *Optional hard-drive install / cache*: done on Xbox
     ([hdd-install.md](hdd-install.md), `platform/install.hpp`); the PS2 HDD
     cache implements the same calls next. The game always runs fully from
     the disc.

Risks: pbGL is young (no non-power-of-two textures, partial GL), so a gap may
mean drawing through pbkit directly. xemu is more lenient than the console, so
real hardware has the last word. 64 MB is shared by CPU and GPU, which is
more than the PS2's 32 + 4 MB but needs watching once textures are kept at higher
resolution.
