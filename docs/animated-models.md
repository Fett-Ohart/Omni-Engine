# Animated models

TyraX imports skeletal `.glb` and `.fbx` models, previews their clips and bakes
them into the PS2-native `.tskl` format.

![The Animation Editor: clips with their usage, the preview with its transport and trim timeline, and the clip inspector with Used by.](img/animation-editor.png)

## Authoring

In Blender or another DCC tool:

- keep the rig under 256 bones and rigid mesh nodes;
- apply object scale before export;
- use one armature and triangulated meshes;
- give actions clear, unique names;
- use power-of-two textures;
- export `.glb` when possible because it carries textures with it.

Morph targets and procedural materials are not supported. FBX works, but its
external textures must be available during import.

## Import and place

Import it with the model importer ([model-import.md](model-import.md)) with
**Animated model** ticked, then place it with **Add object > Object > Animated
model...** (or drag it from the [Asset Browser](asset-browser.md)). The
inspector reports vertices, bones, clips and estimated runtime memory before you
build. The same `.glb`/`.fbx` can also be placed as a static **Model**.

![An animated model (the showcase keeper) selected in the scene: its Model field, clips, playback and LOD settings in Properties.](img/animated-model-properties.png)

**An untextured model's colour is its glTF `baseColorFactor`**, and the
viewport reads it the way the game does. That is worth saying because the two
disagreed until 1.47.0: the viewport carried only a mesh and a texture per
part, so a model with no texture at all — `examples/showcase`'s wobbler is teal
by its base colour and nothing else — was drawn in the scene light alone and
came out orange in the editor while the console drew it green.

Animated model properties include:

- start clip, autoplay, loop and speed;
- facing-axis correction;
- animation and mesh LOD overrides;
- the usual transform, draw distance, material and gameplay flags.

The importer writes the model's materials to a sibling `<name>.mtl`, which a
new Animated model entity wears automatically; edit it, or assign another `.mtl`,
to change the materials. Parts are matched by material name.

A **clip-only file** — a downloaded move with no useful mesh — is imported the
same way, but you put its animation on a character you already have rather than
placing it. See [animation-import.md](animation-import.md).

## Foot IK: feet that stop at the floor

Turn on **Foot IK** for an animated Model or a third-person Player when a walk
clip has to follow stairs, curbs or uneven ground. **Auto-detect bones** handles
common Blender, Mixamo and humanoid names; otherwise select the left and right
hip, knee and ankle explicitly. Each leg must be a real descendant chain in
the imported hierarchy. The editor marks an invalid mapping before build and
the game leaves the original animation untouched if a mapping still cannot be
resolved.

The solver runs after normal clip evaluation and before VU0 skinning. It uses
the previous **unadjusted clip** ankle positions for stable vertical probes, supports
terrain, mesh-collision models and collision-box tops, and ignores the object
being solved. A sole must stay inside the contact band at stance-like horizontal
speed for a short confirmation window before it may plant; a fast descending
swing is never turned into a contact merely because it passed within probe
range. A plant releases as soon as the authored foot begins a measured toe-off
or pulls far enough away, then the ground correction fades quickly so the rising
foot belongs to the animation instead of being dragged through a release-height
band. Reading the unadjusted pose is
essential: feeding the already locked result back into the contact detector
would make the foot report that it never moved and stretch the leg behind the
 walking character. The lowest requested foot correction
 also lowers the common pelvis, then an analytic two-bone solve rotates the hip
 and knee. A filtered authored knee pole guides the solve, and approaches full
 authority near straight-leg singularities where a raw cross product can flip
 sides. The authored ankle yaw is preserved while an optional pitch/roll
 tilt follows the supporting surface normal. This is deterministic
procedural IK — there is no model inference or runtime allocation in the loop.

