# World detail dial (whole-world texture resolution)

One number turns the resolution of every **world** texture up or down at
runtime, while characters stay sharp. `0` is full detail, `1` half, `2` a
quarter, `3` an eighth; values in between blend the two nearest levels, so a
Tween gives a smooth dissolve from crisp to blocky. Made for effects such as
a "sanity" or "focus" meter, a dream sequence, or a retro flashback.

## Using it

1. **Project Settings > Graphics > World detail mipmaps** on
   (`"worldDetailMips": true` in the project file).
2. Add a **Set World Detail** flow node (Scene category). Type a level, or
   wire a number into it (a variable, a Tween).

Scripts can do the same with `ctx.worldDetail = 2.0F;` (a negative value
leaves the dial alone). Engine code can call
`Tyra::WorldDetail::setLod(x)` directly.

## What it does

- The first time a static (world) mesh draws a texture, the engine builds up
  to three smaller copies of it: half, quarter and eighth size. Palettized
  textures keep their palette (the most common index of each 2x2 wins; a
  4-way tie averages and picks the nearest palette colour), true-colour
  textures are box filtered.
- The copies go into VRAM right after the texture, exactly where the GS's
  **automatic mip addressing** (`TEX1.MTBA = 1`) expects them, so there is no
  extra register per draw: the `TEX0` write every static draw already makes
  is what tells the GS where the levels are.
- Each static draw's `TEX1` then uses a fixed LOD (`LCM = 1`, `LOD = K`) set
  from the dial, with nearest sampling inside a level (crunchy pixels). A
  fractional dial uses `NEAREST_MIPMAP_LINEAR` to blend two levels.
- The dynamic/skinned pipeline (player, enemies) never reads the chain.

## Cost

- **CPU/VU1 per frame: none** measured. Safe-room test (8 textured props,
  PCSX2, accurate timing): FRAME 33.83 / 33.84 / 33.81 / 33.83 ms at levels
  0 / 1 / 2 / 3.
- **VRAM:** about one third more per texture (the chain), allocated with the
  texture and evicted with it.
- **Load:** a one-off EE pass per texture to build the levels.
- **GS fill:** sampling a smaller level is never slower. The blended
  (fractional) mode reads two levels; PCSX2 does not time GS fill, so check
  it on hardware before leaning on long blends.

## Limits

- Textures must be at least 32 texels wide, power-of-two, and no taller than
  wide (the GS lays out automatic levels from the width alone). Others draw
  at full detail whatever the dial says.
- Turn the setting on before the first frame. A texture that was uploaded
  without its chain (a scene-load preload) is re-uploaded once with it.
- Palette variants (crowd recolours) use their base texture's chain.
- Hot-reloaded textures keep the chain they were first built with.

## Ideas it opens

- **Hand-authored levels:** the levels are ordinary images, so an artist can
  supply their own "degraded" versions instead of shrunk copies (a level
  that is a different, wrong picture).
- **Per-object focus:** the same TEX1 word can be overridden per object to
  keep what the player is looking at sharp while the rest degrades.
- **Distance mipmapping:** `LCM = 0` with the dial as a bias gives classic
  distance-based mipmaps (less shimmer on far floors).
