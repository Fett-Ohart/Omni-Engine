// Licensed under Apache License 2.0
#include "model.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

// What omni_cgltf.h includes, so that only its own names land in a namespace:
// a game may have a cgltf of its own.
#include <assert.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define CGLTF_IMPLEMENTATION
namespace omni_gltf {
#include "omni_cgltf.h"  // made by CMake from vendor/cgltf
}
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

using namespace omni_gltf;

namespace omni::plugins {

namespace {

constexpr int kWide = 4096;                 // of a picture
constexpr size_t kCorners = 3000000;        // of a model
constexpr size_t kSamples = 48000 * 60 * 2;  // of a sound

}  // namespace

// ---------------------------------------------------------------- pictures

std::shared_ptr<const Picture> Picture::read(const std::string& bytes, std::string& why) {
  const auto* from = reinterpret_cast<const stbi_uc*>(bytes.data());
  const int size = static_cast<int>(std::min<size_t>(bytes.size(), INT_MAX));
  int w = 0, h = 0, n = 0;
  if (!stbi_info_from_memory(from, size, &w, &h, &n)) return why = "it is not a PNG or JPG picture", nullptr;
  if (w > kWide || h > kWide) return why = "the picture is larger than " + std::to_string(kWide) + " x " + std::to_string(kWide), nullptr;
  stbi_uc* dots = stbi_load_from_memory(from, size, &w, &h, &n, 4);
  if (!dots) return why = "the picture is damaged", nullptr;
  auto out = std::make_shared<Picture>();
  out->w = w, out->h = h;
  out->rgba.assign(dots, dots + static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
  stbi_image_free(dots);
  return out;
}

// ------------------------------------------------------------------ sounds

std::shared_ptr<const Sound> Sound::read(const std::string& b, std::string& why) {
  const auto u = [&](size_t at, int n) {
    uint32_t v = 0;
    for (int k = 0; k < n; k++) v |= static_cast<uint32_t>(static_cast<unsigned char>(b[at + static_cast<size_t>(k)])) << (8 * k);
    return v;
  };
  if (b.size() < 12 || b.compare(0, 4, "RIFF") != 0 || b.compare(8, 4, "WAVE") != 0) return why = "it is not a WAV sound", nullptr;
  uint32_t channels = 0, bits = 0, kind = 0;
  auto out = std::make_shared<Sound>();
  for (size_t at = 12; at + 8 <= b.size();) {
    const size_t size = u(at + 4, 4), from = at + 8, to = std::min(b.size(), from + size);
    if (b.compare(at, 4, "fmt ") == 0 && to - from >= 16) {
      kind = u(from, 2), channels = u(from + 2, 2), out->rate = static_cast<int>(u(from + 4, 4)), bits = u(from + 14, 2);
      if (kind == 0xfffe && to - from >= 26) kind = u(from + 24, 2);
    } else if (b.compare(at, 4, "data") == 0) {
      if (kind != 1 || (bits != 8 && bits != 16) || channels < 1 || channels > 8 || out->rate < 4000 || out->rate > 192000)
        return why = "save it as a plain WAV, 16 bit", nullptr;
      const size_t step = channels * bits / 8;
      if ((to - from) / step > kSamples) return why = "it is longer than a sound effect may be; play it as music", nullptr;
      for (size_t i = from; i + step <= to; i += step) {
        int sum = 0;
        for (uint32_t c = 0; c < channels; c++) sum += bits == 16 ? static_cast<int16_t>(u(i + c * 2, 2)) : (static_cast<int>(u(i + c, 1)) - 128) * 256;
        out->pcm.push_back(static_cast<int16_t>(sum / static_cast<int>(channels)));
      }
      if (out->pcm.empty()) break;
      return out;
    }
    at = from + size + (size & 1);
  }
  return why = "there is no sound in it", nullptr;
}

bool Sound::streams(const std::string& b) {
  const auto u = [&](size_t at, int n) {
    uint32_t v = 0;
    for (int k = 0; k < n; k++) v |= static_cast<uint32_t>(static_cast<unsigned char>(b[at + static_cast<size_t>(k)])) << (8 * k);
    return v;
  };
  if (b.size() < 12 || b.compare(0, 4, "RIFF") != 0 || b.compare(8, 4, "WAVE") != 0) return false;
  bool fits = false;
  for (size_t at = 12; at + 8 <= b.size();) {
    if (b.compare(at, 4, "data") == 0) return fits;
    if (b.compare(at, 4, "fmt ") == 0 && at + 24 <= b.size()) {
      const uint32_t rate = u(at + 12, 4), channels = u(at + 10, 2), bits = u(at + 22, 2);
      fits = u(at + 8, 2) == 1 && (channels == 1 || channels == 2) && (bits == 8 || bits == 16) && rate >= 8000 && rate <= 48000;
    }
    const size_t size = u(at + 4, 4);
    at += 8 + size + (size & 1);
  }
  return false;
}

std::vector<uint8_t> Sound::packed() const {
  static const int kFilter[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};
  std::vector<uint8_t> out(16, 0);
  const auto word = [&](size_t at, uint32_t v) {
    for (size_t k = 0; k < 4; k++) out[at + k] = static_cast<uint8_t>(v >> (8 * k));
  };
  std::memcpy(out.data(), "APCM", 4);
  word(4, 1 << 8);  // one channel, played once
  word(8, static_cast<uint32_t>(static_cast<int64_t>(rate) * 4096 / 48000));
  int h1 = 0, h2 = 0;
  for (size_t at = 0; at < pcm.size(); at += 28) {
    // Every filter and step is tried; the one that ends up closest is kept.
    double best = 1e300;
    uint8_t kept[16] = {};
    int keep1 = 0, keep2 = 0;
    for (int f = 0; f < 5; f++)
      for (int shift = 0; shift <= 12; shift++) {
        uint8_t block[16] = {static_cast<uint8_t>(f << 4 | shift), 0};
        int a = h1, b = h2;
        double off = 0;
        for (size_t i = 0; i < 28 && off < best; i++) {
          const int want = at + i < pcm.size() ? pcm[at + i] : 0;
          const int guess = (a * kFilter[f][0] + b * kFilter[f][1] + 32) / 64;
          const int unit = 1 << (12 - shift);
          const int nib = std::clamp(static_cast<int>(std::lround(static_cast<double>(want - guess) / unit)), -8, 7);
          const int got = std::clamp(nib * unit + guess, -32768, 32767);
          block[2 + i / 2] = static_cast<uint8_t>(block[2 + i / 2] | (nib & 15) << (i & 1 ? 4 : 0));
          off += static_cast<double>(want - got) * (want - got);
          b = a, a = got;
        }
        if (off < best) best = off, std::memcpy(kept, block, 16), keep1 = a, keep2 = b;
      }
    h1 = keep1, h2 = keep2;
    if (at + 28 >= pcm.size()) kept[1] = 1;  // the last
    out.insert(out.end(), kept, kept + 16);
  }
  return out;
}

// ------------------------------------------------------------------ models

namespace {

struct Stand {  // of a node
  std::array<float, 3> at{}, size{1, 1, 1};
  std::array<float, 4> turn{0, 0, 0, 1};
};

std::array<float, 4> between(std::array<float, 4> a, const std::array<float, 4>& b, float t) {
  float dot = 0, len = 0;
  for (size_t k = 0; k < 4; k++) dot += a[k] * b[k];
  // The short way round; close enough to slerp at this many pictures a second.
  for (size_t k = 0; k < 4; k++) a[k] = a[k] * (1 - t) + (dot < 0 ? -b[k] : b[k]) * t, len += a[k] * a[k];
  len = std::sqrt(len);
  for (float& v : a) v = len > 1e-6F ? v / len : 0;
  if (len <= 1e-6F) a[3] = 1;
  return a;
}

using Matrix = std::array<float, 16>;  // columns
Matrix times(const Matrix& a, const Matrix& b) {
  Matrix m{};
  for (size_t c = 0; c < 4; c++)
    for (size_t r = 0; r < 4; r++)
      for (size_t k = 0; k < 4; k++) m[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k];
  return m;
}
void place(const Matrix& m, const float* v, float w, float* out) {
  for (size_t r = 0; r < 3; r++) out[r] = m[r] * v[0] + m[4 + r] * v[1] + m[8 + r] * v[2] + m[12 + r] * w;
}

struct Freed {
  void operator()(cgltf_data* d) const { cgltf_free(d); }
};

}  // namespace

struct Model::Inside {
  struct Node {
    int parent = -1;
    Stand rest;
    bool fixed = false;  // given as a matrix, which nothing moves
    Matrix matrix{};
  };
  struct Track {
    int node = 0;
    int what = 0;  // 0 place, 1 turn, 2 size
    bool steps = false;
    std::vector<float> times, values;  // 3 or 4 a time
  };
  struct Clip {
    std::vector<Track> tracks;
    double length = 0;
  };
  struct Skin {
    std::vector<int> joints;
    std::vector<Matrix> back;
  };
  struct Raw {  // of a part
    int node = 0, skin = -1;
    std::vector<float> at, normal, weight;
    std::vector<uint16_t> joint;
  };
  std::vector<Node> nodes;
  std::vector<int> order;  // parents first
  std::vector<Clip> clips;
  std::vector<Skin> skins;
  std::vector<Raw> raws;

  std::vector<Stand> stand(const Moment& m) const {
    std::vector<Stand> out;
    for (const Node& n : nodes) out.push_back(n.rest);
    if (m.clip < 0 || m.clip >= static_cast<int>(clips.size())) return out;
    for (const Track& t : clips[static_cast<size_t>(m.clip)].tracks) {
      const size_t wide = t.what == 1 ? 4 : 3, n = t.times.size();
      const float time = static_cast<float>(m.time);
      const size_t next = static_cast<size_t>(std::upper_bound(t.times.begin(), t.times.end(), time) - t.times.begin());
      const size_t a = next ? next - 1 : 0, b = std::min(next, n - 1);
      const float gap = t.times[b] - t.times[a], f = a == b || t.steps || gap <= 0 ? 0 : (time - t.times[a]) / gap;
      const float *va = &t.values[a * wide], *vb = &t.values[b * wide];
      Stand& s = out[static_cast<size_t>(t.node)];
      if (t.what == 1) s.turn = between({va[0], va[1], va[2], va[3]}, {vb[0], vb[1], vb[2], vb[3]}, f);
      else
        for (size_t k = 0; k < 3; k++) (t.what == 0 ? s.at : s.size)[k] = va[k] * (1 - f) + vb[k] * f;
    }
    return out;
  }

  std::vector<Matrix> matrices(const std::vector<Stand>& all) const {
    std::vector<Matrix> out(nodes.size());
    for (const int i : order) {
      const auto k = static_cast<size_t>(i);
      Matrix m = nodes[k].matrix;
      if (!nodes[k].fixed) {
        const auto [x, y, z, w] = all[k].turn;
        const auto& s = all[k].size;
        const auto& p = all[k].at;
        m = {(1 - 2 * (y * y + z * z)) * s[0], 2 * (x * y + z * w) * s[0], 2 * (x * z - y * w) * s[0], 0,
             2 * (x * y - z * w) * s[1], (1 - 2 * (x * x + z * z)) * s[1], 2 * (y * z + x * w) * s[1], 0,
             2 * (x * z + y * w) * s[2], 2 * (y * z - x * w) * s[2], (1 - 2 * (x * x + y * y)) * s[2], 0,
             p[0], p[1], p[2], 1};
      }
      out[k] = nodes[k].parent >= 0 ? times(out[static_cast<size_t>(nodes[k].parent)], m) : m;
    }
    return out;
  }
};

Model::Model() : in_(new Inside) {}
Model::~Model() = default;

int Model::clip(const std::string& name) const {
  const auto c = std::find(clips.begin(), clips.end(), name);
  return c == clips.end() ? -1 : static_cast<int>(c - clips.begin());
}

double Model::length(int clip) const { return clip < 0 || clip >= static_cast<int>(clips.size()) ? 0 : in_->clips[static_cast<size_t>(clip)].length; }

void Model::pose(const Moment& was, const Moment& is, double mix, std::vector<Shape>& out) const {
  std::vector<Stand> now = in_->stand(is);
  if (mix < 1) {
    const std::vector<Stand> before = in_->stand(was);
    const float t = static_cast<float>(std::max(mix, 0.0));
    for (size_t k = 0; k < now.size(); k++) {
      for (size_t c = 0; c < 3; c++) {
        now[k].at[c] = before[k].at[c] * (1 - t) + now[k].at[c] * t;
        now[k].size[c] = before[k].size[c] * (1 - t) + now[k].size[c] * t;
      }
      now[k].turn = between(before[k].turn, now[k].turn, t);
    }
  }
  const std::vector<Matrix> world = in_->matrices(now);
  std::vector<std::vector<Matrix>> bones;
  for (const auto& s : in_->skins) {
    bones.emplace_back();
    for (size_t j = 0; j < s.joints.size(); j++) bones.back().push_back(times(world[static_cast<size_t>(s.joints[j])], s.back[j]));
  }
  out.resize(parts.size());
  for (size_t p = 0; p < parts.size(); p++) {
    const Inside::Raw& r = in_->raws[p];
    Shape& to = out[p];
    to.at.resize(r.at.size()), to.normal.resize(r.normal.size());
    for (size_t i = 0; i < r.at.size(); i += 3) {
      float normal[3];
      if (r.skin < 0) {
        place(world[static_cast<size_t>(r.node)], &r.at[i], 1, &to.at[i]);
        place(world[static_cast<size_t>(r.node)], &r.normal[i], 0, normal);
      } else {
        Matrix m{};
        const auto& b = bones[static_cast<size_t>(r.skin)];
        for (size_t k = 0; k < 4; k++)
          if (const float w = r.weight[i / 3 * 4 + k]; w > 0)
            for (size_t c = 0; c < 16; c++) m[c] += b[r.joint[i / 3 * 4 + k]][c] * w;
        place(m, &r.at[i], 1, &to.at[i]);
        place(m, &r.normal[i], 0, normal);
      }
      const float len = std::hypot(normal[0], normal[1], normal[2]);
      for (size_t c = 0; c < 3; c++) to.normal[i + c] = len > 1e-9F ? normal[c] / len : (c == 1 ? 1.0F : 0.0F);
    }
  }
}

std::shared_ptr<const Model> Model::read(const std::string& bytes, std::string& why) {
  cgltf_options how{};
  how.type = cgltf_file_type_glb;
  cgltf_data* raw = nullptr;
  if (cgltf_parse(&how, bytes.data(), bytes.size(), &raw) != cgltf_result_success) return why = "it is not a .glb model", nullptr;
  const std::unique_ptr<cgltf_data, Freed> d(raw);
  // No path: a .glb holds everything itself, and other files are not ours to open.
  if (cgltf_load_buffers(&how, raw, nullptr) != cgltf_result_success || cgltf_validate(raw) != cgltf_result_success)
    return why = "the model is damaged, or needs other files: export it as one .glb", nullptr;
  for (cgltf_size k = 0; k < d->extensions_required_count; k++)
    if (const std::string e = d->extensions_required[k]; e != "KHR_materials_unlit" && e != "KHR_mesh_quantization")
      return why = "the model is packed in a way that isn't read here (" + e + "): export it without compression", nullptr;

  std::shared_ptr<Model> out(new Model);
  Inside& in = *out->in_;
  const auto index = [&](const cgltf_node* n) { return static_cast<int>(n - d->nodes); };

  for (cgltf_size k = 0; k < d->nodes_count; k++) {
    const cgltf_node& n = d->nodes[k];
    Inside::Node node;
    node.parent = n.parent ? index(n.parent) : -1;
    if (n.has_translation) std::copy_n(n.translation, 3, node.rest.at.begin());
    if (n.has_rotation) std::copy_n(n.rotation, 4, node.rest.turn.begin());
    if (n.has_scale) std::copy_n(n.scale, 3, node.rest.size.begin());
    if ((node.fixed = n.has_matrix)) std::copy_n(n.matrix, 16, node.matrix.begin());
    in.nodes.push_back(node);
  }
  // Parents first. One that never gets its turn hangs in a ring.
  std::vector<bool> done(in.nodes.size());
  for (bool more = true; more;) {
    more = false;
    for (size_t k = 0; k < in.nodes.size(); k++)
      if (const int p = in.nodes[k].parent; !done[k] && (p < 0 || done[static_cast<size_t>(p)])) in.order.push_back(static_cast<int>(k)), done[k] = more = true;
  }
  if (in.order.size() != in.nodes.size()) return why = "the model is damaged", nullptr;

  for (cgltf_size k = 0; k < d->skins_count; k++) {
    const cgltf_skin& s = d->skins[k];
    Inside::Skin skin;
    for (cgltf_size j = 0; j < s.joints_count; j++) {
      skin.joints.push_back(index(s.joints[j]));
      Matrix m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
      if (s.inverse_bind_matrices) cgltf_accessor_read_float(s.inverse_bind_matrices, j, m.data(), 16);
      skin.back.push_back(m);
    }
    in.skins.push_back(std::move(skin));
  }

  for (cgltf_size k = 0; k < d->images_count; k++) {
    const cgltf_buffer_view* v = d->images[k].buffer_view;
    std::string no;
    out->pictures.push_back(v ? Picture::read(std::string(reinterpret_cast<const char*>(cgltf_buffer_view_data(v)), v->size), no) : nullptr);
  }

  size_t corners = 0;
  for (cgltf_size k = 0; k < d->nodes_count; k++) {
    const cgltf_node& n = d->nodes[k];
    for (cgltf_size p = 0; n.mesh && p < n.mesh->primitives_count; p++) {
      const cgltf_primitive& prim = n.mesh->primitives[p];
      if (prim.type != cgltf_primitive_type_triangles) continue;
      const cgltf_accessor *at = nullptr, *normal = nullptr, *uv = nullptr, *joint = nullptr, *weight = nullptr;
      const cgltf_material* m = prim.material;
      const cgltf_texture_view* skin = m && m->has_pbr_metallic_roughness ? &m->pbr_metallic_roughness.base_color_texture : nullptr;
      for (cgltf_size a = 0; a < prim.attributes_count; a++) {
        const cgltf_attribute& t = prim.attributes[a];
        if (t.type == cgltf_attribute_type_position) at = t.data;
        else if (t.type == cgltf_attribute_type_normal) normal = t.data;
        else if (t.type == cgltf_attribute_type_texcoord && t.index == (skin ? skin->texcoord : 0)) uv = t.data;
        else if (t.type == cgltf_attribute_type_joints && t.index == 0) joint = t.data;
        else if (t.type == cgltf_attribute_type_weights && t.index == 0) weight = t.data;
      }
      if (!at) continue;
      Part part;
      Inside::Raw r;
      r.node = static_cast<int>(k);
      if (n.skin && joint && weight) r.skin = static_cast<int>(n.skin - d->skins);
      if (m && m->has_pbr_metallic_roughness) {
        // The file's numbers are for light; ours are for the screen.
        for (size_t c = 0; c < 3; c++) part.color[c] = std::pow(std::clamp(m->pbr_metallic_roughness.base_color_factor[c], 0.0F, 1.0F), 1 / 2.2F);
        part.color[3] = m->pbr_metallic_roughness.base_color_factor[3];
        if (const cgltf_texture* t = skin->texture; t && t->image && uv) part.picture = static_cast<int>(t->image - d->images);
        if (part.picture >= 0 && !out->pictures[static_cast<size_t>(part.picture)]) part.picture = -1;
      }
      part.glass = m && m->alpha_mode == cgltf_alpha_mode_blend;
      const size_t count = (prim.indices ? prim.indices->count : at->count) / 3 * 3;
      if ((corners += count) > kCorners) return why = "the model has more than a million triangles", nullptr;
      for (size_t i = 0; i < count; i++) {
        const cgltf_size v = prim.indices ? cgltf_accessor_read_index(prim.indices, i) : i;
        if (v >= at->count) return why = "the model is damaged", nullptr;
        float f[4] = {};
        cgltf_accessor_read_float(at, v, f, 3);
        r.at.insert(r.at.end(), f, f + 3);
        if (normal) {
          cgltf_accessor_read_float(normal, v, f, 3);
          r.normal.insert(r.normal.end(), f, f + 3);
        }
        f[0] = f[1] = 0;
        if (uv) cgltf_accessor_read_float(uv, v, f, 2);
        part.uv.insert(part.uv.end(), f, f + 2);
        if (r.skin < 0) continue;
        cgltf_uint j[4] = {};
        f[0] = f[1] = f[2] = f[3] = 0;
        cgltf_accessor_read_uint(joint, v, j, 4), cgltf_accessor_read_float(weight, v, f, 4);
        const float sum = f[0] + f[1] + f[2] + f[3];
        for (size_t c = 0; c < 4; c++) {
          if (j[c] >= in.skins[static_cast<size_t>(r.skin)].joints.size()) return why = "the model is damaged", nullptr;
          r.joint.push_back(static_cast<uint16_t>(j[c]));
          r.weight.push_back(sum > 1e-6F ? f[c] / sum : (c == 0 ? 1.0F : 0.0F));
        }
      }
      if (!normal)  // flat ones
        for (size_t i = 0; i + 8 < r.at.size(); i += 9) {
          const float *a = &r.at[i], *b = a + 3, *c = a + 6;
          const float u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, w[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
          for (int t = 0; t < 3; t++) r.normal.insert(r.normal.end(), {u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]});
        }
      part.corners = count;
      if (!count) continue;
      out->parts.push_back(std::move(part));
      in.raws.push_back(std::move(r));
    }
  }
  if (out->parts.empty()) return why = "there is nothing to see in the model", nullptr;

  for (cgltf_size k = 0; k < d->animations_count; k++) {
    const cgltf_animation& a = d->animations[k];
    Inside::Clip clip;
    for (cgltf_size c = 0; c < a.channels_count; c++) {
      const cgltf_animation_channel& ch = a.channels[c];
      if (!ch.target_node || ch.target_path == cgltf_animation_path_type_weights || ch.target_path == cgltf_animation_path_type_invalid) continue;
      Inside::Track t;
      t.node = index(ch.target_node);
      t.what = ch.target_path == cgltf_animation_path_type_translation ? 0 : ch.target_path == cgltf_animation_path_type_rotation ? 1 : 2;
      t.steps = ch.sampler->interpolation == cgltf_interpolation_type_step;
      const bool cubic = ch.sampler->interpolation == cgltf_interpolation_type_cubic_spline;  // its middle values, joined by lines
      const cgltf_size n = ch.sampler->input->count, wide = t.what == 1 ? 4 : 3;
      if (!n || ch.sampler->output->count < n * (cubic ? 3 : 1)) continue;
      for (cgltf_size i = 0; i < n; i++) {
        float f[4] = {};
        cgltf_accessor_read_float(ch.sampler->input, i, f, 1);
        t.times.push_back(f[0]);
        cgltf_accessor_read_float(ch.sampler->output, cubic ? i * 3 + 1 : i, f, wide);
        t.values.insert(t.values.end(), f, f + wide);
      }
      clip.length = std::max(clip.length, static_cast<double>(t.times.back()));
      clip.tracks.push_back(std::move(t));
    }
    out->clips.push_back(a.name ? a.name : "clip " + std::to_string(k + 1));
    in.clips.push_back(std::move(clip));
  }

  std::vector<Shape> rest;
  out->pose({}, {}, 1, rest);
  out->low.fill(1e30F), out->high.fill(-1e30F);
  for (const Shape& s : rest)
    for (size_t i = 0; i < s.at.size(); i++) {
      if (!std::isfinite(s.at[i])) return why = "the model is damaged", nullptr;
      out->low[i % 3] = std::min(out->low[i % 3], s.at[i]), out->high[i % 3] = std::max(out->high[i % 3], s.at[i]);
    }
  return out;
}

}  // namespace omni::plugins
