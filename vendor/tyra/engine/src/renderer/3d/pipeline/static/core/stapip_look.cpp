/*
# TyraX - a project's own VU1 programs where there is no VU1 (docs/vu-authoring.md,
# "On other systems"). The parts of a program are run over all corners of a mesh
# before the graphics card draws it as any other: on a PS3 by its SPUs, elsewhere
# where the game stands.
# Licensed under Apache License 2.0
*/

#include "renderer/3d/pipeline/static/core/stapip_look.hpp"

#if defined(TYRA_PC)

#include <cmath>

#include "renderer/3d/pipeline/static/core/stapip_qbuffer_renderer.hpp"
#include "renderer/core/renderer_core.hpp"

namespace Tyra {

namespace {

using Vu0::Look;
using Vu0::Reg;

/** Room for one mesh, kept for the next. */
struct Room {
  std::vector<Reg> in, out;  // four for each corner (Vu0::kCorners)
  std::vector<Vec4> places, coordinates;
  std::vector<Color> colours;
  StaPipColorBag colour;
};
Room& room() {
  static Room r;
  return r;
}

Reg reg(const float* f, float w) { return Reg{f[0], f[1], f[2], w}; }

StaPipProgramName programOf(const StaPipBag& bag) {
  const bool textured = bag.texture && bag.texture->coordinates && bag.texture->texture;
  if (textured && bag.texture->coordinatesAreNormals) return StaPipCullTextureEnv;
  if (bag.lighting && bag.lighting->normals && bag.lighting->dirLights) return textured ? StaPipCullTextureDirLights : StaPipCullDirLights;
  return textured ? StaPipCullTextureColor : StaPipCullColor;
}

/** What the lights make of a corner (kVertex in pc/src/pc_platform.cpp). */
Reg shade(const M4x4& model, const Reg& n, const PipelineDirLightsBag& lights, const Vec4* dirs, const Vec4* cols) {
  float turned[3], much[3], c[3];
  for (int k = 0; k < 3; k++) turned[k] = model.data[k] * n[0] + model.data[4 + k] * n[1] + model.data[8 + k] * n[2];
  for (int l = 0; l < 3; l++) {
    much[l] = dirs[0].xyzw[l] * turned[0] + dirs[1].xyzw[l] * turned[1] + dirs[2].xyzw[l] * turned[2];
    much[l] = std::fmin(std::fmax(much[l], lights.signedSH ? -1.0F : 0.0F), 1.0F);
  }
  for (int k = 0; k < 3; k++) c[k] = cols[3].xyzw[k] + cols[0].xyzw[k] * much[0] + cols[1].xyzw[k] * much[1] + cols[2].xyzw[k] * much[2];
  return Reg{c[0], c[1], c[2], 128.0F};
}

}  // namespace

StaPipLook::StaPipLook(RendererCore* t_core, StaPipQBufferRenderer& t_renderer, StaPipBag* t_bag)
    : core(t_core), renderer(t_renderer), bag(t_bag), color(bag->color), lighting(bag->lighting), texture(bag->texture), vertices(bag->vertices) {
  if (!renderer.hasProgramOverrides() || bag->billboard || !bag->vertices || !bag->info || !bag->info->model) return;
  const StaPipProgramName name = programOf(*bag);
  if (!renderer.programs().hasOverride(name)) return;
  const Look* const look = renderer.programs().getProgram(name)->elsewhere();
  if (!look) return;

  Room& r = room();
  const u32 n = bag->count;
  const bool lit = name == StaPipCullDirLights || name == StaPipCullTextureDirLights;
  // Its colour is asked for: the lights have to be in it already.
  const bool shades = lit && look->at[Look::Colour].body;
  if (r.in.size() < n * 4) r.in.resize(n * 4), r.out.resize(n * 4);
  const Color* const many = bag->color ? bag->color->many : nullptr;
  const Color grey(128.0F, 128.0F, 128.0F, 128.0F);
  const Color& single = bag->color && bag->color->single ? *bag->color->single : grey;
  if (texture) coordinates = texture->coordinates;
  PipelineDirLightsBag* const lights = lit ? lighting->dirLights : nullptr;
  const Vec4* const dirs = lit ? lights->getLightDirections() : nullptr;
  const Vec4* const cols = lit ? lights->getLightColors() : nullptr;
  for (u32 k = 0; k < n; k++) {
    Reg* c = &r.in[k * 4];
    const Color& tint = many ? many[k] : single;
    c[0] = reg(vertices[k].xyzw, 1.0F);
    c[2] = coordinates ? reg(coordinates[k].xyzw, coordinates[k].w) : Vu0::all(0);
    c[3] = lit ? reg(lighting->normals[k].xyzw, 0.0F) : Vu0::all(0);
    c[1] = shades ? shade(*bag->info->model, c[3], *lights, dirs, cols) : Reg{tint.r, tint.g, tint.b, tint.a};
  }
  if (look->at[Look::Object].body) run(look->at[Look::Object]);
  if (look->at[Look::Clip].body) move(false, look->at[Look::Clip]);
  if (look->at[Look::Ndc].body) move(true, look->at[Look::Ndc]);
  if (look->at[Look::Texture].body) run(look->at[Look::Texture]);
  if (look->at[Look::Colour].body) run(look->at[Look::Colour]);

  // Now the bag shows these corners.
  changed = true;
  r.places.resize(n), r.colours.resize(n);
  for (u32 k = 0; k < n; k++) {
    const Reg &p = r.in[k * 4], &c = r.in[k * 4 + 1];
    r.places[k].set(p[0], p[1], p[2], vertices[k].w);
    r.colours[k] = Color(c[0], c[1], c[2], c[3]);
  }
  bag->vertices = r.places.data();
  if (coordinates && look->at[Look::Texture].body) {
    r.coordinates.resize(n);
    for (u32 k = 0; k < n; k++) r.coordinates[k].set(r.in[k * 4 + 2][0], r.in[k * 4 + 2][1], r.in[k * 4 + 2][2], coordinates[k].w);
    texture->coordinates = r.coordinates.data();
  }
  if (lit && !shades) return;
  r.colour.many = r.colours.data(), r.colour.single = nullptr;
  bag->color = &r.colour, bag->lighting = nullptr;
}

StaPipLook::~StaPipLook() {
  if (!changed) return;
  bag->vertices = vertices, bag->color = color, bag->lighting = lighting;
  if (texture) texture->coordinates = coordinates;
}

/** The corners go through one part of the program. */
void StaPipLook::run(const Look::Part& part) {
  Room& r = room();
  const int n = static_cast<int>(bag->count);
  Vu0::run(part.name, part.body, Vu0::kCorners, renderer.vuParameters(), renderer.vuClock(), r.in.data(), r.out.data(), n);
  for (int k = 0; k < n; k++)
    for (int f = 0; f < 3; f++) r.in[static_cast<size_t>(k * 4 + f)] = r.out[static_cast<size_t>(k * 4 + f)];
}

/** The same for a part that works on the picture's places, before or after the
 * perspective. The graphics card gets corners in the mesh's own space, so what
 * the part moved a corner by is taken back there. */
void StaPipLook::move(bool perspective, const Look::Part& part) {
  Room& r = room();
  const u32 n = bag->count;
  M4x4 all = core->renderer3D.getViewProj() * *bag->info->model;
  const float* m = all.data;  // column by column
  const float c0[3] = {m[5] * m[10] - m[6] * m[9], m[6] * m[8] - m[4] * m[10], m[4] * m[9] - m[5] * m[8]};
  const float det = m[0] * c0[0] + m[1] * c0[1] + m[2] * c0[2];
  if (std::fabs(det) < 1e-20F) return;
  const float back[9] = {c0[0] / det, c0[1] / det, c0[2] / det,
                         (m[2] * m[9] - m[1] * m[10]) / det, (m[0] * m[10] - m[2] * m[8]) / det, (m[1] * m[8] - m[0] * m[9]) / det,
                         (m[1] * m[6] - m[2] * m[5]) / det, (m[2] * m[4] - m[0] * m[6]) / det, (m[0] * m[5] - m[1] * m[4]) / det};
  static std::vector<Reg> own, clip;
  own.resize(n), clip.resize(n);
  for (u32 k = 0; k < n; k++) {
    Reg& p = r.in[k * 4];
    own[k] = p;
    Reg c = {};
    for (int f = 0; f < 4; f++) c[f] = m[f] * p[0] + m[4 + f] * p[1] + m[8 + f] * p[2] + m[12 + f];
    if (perspective && c[3] > 0) c = Reg{c[0] / c[3], c[1] / c[3], c[2] / c[3], c[3]};
    clip[k] = p = c;
  }
  run(part);
  for (u32 k = 0; k < n; k++) {
    Reg& p = r.in[k * 4];
    const float w = clip[k][3], times = perspective ? w : 1.0F;
    Reg to = own[k];
    if (w > 0)  // behind the eye there is no place in the picture
      for (int f = 0; f < 3; f++) {
        for (int g = 0; g < 3; g++) to[f] += back[f * 3 + g] * (p[g] - clip[k][g]) * times;
      }
    p = to;
  }
}

}  // namespace Tyra

#endif