While walking, a foot that is measurably descending **and horizontally slowing
into stance** gets an additional capture range of *Plant distance + 55% of Max
pelvis drop*. This is intended for
split-level motion, such as walking with one foot on a curb and the other on the
road. The extra range is unavailable to a level or rising swing foot, which
keeps the broader snap from stealing the airborne half of the gait. A new
contact fades in with a 0.14-second smoothstep envelope instead of applying a
large correction on its first frame, reducing the visible touchdown kick. A
released contact keeps its old target while its weight smoothsteps to zero over
0.08 seconds; target height and influence therefore cannot jump on the same
frame when a probe crosses a stair edge.

Descending stairs also use a short **down-reach** phase before contact. When a
sole ray proves that a tread is both reachable and lower than the opposite
planted foot, and the authored foot is moving down, the solver gradually
extends only the ankle's vertical target toward that tread. It does not lock
the foot or alter its horizontal path, so a fast swing can finish the step
without hovering while flat-ground toe-off remains free.
The ordinary speed and confirmation gates still decide when the real plant may
begin. This geometry-backed phase works with neural prediction disabled; the
network may improve the upcoming XZ candidate but never invents support.

During the unlocked swing, two short probes look ahead in the character's
travel direction (or the ankle direction for an in-place animation). The
current support normal predicts the continuous uphill rise; only an abrupt
excess above that plane counts as a lip. When either probe finds one, the
solver releases a stale lower-step contact and adds
a filtered vertical clearance to carry the shoe over the riser before normal
contact logic may plant it. This is separate from landing prediction and works
with the neural option disabled.

The same swing also sweeps four approximate shoe corners at two points between
the previous and current sole poses. This closes the gap where a fast toe can
cross a thin stair riser between vertical raycasts. It is deliberately a small
raycast footprint rather than a general convex-physics sweep: every lift still
comes from scene collision, it allocates nothing, and it is cheap enough for
the PS2. A footprint sample contributes clearance only when it finds support
more than 2.5 cm above the current support plane; equal-height flat ground must
never manufacture toe clearance or prevent the next plant.

When neural prediction is enabled, its residual seeds a five-point landing
fan. Each candidate is raycast and scored for center, toe and heel support;
the selected point may be on another tread, unlike the old same-height-only
residual. The target is cached and filtered, guides the airborne ankle by at
most 16 cm, and still needs the normal descending/contact gates before it can
lock. A missing surface simply removes the candidate.

Planted-foot weights also define a tiny support polygon. The runtime shifts the
pelvis by at most 4.5 cm toward its weighted center, leans the pelvis subtree
gently toward the average support normal, and supplies each active leg with a
low-weight pole hint from the authored knee. The engine applies those body
changes first and re-solves both analytic legs afterwards, so balance motion
does not drag locked shoes away from their contacts.

Third-person stair climbing separates the player's collision height from its
presentation height. Collision still moves onto a walkable step immediately,
but the avatar root and camera follow through an 8/s low-pass filter while the
feet solve against the real surfaces. This removes the one-frame whole-body
hop without weakening collision or delaying the player capsule. Airborne
motion follows the physical height directly; the filter resumes on contact so
a landing onto a raised surface cannot reintroduce the same one-frame jump.

Standing at an edge uses a separate **rest contact**. After the whole object has
been stationary for 0.1 seconds, an ankle that is itself nearly still may reach
down through the normal plant band by up to *Plant distance + Max pelvis drop*.
That lets one leg remain on a step while the other finds the lower floor instead
of hovering at the height of the supported foot. Rest contact releases as soon
as the object moves, so it cannot turn a walking swing into a ground magnet. The
common pelvis correction is low-pass filtered independently of the leg weights;
when a probe sits on an edge and alternates between two surface heights, the
feet react without making the whole body chatter by the same amount.

Probe, plant, release and pelvis fields are in project world units. The sole
offset is in the model's own units and follows the object's scale:

- **Sole offset** is the ankle-to-floor gap. Raise it if shoes sink; lower it if
  they hover.
