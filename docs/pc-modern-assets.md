# Modern assets on the PC target

This guide says what stops a modern, high-poly 3D asset from loading in the
[PC target](pc-target.md) today, where each limit lives in the code, and in
which order to lift them. It is written for an experiment: one big model on a
modern PC, with the PS2 build left exactly as it is.

The second draw path it asks for now exists, on Vulkan: see
[the Vulkan build](pc-target.md#the-vulkan-build). This page stays as the record
of why, and still holds for the OpenGL build.

**Short version.** The graphics card is not the limit. The PC target feeds it
PS2-shaped data: textures of 512 pixels at most, one texture per surface,
light worked out per vertex, no index buffers, and every vertex sent again on
every frame. A half-million-triangle model already draws through the existing
path. What it lacks is the modern *look*, and that needs a second draw path
beside the PS2 one, not a bigger version of it.

Line references are by function name, because the files move. "Measured" means
run for this page; "from the code" means read, not run.

## What was measured

A bumpy sphere, lit and textured, drawn as one `StaPipBag` in the PC build.
The machine had **no graphics card** (Mesa's software renderer on 4 CPU
cores, 640x360), so the frame times are not a forecast for a real PC. The
upload column is CPU copying, and is the useful one.

| Triangles | Corners sent | Vertex upload each frame | Same, buffers kept (step 2) |
|---:|---:|---:|---:|
| 490,000 | 1,470,000 | 13.0 ms | 0.01 ms |
| 1,000,000 | 3,000,000 | 27.1 ms | 0.01 ms |

- One million triangles in a single bag draws correctly. Nothing overflows.
- Uploading them takes longer than a whole 60 FPS frame (16.7 ms) before
  anything is drawn. That is the first wall.
- A 2048x2048 texture stops the game at load: `Tyra supports only 512x512
  textures max!`. With the change in step 1 it loads and draws.
- The skinning loop, copied into a small benchmark: about 7 ms a frame per
  200,000 unique vertices with four bones each, on one core.

## The limits, and where they come from

### Textures

The 512-pixel limit is enforced in **four** places. Lifting one only moves the
problem to the next:

| Where | What it does |
|---|---|
| `src/glbparser.cpp` (image import) | Shrinks an embedded `.glb` texture over 512, always |
| `src/modelimport.hpp`, `Options::maxTexture` | The importer writes 512 at most by default; `--max-texture 0` keeps the size it was given |
| `src/texbake.cpp`, `nearestValidDim` | The build resizes every texture to a power of two, 8..512 |
| `vendor/tyra/engine/.../texture/models/texture.cpp`, constructor | The game stops on anything else |

Also from the code:

- **One texture per material**, the base colour. Normal, metallic, roughness,
  occlusion and emissive maps are not read from a `.glb`.
- **No mipmaps and no anisotropic filtering** (`textureFor` in
  `pc_platform.cpp` uses plain `GL_LINEAR`), so a large texture shimmers at a
  distance. Bigger textures make this *worse* until mipmaps are added.
- Textures may be reduced to 256 or 16 colours by the project's texture
  quality setting. Choose full colour for the test asset.
- `PngLoader` is the only runtime texture loader. It drops 16-bit channels to
  8 and refuses 8-bit greyscale files, which is how roughness and occlusion
  maps are often saved. Convert those to RGB.
- Texture memory is plain RGBA8: a 4096x4096 texture is 64 MB, or 85 MB with
  mipmaps.

### Geometry

- **No index buffers.** `.tmdl`, `.tskl` and `StaPipBag` hold a flat list of
  corners, so a shared vertex is stored and shaded once per triangle using
  it. Triangle strips (`stripped`) help some models; their runs are capped at
  75 vertices for the PS2's VU1.
- **48 bytes a corner** on the card: position, UV and colour or normal are
  each four 32-bit floats. A million triangles is 144 MB.
- **Everything is uploaded on every draw** (`upload` in `pc_platform.cpp`,
  `GL_STREAM_DRAW`), even a model that never changes.
- **`.tmdl` caps:** 2,097,152 corners (about 699,000 triangles) and 256 parts
  a model, checked in `tmdl_loader.cpp`. They are guards against damaged
  files, not hardware limits.
- **Static models pass through `.obj`**, a text file. That is slow to write
  and read at this size, and has no place for tangents or a second UV set.
- **Smooth model normals is off by default**, so the build gives each triangle
  its own flat normal and a sculpted model looks faceted.
- Level of detail is two tiers (about 50% and 25%). Cutting a huge mesh into
  separately culled pieces does not exist on PC: a bag is drawn whole.

### Light and materials

- **Lighting is per vertex** (`kVertex` in `pc_platform.cpp`): three
  directional lights or up to five spot/point lights.
- **An ordinary static model in a generated game arrives already lit.** The
  game works the light into vertex colours on the CPU and sends no normals
  (`bag->lighting` is null). A better shader alone cannot fix that: it needs
  normals. A bag with `lighting` set does carry them.
- Colours are blended as stored, 0..255 with 128 meaning "texture unchanged".
  There is no sRGB conversion, HDR or tone mapping, all of which physically
  based materials rely on.
- `Platform::Pc::postFx` is an empty function on PC, so no bloom or grading.
- Shadows are PS2 shadow volumes and projected pools. A model above 1,200
  triangles casts from a simplified stand-in.

### Characters

- **Skinned on the CPU, on one core.** `SkelInstance::skinParts` uses VU0 on
  PS2 and a plain loop on PC, and the result is uploaded every frame.
- **256 matrix slots** (bones plus rigid mesh nodes), because a bone number is
  one byte in `.tskl`. The importer and the loader both refuse more.
- **Four bones per vertex**, with 8-bit weights. Extra influences
  (`JOINTS_1`) are ignored.
- **No morph targets**, so no blend-shape faces.
- The VU1 skinning in [vu1-skinning.md](vu1-skinning.md) is PS2 only. The Xbox
  target skins on its GPU ([xbox-target.md](xbox-target.md), "Skinning (GPU)")
  and is the pattern to copy.

### `.glb` files

The importer reads a self-contained `.glb`: triangles, one UV set (the one
the base colour names), embedded images. Sparse accessors, texture
transforms and compressed geometry (Draco, meshopt) are not supported. Export
from Blender with compression **off** and textures embedded.

## Get one model on screen first

Do this before changing any code. It shows what the asset loses.

1. **Start with a static model**, 100,000 to 500,000 triangles, one to four
   materials, no skeleton.
2. **Bake it down to base colour.** Until there is a material shader, the
   base-colour texture is all that shows. Baking some occlusion into it helps
   a lot.
3. **Import it:** `tyrax-editor --import-model <project> model.glb
   --max-texture 512`. Read the notes it prints about shrunk or skipped
   textures.
4. **Set the project up:** turn on *Smooth model normals*, set *Model trim*
   to 0 (it exists to remove triangles), set mesh LOD distance to 0, and pick
   full-colour textures.
5. **Build for PS2 once** so `bin/` is baked, then build and run for PC
   ([pc-target.md](pc-target.md), "A game made with the editor"). The game
   will not run on a PS2 at this size, and need not.
6. **Look at the draws:** `TYRA_PC_BAGDUMP=300` lists every bag in frame 300
   with its corner count, texture and lights. `TYRA_PC_SCREENSHOT=a.png@300`
   saves the picture to compare against later.

If the editor's pipeline gets in the way, skip it. A small `Game` like
`vendor/tyra/pc/samples/hello` can fill a `StaPipBag` straight from memory and
call `pipeline.core.render(&bag)`; that is how the table above was made. It is
the quickest place to try the steps below.

## Raising the ceiling, in order

Each step is useful alone. Steps 1 and 2 were tried on a scratch copy of the
engine; the rest are proposals.

### 1. Bigger textures (small)

In the `Texture` constructor, keep the PS2 asserts and add a PC branch:

```cpp
#if defined(TYRA_PC) && !defined(TYRA_XBOX)
  TYRA_ASSERT(t_data->width > 0 && t_data->width <= 8192 &&
                  t_data->height > 0 && t_data->height <= 8192,
              "Texture sides must be 1..8192 on PC!");
#else
  // ... the existing asserts, unchanged
#endif
```

`!defined(TYRA_XBOX)` matters: the Xbox build also defines `TYRA_PC`.

In `textureFor`, call `glGenerateMipmap` after the upload and use
`GL_LINEAR_MIPMAP_LINEAR` for minifying (add both to `pc_gl.hpp`). Leave a
texture marked for pixel filtering alone.

Do not raise the limits in `texbake.cpp`: they also shape the PS2 disc. Copy
what the Xbox target does instead. It ships an `x.hd.png` twin beside `x.png`
and loads that at draw time, so the PS2 files never change. A `pc-res/` folder
with the same rule would suit PC, and `x.nrm.png` normal-map twins already
have a convention there too.

### 2. Keep the vertices on the card (small, biggest win)

The engine already says when data changes. Each stream has a
`contentVersion` pointer ([bag-content-version.md](bag-content-version.md)):
on the bag for positions, and on its colour, texture and lighting bags for
theirs. Generated games fill them in. So in `pc_platform.cpp`, give each
stamped stream its own buffer:

```cpp
struct Retained { GLuint vbo = 0; u32 stamp = 0, count = 0; int lastFrame = 0; };
std::unordered_map<const void*, Retained> retained;

void upload(GLuint index, const void* data, u32 count, const u32* stamp) {
  const auto bytes = static_cast<GLsizeiptr>(count) * 16;
  if (stamp == nullptr) {  // may change at any time: send it, as today
    glBindBuffer(GL_ARRAY_BUFFER, vbo[index]);
    glBufferData(GL_ARRAY_BUFFER, bytes, data, GL_STREAM_DRAW);
  } else {
    Retained& r = retained[data];
    if (r.vbo == 0) glGenBuffers(1, &r.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, r.vbo);
    if (r.count != count || r.stamp != *stamp) {
      glBufferData(GL_ARRAY_BUFFER, bytes, data, GL_STATIC_DRAW);
      r.count = count;
      r.stamp = *stamp;
    }
    r.lastFrame = frameNo;
  }
  glVertexAttribPointer(index, 4, GL_FLOAT, 0, 16, nullptr);
  glEnableVertexAttribArray(index);
}
```

This drew the same picture, byte for byte, as the current code. Before it is
merged for real it also needs, untested here:

- a sweep in `endFrame` deleting buffers unused for a few seconds, or freed
  models leak video memory;
- a check on a generated game with streaming and animated characters. A
  stream with no stamp must keep the old behaviour, and a stamp must never
  repeat for a reused address.

### 3. A separate path for modern meshes (the real jump)

Leave `drawStaticBag` as the PS2 look and add a second hook in
`platform/pc.hpp`, for example `Platform::Pc::drawModernMesh(core, mesh,
model)`, with its own file under `vendor/tyra/pc/src/`:

- **Data:** an indexed mesh with position, normal, tangent and UV packed to
  about 32 bytes, 32-bit indices, uploaded once.
- **Loading:** read the `.glb` directly at run time with a small library such
  as cgltf, instead of going through `.obj` and `.tmdl`. That gives tangents,
  all the material maps and full-size textures, and touches no PS2 format.
  Check the library's licence and add it to `THIRD-PARTY-LICENSES.md`.
- **Shading:** a metallic-roughness pixel shader with normal maps, base colour
  and emissive textures as `GL_SRGB8_ALPHA8`, and the other maps linear.
- **Output:** render the scene to an `GL_RGBA16F` target, then tone map to the
  window. Tone map only the modern meshes if the PS2 look must stay as it is.

Things that will bite:

- **Projection.** Tyra's matrix is not OpenGL's. Copy the `gl_Position` line
  from `kVertex` and the `uScale` maths from `drawStaticBag` exactly, or the
  model will be upside down, mis-scaled or behind everything.
- **Draw order.** The engine records draws and submits them later. Call
  `Vif1Queue::beforeForeignWork()` before drawing, as `drawSprite` does.
- **GL state.** Set everything you depend on. `drawStaticBag` leaves blend,
  depth and stencil as its last bag wanted them.
- **Shadows.** The mask is stencil bit 7. Test it as `applyMaskState` does to
  receive the existing shadows. Casting needs a shadow map, which PC lacks.
- **Culling.** Test the model's box against the frustum yourself. Nothing else
  will.

### 4. Skinning on the card

Follow the Xbox target: `skinParts` hands a part to the platform, which keeps
the bind pose on the card and sends only the joint matrices. OpenGL 3.3
guarantees 16 KB for a uniform block, which is 341 joints at three rows each,
so all 256 slots fit. A model from step 3 can use 16-bit joint numbers and
eight influences, free of `.tskl`.

### 5. Beyond a few million triangles

- **Detail levels and pieces.** meshoptimizer is already used by the editor
  for simplifying. It can also cut a mesh into small clusters to cull.
- **Compressed textures.** BC7 takes a quarter of the memory of RGBA8. It
  needs OpenGL 4.2 or `GL_ARB_texture_compression_bptc`.
- **OpenGL 4.x.** Compute shaders need 4.3 and `glMultiDrawElementsIndirect`
  needs 4.3 too. Ask for a newer context and fall back to 3.3, because macOS
  stops at 4.1. Everything in steps 1 to 4 works on 3.3.

## Rough targets for a modern PC

These are estimates to plan by, not measurements.

| Stage | A sensible test asset |
|---|---|
| Today, no changes | One static model, 100,000-300,000 triangles, 512 textures |
| After steps 1 and 2 | 1-2 million static triangles, 2K-4K colour textures |
| After step 3 | The same, with normal maps and real materials: the first one that *looks* modern |
| After step 4 | A 100,000-triangle character with a full face and hand rig |

## Keep the PS2 build untouched

- Put PC code in `vendor/tyra/pc`, or behind `TYRA_PC` in the engine. Remember
  the Xbox build defines `TYRA_PC` as well.
- Keep new vertex or texture formats out of `.tmdl` and `.tskl`. The PS2
  loaders read those files.
- Before merging, build the engine for PS2 before and after and compare the
  disassembly ([pc-target.md](pc-target.md), "Design rules").
- Run `tools/pc-parity.sh` on `examples/lighting`. The ordinary PC picture
  should still match the PS2 one. Mipmaps will move the numbers slightly, so
  compare before and after.
