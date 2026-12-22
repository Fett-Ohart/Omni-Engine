# The painterly look: the rules

What makes a house, a sword and a fox look like they belong to one world. This
is for the [modern look](pc-target.md#the-vulkan-build) on PC; the old consoles
have their own look and none of this touches it.

The numbers live in two files, so that changing one changes the whole world:

- `vendor/tyra/pc/shaders/modern_style.glsl`: how light is drawn. How flat it
  is, where light turns to shade, the bright edge, the colour of shade.
- `vendor/tyra/pc/src/pc_style.hpp`: the house materials, one line each.

## Light

1. Light falls in soft steps, not like a photograph (`kPainted`, `kEdge`).
2. Shade is never grey or black: blue from the sky, warm from the ground.
3. A thin bright edge lifts shapes off what is behind them (`kRim`).

## Materials

4. Everything is made of something on the list: painted, wood, polished,
   stone, plaster, thatch, iron, steel, gold, cloth, leather, fur, feathers,
   skin, horn, eye, gem, glazed, glass, food, wet. Need another? Add a line, don't
   make a one-off.
5. Rough and soft unless there is a reason. Only metal, water, glass, gems,
   eyes, glaze and wet things may shine.
6. Metal is metal or it isn't: 0, or 0.9 and up.

## Colour pictures

7. No black and no white: every channel's darkest tenth stays above 12 of 255
   and its brightest tenth below 245.
8. No light painted in. Shadows come from the sun, so a model must look flat
   and even when nothing lights it. No season either: leaves and grass are
   painted in summer green without snow, and the time of year
   (`Scene::spring`, `autumn`, `bare`, `snow`) tints them while drawing.
9. Big shapes first. Broad strokes of a few near colours; fine grain belongs
   in the bump picture, and little of it.

## Shapes

10. A shape should be known by its outline alone. Exaggerate it a little:
    thick handles, big paws, crooked roofs.
11. Edges are rounded. Nothing in this world has a razor edge but a blade.

## Drawn, not photographed

12. Cel shading is for what was built: houses, bridges, furniture, props get
    three flat tones and an ink outline. People, land and plants, and the sky
    stay soft. The four settings are in
    [the Vulkan build](pc-target.md#the-vulkan-build).

Rules 4 to 7 can be measured, and `python3 tools/pc-style-check.py <files or
folders>` does it for models and pictures (it needs Pillow and numpy). The rest
need eyes.