- **Probe up/down** is the vertical search range around the animated sole.
- **Plant distance** is how close the animated sole must be to ground before it
  may lock.
- **Release distance** is how far the animation may pull from a planted foot
  before it unlocks.
- **Max pelvis drop** caps how far the body may crouch to reach the lower foot.
- **Max foot tilt** caps the pitch/roll added to a planted ankle. `0°` keeps the
  authored ankle orientation; the default `35°` follows ordinary slopes while
  refusing extreme triangle normals.
- **Toe clearance** is the extra world-space gap requested above a higher
  surface detected ahead of an airborne shoe. `0` disables swing clearance.

Foot IK is deliberately opt-in. Disabled objects keep pose sharing and the old
animation cost. Enabled objects need their own corrected pose and therefore do
not share a skinned mesh with lockstep instances. Ground placement currently
runs in the generated game; the editor viewport continues to show the authored
clip so the raw animation remains easy to inspect.

The authored checkbox is the master capability, but it can be switched while
the game is running. **Set Foot IK** in the flow graph exposes `enable`,
`disable` and `toggle` exec inputs for any named animated object (or the graph's
owner when its Object field is empty). Scripts can write the same
`RuntimeObject::footIkEnabled` flag. Disabling immediately restores the raw
animation pose and clears planted targets, filters and landing history; a later
enable therefore starts from the current pose and terrain instead of snapping
back to a contact remembered on an old stair. Enabling an object whose authored
Foot IK checkbox is off does nothing.

### Experimental neural landing prediction

**Neural landing prediction (VU0)** is an optional learned layer inside Foot
IK, not a replacement for the stair solver. Its deterministic 16-input,
16-hidden-ReLU, 5-output network consumes the object's planar velocity, current
and previous ankle velocity, sole-to-ground gap, a ground sample 80 ms ahead,
the support normal, two slope-removed ahead-probe residuals, a filtered gap and
vertical velocity, decaying lip memory and swing phase. It predicts a small
horizontal landing residual, contact confidence, extra stair-clearance intent
and early-release intent.

The committed weights are trained by `tools/train-foot-neural.py` (seed 2002)
from domain-randomized synthetic slopes/lips plus the labelled PCSX2 trajectories
in `tools/data/foot-neural-real.csv`. A trace run records both feet frame by
frame; the regression runner looks up the next verified plant within an
18-frame causal window for the landing label and copies the procedural solver's
raycast-proven clearance/release decisions. Already planted frames are omitted
unless they contain an emergency stair release, preventing long static contacts
from drowning the short useful events. The whole training path is deterministic
and dependency-free, and runtime needs neither a model file nor an allocator.

The multiply-accumulate work uses VU0 **macro mode**. It occupies no VU0 micro
memory, so it can coexist with project VU0 kernels and the experimental
raytraced mirror. The setting's **Neural influence** scales the result from 0
to 1; 0 still evaluates the model for telemetry but applies no residual.

The network never creates contact or an obstacle. Its residual centers a small
fan whose candidates, toe and heel are raycast against real collision. The best
supported cached point may guide the swing by at most 16 cm and may lock only
through the ordinary descending/contact gates. Step heights, pelvis correction,
reach limits and the analytic leg solve stay fully procedural. The stair heads
are gated separately: ordinary probes or the swept footprint must
first prove an abrupt lip; learned clearance may then add at most 35% of the
authored **Toe clearance**, and learned release may only loosen a nearly rising
foot which is still stuck to the lower tread. This deliberately prevents a
confident but wrong inference from planting a foot in empty space, lifting it on
a smooth hill or reintroducing a vertical touchdown kick.

## Edit clips

