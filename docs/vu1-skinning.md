# Skinning animated characters on VU1 (TyraX Omni)

On the PS2, an animated character used to be re-skinned by the main CPU (the
EE) every frame: every corner of every part was blended by its bones through
VU0 macro mode, written back to RAM, and only then sent to VU1 to be drawn.
For a detailed hero that was most of the frame. Now the EE only works out the
bone matrices (the *palette*) and sends them to VU1 once per character per
frame. A small VU1 program, the **skin step**, blends each package of corners
right before the normal draw program runs on it.

Measured in PCSX2 on a 52-bone hero (body + hair cards, about 21k corners,
drawn with two extra light passes):

| Scene | Old path (EE) | Skin step (VU1) | RAM |
|---|---|---|---|
| Shower test room, hero only | 22.4 ms | 12.4 ms | +1.6 MB |
| Mansion corridor, idle | 16.7 ms | 8.7 ms | +1.6 MB |
| Mansion corridor, after a walk | 19.3 ms | 11.1 ms | +1.6 MB |

The picture is the same. PCSX2 does not charge VU1 time the way a real PS2
does: on a console the skin step costs about 45 VU1 cycles per corner, which
runs at the same time as the EE's next work but adds to VU1's share of the
frame. Check a VU1-bound scene on hardware before counting on the full gain.

## When it is used

The generated game (`updateAndRenderAnimObjects` in
`src/game_templates.inc`) picks the skin step for an animated object when all
of these hold:

- the target is the PS2 and the skin step is resident in VU1 micro memory
  (`StaPipCore::canSkinOnVU1()`; it needs VU1 clipping, the default);
- the model has at most 64 bones (`VU1_SKIN_MAX_BONES`,
  `SkelInstance::vu1Supported()`); corners carry the importer's usual four
  weights;
- every visible part is textured;
- no grime wash is moving across it through an overlay without a reveal order
  (a texture that is not palettized): that one needs per-vertex alpha, which
  the skin step cannot carry. Palettized grime washes on the skin step;
- it is not a raytraced-mirror proxy (`RT_ANIM_PROXIES`, which reads the
  corners on the EE).

Anything else keeps the old EE path, unchanged. PC and Xbox never use it:
`canSkinOnVU1()` is false under `TYRA_PC`, and the Xbox skins on its own GPU
([xbox-target](xbox-target.md)). `kVu1Skinning` at the top of
`updateAndRenderAnimObjects` switches the skin step off for an A/B run.

Mirrors, camera feeds and portal views draw the same bag again, so they get the
skin step too. So do skin overlays ([skin-overlays](skin-overlays.md)): the
grime and damage passes draw their compacted triangles from bind-pose copies
with the matching slice of the skin stream, and the water pass reuses the
part's own arrays. Its streak UVs are projected once from the bind pose, so
they stay on the skin as he moves instead of sliding through it. Pose sharing (`meshOwner`), animation LOD and mesh LOD tiers work
as before: the palette is shared, each tier has its own bind arrays.

## How it works

- **Bind data per corner.** `SkelInstance::vu1Arrays(part, lod)` builds, once
  per part and tier, bind-pose positions and normals per corner plus a 16-byte
  *skin stream* (`StaPipSkinVertex`): four weights quantised to 1/32768 (the
  rounding remainder goes to the first) and four palette addresses. These are
  shared by every instance of the model.
- **The palette.** `SkelInstance::ensurePalette()` evaluates the pose
  (`evalPose`, the same code the EE skin used) but does not skin. The bag's
  `skin` field (`StaPipSkinBag`) points at the palette, the stream, the bone
  count and per-package boxes.
- **One run per bag.** `StaPipQBufferRenderer::beginSkinRun` flushes VU1, moves
  the double buffer down (`BASE 22`, `OFFSET half(bones)`) and unpacks the
  palette into the top of VU1 data memory, just below the clip scratch. Each
  package then carries its skin stream at `+2+3N` and a META quadword at
  `+2+5N` naming the draw program's entry, and starts the skin step with
  `MSCAL`. The skin step blends positions and normals in place and jumps to
  the draw program. `endSkinRun` (or the last package) puts the buffer back.
