# Several live lights on one surface (TyraX fork)

The static colour programs have ONE dynamic light slot per mesh
(`RendererCore::pickDynLight`, `CalculateTyraSpotLight`). A wall between two
lamps and the torch was lit by only the strongest of the three.

## How it works

`StaPipCore::maxExtraLights` (project setting **Extra lights per surface**,
`extraLightPasses`, 0-3) lets more lights add up:

1. The bag is drawn as always, with its normal pick (rank 1).
2. `renderExtraLights` ranks the next lights by calling `pickDynLight` again
   with the lights already used masked out (`skipMask` bits, `withSpot=false`
   once the torch is used), and keeps those that really reach the bag's world
   sphere (range, and the cone for spots).
3. Each further light draws the bag once more with a black single colour, the
   additive blend (`additiveBlendFix = 128`: Cs + Cd) and GS fog off. The
   programs add only that light's term, so the frame buffer sums
   base + light 1 + light 2 + ... Depth test is GEQUAL, so the same geometry
   passes on itself.

No VU1 micro code changes (micro memory is nearly full). Extra draws never use
stamps (they would capture the wrong light), but they do use the retained and
baked command caches, which are keyed on content, not on the bag.

Only unlit colour bags take part (the ones the light slot lights): no lit
bags (normals), packed meshes, billboards, env bags, or bags that already
blend additively/subtractively.

## Cost

Each extra light is one more draw of the meshes it reaches, so it costs what
that geometry costs. Lighting test room with 8 extra live lights, setting 2:
FRAME 4.47 -> 4.70 ms (torch on), 3.55 -> 3.57 ms (torch off).
Dense props reached by two lights cost twice; the cap keeps it bounded.
Next steps: per-chunk gating (only the chunks inside a light's reach) and
fading each pass by fog at the bag centre instead of switching fog off.

## Stamped draws get their extra passes too

The stamp pass (docs/dod-submission.md) replays a recorded draw straight from
its stamp, without going through `renderNow`, which is where the extra light
passes are drawn. So a stamped mesh used to lose every light beyond its one
slot. The PC parity check found it: the lighting room's lamp post was lit by
the nearby point lights on PC and stayed dark in PCSX2. `flushDeferredRun`
now draws the extra passes after the stamp pass for exactly the draws it
stamped; draws it handed to `renderNow` (`stampPassGeneral`) already drew
theirs. Lighting room with `extraLightPasses` 2: FRAME 5.04 -> 5.33 ms.