Open **Tools > Animation Editor**. The model is the dropdown in the header,
beside the project's `source -> play fps`. The left column lists the model's
clips - game name, duration, the source name, and who plays it (`walk · 2
players`, or an amber `not used`) - then **Borrowed from other files**. The
preview is the centre: Shaded / Wireframe, **Bones** (the skeleton drawn over
the model - joints as dots, each bone a line to its parent, at the pose on
screen; a model without a skin has nothing to draw), the preview light and
*Reset view* on top (right-drag to orbit, middle-drag to pan, wheel to zoom), and under it the
transport: back to start, play/pause, loop, the time as the game plays it,
a preview speed (0.5x / 1x / 2x) and the **timeline** in source seconds. Its
green handles are the trim: drag them, and the cut parts are hatched; drag
anywhere else to scrub.

Clip edits are non-destructive:

- **Name in game** gives a short runtime name.
- **Time scale** fixes one clip that plays too quickly or slowly.
- **Trim start/end** cuts unwanted frames.
- **In place** removes root translation for locomotion.
- **Loop by default** sets the initial object behaviour.

**Used by** under them lists every object that plays the clip - a Player's
locomotion slots, an object's start clip, *Animation* nodes in the object's own
graph; click one to select it. An empty Idle or Walk slot plays the model's
first clip, and counts as using it (`(first clip)`). A clip nothing plays gets a
warning card and, when the scene has a Player with this model, **Set as Walk on
<player>** (one undoable edit). The footer shows the clip's keys and channels and
**Reset clip** (back to exactly what the file contains).

Project Preferences also has a global animation FPS for exports whose authored
rate was interpreted incorrectly. Fix a single clip with Time scale; use the
project setting only when every clip is wrong by the same factor.

The same window's **Borrowed from other files** section borrows clips out of a *different*
rigged file — a Mixamo download, another export from an animator — and puts them
on this model, matching bones by name and keeping this model's own proportions.
An imported clip then behaves as one of this model's clips everywhere, including
every field above. See [animation-import.md](animation-import.md).

## Third-person players

A third-person Player can use any imported animated model as its avatar. Map
Idle and Walk, then optionally Run, Sprint, Jump, Back and strafe clips. The runtime
chooses locomotion from actual movement speed, matches playback speed and
crossfades automatically. **Run at** is the fraction of the player's full-stick
**run speed** at which the Run clip takes over; sprinting is always above it.
See [player-speeds.md](player-speeds.md).

**Face camera** enables directional locomotion. Camera styles include orbit,
top-down, isometric and fixed angle. Distance, height and shoulder offset tune
the rig; a spring arm keeps it outside collision boxes.

**Use from the body** measures what USE reaches from the avatar instead of from
the camera: anything usable or pickable up to 1.6 units away that the avatar
faces, or that it stands right at. Without it the camera has to be within 4 units
and look at the object, so with a camera further back than that a thing at the
avatar's feet can't be used. It is off unless you turn it on, for each Player, and
counts for player 1. `controls.hpp` may define its own `USE_BODY_DISTANCE` and
`USE_BODY_DOT` (the cosine of how far to the side still counts).

A flow graph or script can temporarily play a one-shot clip such as an attack.
Locomotion resumes when it finishes.

![A third-person Player using an animated GLB avatar, with locomotion clips and camera settings in Properties.](img/third-person-animation.png)

## Performance and memory

Animated models cost CPU every visible frame. Keep characters lean and use:

| Setting | Effect |
|---|---|
| Draw distance | Stops drawing the object beyond a distance |
| Animation LOD | Updates distant poses every second or fourth frame |
| Mesh LOD | Builds and selects roughly 50% and 25% vertex variants |

Start with draw distance, then animation LOD. Enable mesh LOD where the reduced
model is already small on screen. Per-object overrides let a hero stay full
quality while crowds use the project defaults.

Approximate skeletal memory, once per MODEL however many objects use it:

```text
bytes ~= unique vertices * 53 + vertices * 20 + keys * 18 + bones * 72
```

and per OBJECT, only for the LOD levels it actually skins:

```text
bytes ~= vertices of that level * 32
```

