# Skin overlays: grime, damage, running water (TyraX fork)

Extra blended passes over an animated object's skinned parts, drawn right after
each part. Made for a character who gets dirty and hurt during play and can
wash clean again (rain, a bath, a shower).

| Slot | What | Texture | Driven by |
|---|---|---|---|
| 0 | grime | 8-bit palette PNG on the part's own UVs; palette **alpha = reveal order** | level 0..1, optional wash front |
| 1 | damage | same format | level 0..1 |
| 2 | running water | any RGBA streak texture | wetness 0..1, panic 0..1 |

## Script API (`ObjectRef`)

```cpp
head.setSkinOverlay(0, "overlays/hero_grime_pal.png", "skin", 0.25F, 0.62F);  // soft, strength
head.setSkinOverlay(1, "overlays/hero_damage_pal.png", "skin", 0.18F, 0.9F);
head.setSkinOverlay(2, "overlays/water_streak.png", "", 1.0F, 0.55F);           // strength = opacity when wet
head.setSkinOverlayLevel(0, grime);      // 0..1, free every frame
head.setSkinOverlayLevel(1, damage);
head.setSkinOverlayWash(0, progress);    // washing: 0 = dirty .. 1 = clean; < 0 = off
head.setSkinWater(wet, panic);           // panic near 1 turns the water to blood
```

`partMatch` picks parts whose texture path contains it ("" = every textured
part). Paths are game paths (no `res/`).

## How it works

- **Skinned on VU1 on the PS2.** The overlay passes go through the same VU1
  skin step as the body ([vu1-skinning](vu1-skinning.md)): compacted grime and
  damage triangles carry bind-pose positions and their slice of the skin
  stream, and water reuses the part's arrays, its streak UVs projected once
  from the bind pose. A moving wash front (wash between 0 and 1) goes the same
  way: its thin band draws as a bag of its own at half the grime level, so the
  line fades by the reveal order. Only an overlay without a reveal order (a
  texture that is not palettized) still needs the EE skin while it washes.
- **Levels cost a palette, not texels.** At first use the overlay's base
  texture is loaded and `kSkinOvStages` (32) palette variants are built with
  `alpha = clamp((order - (1 - level)) / soft) * strength` (the
  `Texture(base, rgba, entries)` crowd-variant constructor). A level picks a
  variant: 1 KB of CLUT in VRAM, the texels are shared. Variants are kept for
  the session (`skinOvTextures`).
- **Wash front.** While `wash` is in 0..1 the grime pass gets per-vertex
  alpha: `order = 1 - height01 - 0.45 * columnNoise`, alpha =
  `clamp((order - (wash * 1.6 - 0.5)) / 0.06)`. The top clears first and
  streaks run ahead of the line. The order is built once from the pose the
  wash starts in, or from the bind pose when VU1 skins the character. PC and
  Xbox use the per-vertex alpha; on the PS2's skin step a bag has one colour,
  so the band uses half the level instead.
- **Running water.** UVs from a projection of the skinned positions
  (`u = (0.8x + 0.6z) * 3`, `v = 1.5y + 1.8t`), so streaks run down and
  scroll. Tint goes from clear grey to dark red as `panic^2`. **Mirrors and
  camera feeds always draw the clear tint** (mirrors show the truth); they use
  their own bag and colour so a recorded main-view draw is never rewritten.
- **Unlit.** The lit VU1 programs ignore vertex colour, and vertex alpha is how
  the wash works, so overlay passes are unlit. Their colour is one light sample
  at the object (scene ambient + half the diffuse + live lights).
- **Depth.** Same triangles again: `PipelineZTest_TestOnly` (GEQUAL, no z
  write), and every pass over a part is pinned to one VU1 package size
  (`pinPackageSize`) so they classify against the frustum identically.

Converter for the overlay PNGs: any small script that turns RGBA (alpha =
reveal order) into an 8-bit palette, 64 order bins x 4 colours, or 32 x 8 for
damage's per-item colours.

## Cost (PCSX2, a test head: 3.5k-tri head, 2.1k-tri hair)

| | head still | head animated |
|---|---|---|
| no overlays | 6.0 ms | 11.6 ms |
| grime (most of the skin) | +0.3 | +3 to +7 (rises with coverage) |
| damage | +0.3 | under +0.1 (a few marks) |
| washing: wash front + water | +1.6 | about +6 |
| water at full panic (all parts) | about +2 | about +11 |

What keeps it cheap:

1. **Only the triangles that show.** At load each triangle gets the highest
   order under its UV box. A grime/damage pass draws a compacted copy of the
   triangles above the current level, rebuilt only when the skin moves, the
   level stage changes or the wash front steps. Damage marks are a few
   percent of the skin, so the damage pass almost vanishes.
2. **The wash moves in 2% steps** and splits the grime into the fully dirty
   run (one colour) and a thin band at the wash line, which is the only part
   drawn at half the level (per-vertex alpha on the EE path). The arrays have
   room for what shows plus half again, so they move only a few times while a
   level climbs and never during a wash. At level 0 they go back to the heap:
   room for the whole part used to cost 64 bytes a corner in each slot, 0.9 MB
   for a 14,500-corner body.
3. **Water scrolls by palette.** A palettized streak texture (entries 1..32
   are one cycle, entry 1 = the drop's head) gets 32 rotated palettes; the
   UVs stay put and only a 1 KB CLUT changes per frame. Any other texture
   scrolls its UVs instead, which rebuilds the pass on the EE every frame
   (about 1 ms per 1k vertices).

Anything whose positions change every frame (an animated skin) is rebuilt on
the EE every frame, so overlays on a moving hero cost about what drawing the
covered part again costs. That is the VU1-skinning roadmap item.

The baked draw cache (`TYRA_STAPIP_BAKED_BUDGET_QW`, 4 MB of EE RAM) holds
a copy of every baked bag's vertices. The first test head (9.5k tris) plus
the shower room filled it, and bags that no longer fit fell back to the slow
retained route (+10 ms). Keep heroes inside their budget.

## Next

- `match` is a plain substring of the part's texture path: name a head's
  texture so it does not contain the body's word (`skin`), or the body's
  overlay lands on the face through the wrong UVs.
- The wash line steps by triangle; a finer band (subdivide edge triangles
  or a wider alpha ramp) would soften it.
- Body and clothes overlays once the v3 body exists (same API, more parts).

## Found while testing

- Two 512 px textures on the head made VRAM overflow, and textures drew as
  garbage into the frame buffer (top-left of the screen). Shrinking to 256 px
  fixed it. The allocator should refuse instead of overlapping the frame
  buffer: worth a separate fix.
- UV atlases with black gutters bleed black at 256 px (no mipmaps here):
  dilate islands before baking.
