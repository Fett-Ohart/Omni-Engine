# Skin overlays: grime, damage, running water (TyraX fork)

Extra blended passes over an animated object's skinned parts, drawn right after
each part. Built for Lucid's hero, who gets dirty and hurt during a night and
can wash in a shower.

| Slot | What | Texture | Driven by |
|---|---|---|---|
| 0 | grime | 8-bit palette PNG on the part's own UVs; palette **alpha = reveal order** | level 0..1, optional wash front |
| 1 | damage | same format | level 0..1 |
| 2 | running water | any RGBA streak texture | wetness 0..1, panic 0..1 |

## Script API (`ObjectRef`)

```cpp
head.setSkinOverlay(0, "overlays/silas_grime_pal.png", "skin", 0.25F, 0.62F);  // soft, strength
head.setSkinOverlay(1, "overlays/silas_damage_pal.png", "skin", 0.18F, 0.9F);
head.setSkinOverlay(2, "overlays/water_streak.png", "", 1.0F, 0.55F);           // strength = opacity when wet
head.setSkinOverlayLevel(0, grime);      // 0..1, free every frame
head.setSkinOverlayLevel(1, damage);
head.setSkinOverlayWash(0, progress);    // shower: 0 = dirty .. 1 = clean; < 0 = off
head.setSkinWater(wet, panic);           // panic near 1 turns the water to blood
```

`partMatch` picks parts whose texture path contains it ("" = every textured
part). Paths are game paths (no `res/`).

## How it works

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
  wash starts in.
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

Converter for the overlay PNGs: Lucid's `tools/overlay2pal.py` (RGBA with
alpha = order -> 8-bit palette, 64 order bins x 4 colours, or 32 x 8 for
damage's per-item colours).

## Cost (PCSX2, Lucid test head: skin part 5.7k corners, hair 4.1k)

| | head still | head animated |
|---|---|---|
| no overlays | 9.1 ms | 25.7 ms |
| + grime | +1.7 | +5.4 |
| + damage | +1.8 | +5.3 |
| wash front running | +11.7 | +5 more |
| running water (all parts) | +19.5 | +12 |

A still head's passes come from the baked command cache. Anything whose data
changes every frame (a moving skin, the wash alphas, the scrolling water) is
rebuilt on the EE every frame, roughly 1 ms per 1k vertices. The animated
baseline itself (25.7 ms for one head) shows the same cost; it is the
VU1-skinning item on the roadmap, not an overlay problem.

## Next

1. **Draw only the triangles that show.** Damage marks cover a few percent of
   the skin, and a clean triangle needs no grime pass. Precompute each
   triangle's highest order and draw a compacted list per level (and skip
   fully clean triangles during a wash). Expected: damage pass ~10x cheaper.
2. Water only on the skin and hair-free parts, or every other frame.
3. Body and clothes overlays once the v3 body exists (same API, more parts).

## Found while testing

- Two 512 px textures on the head made VRAM overflow, and textures drew as
  garbage into the frame buffer (top-left of the screen). Shrinking to 256 px
  fixed it. The allocator should refuse instead of overlapping the frame
  buffer: worth a separate fix.
- UV atlases with black gutters bleed black at 256 px (no mipmaps here):
  dilate islands before baking.