"Vertices" are expanded triangle-list vertices (a character's ~4400
triangles are ~13 000 of them); "unique" are the ones the skinner really
computes, about a fifth. The bind data is shared by every instance of a
model and the loader's raw arrays are freed once it is built, so ten copies
of a character cost little more than one plus their skin buffers - and an
object that only ever follows another's pose (same clip, same time) never
allocates even those. Before 1.171.0 all of it was per object (~2.4 MB a
generated character), and twelve bystanders ran a game out of the EE's 32 MB.

**Xbox (TyraX Omni).** The Xbox build skins on its GPU instead of the CPU:
a part using up to 48 bones costs no per-vertex CPU work there, and needs
~48 bytes a vertex once per model for the GPU copy of its bind pose. See
[xbox-target.md](xbox-target.md#skinning-gpu).

**Palette variants.** A model's object can draw its palettized textures
through another palette (*Palette variant* in Properties, when the model has
any): a recoloured copy for 1 KB of VRAM. The Character Generator's *Crowd*
button makes them - see [character-generator.md](character-generator.md#crowds).

## Flow graph

The **Animation** action plays or stops a clip on its linked object (or self).
Play accepts clip, loop, speed and crossfade time. **On Animation Finished**
fires once at the end of a one-shot and on every wrap of a loop.

```text
On Used -> Animation play "open"
On Animation Finished -> Set Object Visible (hide)
```

Clip names are case-sensitive. An empty name uses the first clip.

## Scripts

`inc/scripts/script.hpp` provides:

```cpp
playAnimation(ctx, objectIndex, "attack", false, 1.5F);
playAnimation(ctx, objectIndex, "idle", true, 1.0F, 0.3F); // crossfade
stopAnimation(ctx, objectIndex);

if (animationFinished(ctx, objectIndex)) {
  // ended or wrapped this frame
}
```

These calls are no-ops for objects without animation.

A rig with face bones (the Character Generator's, or any `.glb` naming its
bones `mixamorig:Jaw`, `mixamorig:LeftEye`/`RightEye`,
`mixamorig:LeftEyelid`/`RightEyelid`) also blinks, looks at the player and
talks on its own, on top of the clip; `talk(ctx, objectIndex, seconds)` makes
it talk and `emote(ctx, objectIndex, expression, seconds)` pulls a face (0
neutral, 1 smile, 2 angry, 3 surprised, 4 sad) from a script; the **Talk** and
**Emote** nodes do the same from a graph. See
[character-generator.md](character-generator.md#a-living-face).

A character built with creator options also has a **look**:
`setLook(ctx, objectIndex, slot, value)` picks its colours (slot 0, a palette
variant) or its hair, hat and glasses (slots 1-3; -1 = none), and
`openCharacterCreator(ctx, objectIndex)` - or the **Character Creator** node -
lets the player choose. See
[character-generator.md](character-generator.md#in-game-character-creator).

## Build output

Builds write:

- `res/models/<name>.tskl` — mesh, skeleton, weights and compressed tracks;
- extracted model textures beside it, then quantized like other project images.

Sources are never modified and the output is deterministic.

## Troubleshooting

| Symptom | Fix |
|---|---|
| Import says `unusable` | Re-export; the message names the malformed part |
| Invisible in game | Read `[anim bake]` in Output and check the `.tskl` exists |
| Flat-colour texture | Check extracted PNGs and power-of-two dimensions |
| Clip does not switch | Check the exact, case-sensitive clip name |
| Clip switch pops | Add a 0.2–0.4 s crossfade |
| Walk moves the object away | Enable **In place** on that clip |
| Palette-slot error | Simplify the rig below 256 bones/nodes |
| First assignment pauses | The scene preview now bakes in the background (a box placeholder shows for a moment); the Material Editor's own preview still bakes inline. Several seconds of bake usually means an FBX needs ufbx's slower posing path because it uses parent-scale inheritance or dual-quaternion skinning |

Animated models receive the scene's directional and ambient light. Point-light
bakes and the usable-object highlight rim currently apply only to static meshes.