- **Package size.** `StaPipSkinLayout::packageVerts(bones)` is the largest
  multiple of 3 that fits the shrunken half-buffer with clipping output: 54
  corners for 52 bones.
- **Culling.** Bind-space boxes per package are moved by the palette once per
  pose (`SkelInstance::vu1Bounds`, centre and absolute-rotation extent); a
  package outside the view is skipped and a package across an edge is clipped
  on VU1 with only the planes it crosses.
- **Baked replay.** A whole visible skinned bag is recorded once into the
  baked VIF stream and replayed with one DMA REF every frame after; only the
  palette upload is new each frame. The bake key does not change with the pose
  because the corners on the EE never change. This replay is where most of
  the gain comes from.

- **Big parts split.** One baked entry replays as one DMA REF, whose length
  is 16 bits (0xFFFF qw); a part baked at about five quadwords a corner passes
  that near 13k corners. `StaPipCore::renderSkinned` draws a part over
  `kSkinChunkCorners` (12 000) as consecutive sub-bags on package boundaries,
  each its own baked entry, sending the object data again before each. (Cutting
  one arena into several REF tags does not work: a tag's upper half reaches the
  VIF, and inside an UNPACK's data it is taken as data.)
- **Its own baked room.** Every skinned bag drawn in a frame adds its corners
  (five quadwords each) to an allowance on top of the static budget, capped by
  `TYRA_STAPIP_BAKED_SKIN_BUDGET_QW` (4 MB). Before, a hero with overlays
  (body, hair, grime, damage, water) evicted its own passes every frame.
- **Back from the EE.** A character leaving VU1 for the EE skin drops its baked
  passes at once (`StaPipCore::dropBaked`), and one coming back hands the EE
  skin outputs straight to the heap (`SkelInstance::releaseOutputs`), so a
  shower does not leave both copies held.

With overlays, in the shower test room (PCSX2, same 52-bone hero):

| Phase | Old path (EE) | Skin step (VU1) |
|---|---|---|
| No overlays | 23.8 ms | 10.8 ms |
| Grime, damage | 25-29 ms | 9.9 ms |
| Wash (EE skin either way) | 35-49 ms | 39-54 ms |
| Wet, blood, drying | 36-39 ms | 10-10.5 ms (after a short settle) |

**When memory is nearly full.** The baked stream leaves 4.5 MB of the heap
free. A character with overlays in a busy room can reach that line, and the
stream used to answer by clearing itself, refill to the line and clear again,
for ever. Since 2.26.1 it frees only what is missing
(`StaPipBakedStreams::trimForHeadroom`, longest unused first), starts at a
line below the one its own allocations keep, and the overlays hold less
themselves. The same shower test with a 10,500-triangle hero, 1.5 MB fuller:

| Phase | 2.23.0 | 2.26.1 |
|---|---|---|
| No overlays | 14.1 ms | 14.5 ms |
| Grime and damage | 38.5 ms | 16.5 ms |
| Wash | 71.7 ms | 21.7 ms |
| Blood | 58.1 ms | 18.9 ms |

(The 2.26.1 run also had the grime off the head, where it did not belong; with
it still there the four phases measured 14.2, 15.7, 28.1 and 17.7 ms.)

## Limits and follow-ups

- The skin step blends every corner, so a vertex shared by six triangles is
  blended six times. Skinning unique vertices once per package would cut the
  real-PS2 VU1 cost.
- The VU1 arrays cost about 1.2 MB for the hero, and the baked stream about
  0.4 MB, more with overlays (about 2 MB more in the shower test).
- VU1 micro memory: the skin step is 50 instructions; with it the resident
  programs use 2030 of 2042 words.
