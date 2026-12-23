/*
 * The samples' walking character. hero.glb in the working directory is an
 * rigged character, one skin with every move in it by name (kMoveNames). In
 * its place a pair of rigged files works too, hero_walk.glb and hero_idle.glb,
 * and without either there is a plain figure.
 */
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "pieces.hpp"
#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

namespace {

enum Move { kIdle, kWalk, kRun, kSprint, kJump, kFall, kLand, kClimb, kClimbSide, kHang, kSwim, kTread, kGlide,
            kRod, kDraw, kCast, kReel, kCarry, kSleep, kLie, kMoves };
inline const char* const kMoveNames[kMoves] = {"idle", "walk", "run", "sprint", "jump", "fall", "land", "climb", "climb_side", "hang", "swim", "tread", "glide",
                                                 "rod", "draw", "cast", "reel", "carry", "sleep", "lie"};

struct Hero {
  // One move: every joint's turn and place, frame by frame.
  struct Clip {
    int frames = 0;
    float length = 1;
    float covers = 0;  // metres in one round; 0 = goes by the clock
    std::vector<float> turn, at;  // frames x joints x 4 and x 3
  };
  // What one body is in the middle of.
  struct Act {
    float weight[kMoves] = {1};
    float clock[kMoves] = {};
    float round = 0;  // through the steps, 0..1, shared by walk, run and sprint
    float hold = 0;   // how much the arms carry something, whatever the legs do
  };
  bool loaded = false, full = false;
  int mesh = -1, texture = -1, surface = -1;
  int hair = -1;  // all of the body once more, when WANDER_FUR says how long hair is (metres)
  float scale = 1;
  int joints = 0;
  Clip clips[kMoves];
  std::vector<int> parent;
  std::vector<std::string> names;  // of the joints
  mutable std::vector<float> places;  // each joint in the last pose, for hero.place
  std::vector<float> inverse;

  void load() {
    cgltf_data* one = open("hero.glb");
    full = one != nullptr;
    cgltf_data* walk = full ? one : open("hero_walk.glb");
    cgltf_data* idle = full ? one : open("hero_idle.glb");
    if (!walk || !idle) {
      std::printf("no hero.glb here, using a plain figure\n");
      plain();
      return;
    }
    const float top = skin(walk);
    const cgltf_skin& s = walk->skins[0];
    joints = static_cast<int>(s.joints_count);
    inverse.resize(static_cast<size_t>(joints) * 16);
    for (int k = 0; k < joints; k++) {
      cgltf_accessor_read_float(s.inverse_bind_matrices, static_cast<cgltf_size>(k), &inverse[static_cast<size_t>(k) * 16], 16);
      int up = -1;
      for (int q = 0; q < joints; q++)
        if (s.joints[q] == s.joints[k]->parent) up = q;
      parent.push_back(up);
      names.push_back(s.joints[k]->name ? s.joints[k]->name : "");
    }
    if (full) {
      for (size_t n = 0; n < one->animations_count; n++) {
        const std::string name = one->animations[n].name ? one->animations[n].name : "";
        const size_t cut = name.find('@');
        for (int m = 0; m < kMoves; m++)
          if (name.substr(0, cut) == kMoveNames[m]) clips[m] = read(one, one->animations[n], cut == std::string::npos ? 0 : std::strtof(name.c_str() + cut + 1, nullptr));
      }
      for (int m = 0; m <= kGlide; m++) full = full && clips[m].frames > 0;
      if (!full) std::printf("hero.glb lacks some moves\n");
    } else {
      clips[kWalk] = read(walk, walk->animations[0], 1.45F);
      clips[kIdle] = read(idle, idle->animations[0], 0);
      scale = measure(1.78F);
    }
    if (walk != idle) cgltf_free(idle);
    cgltf_free(walk);
    loaded = clips[kIdle].frames > 0 && clips[kWalk].frames > 0 && top > 0;
  }

  // Joint matrices for somebody who only stands and walks.
  std::vector<float> pose(float walked, float amount) {
    static float clock = 0;
    clock += 1 / 60.0F;
    Act a;
    a.weight[kIdle] = 1 - amount, a.weight[kWalk] = amount;
    a.clock[kIdle] = std::fmod(clock + walked * 0.37F, clips[kIdle].length);
    a.round = walked - std::floor(walked);
    return pose(a);
  }

  // Arms round something, or let go; call each frame beside step().
  void carry(Act& a, bool on, float dt) const {
    a.hold += ((on && clips[kCarry].frames ? 1.0F : 0.0F) - a.hold) * std::min(1.0F, 10 * dt);
    if (clips[kCarry].frames && a.weight[kCarry] < 0.01F) a.clock[kCarry] = std::fmod(a.clock[kCarry] + dt, clips[kCarry].length);
  }

  // Where a joint was in the last pose(), as a 4x4 in the hero's own space
  // (before moving, turning and scaling them into the world). What a closed
  // hand holds, "handR" say, runs along the joint's +z.
  std::array<float, 16> place(const char* joint) const {
    std::array<float, 16> m = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    for (size_t j = 0; j < names.size() && (j + 1) * 16 <= places.size(); j++)
      if (names[j] == joint) std::memcpy(m.data(), &places[j * 16], sizeof m);
    return m;
  }

  // Goes on with `now` (one of the moves, or how fast they go for the steps).
  void step(Act& a, Move now, float speed, float dt, float quick = 9) const {
    float want[kMoves] = {};
    if (now == kIdle || now == kWalk) {
      // Between two neighbours: standing, walking, running, sprinting.
      const float marks[4] = {0, 1.5F, 5.2F, 8.0F};
      const float v = std::clamp(speed, 0.0F, marks[3]);
      int k = 0;
      while (k < 2 && v > marks[k + 1]) k++;
      const float t = (v - marks[k]) / (marks[k + 1] - marks[k]);
      want[k] = 1 - t, want[k + 1] = t;
      float covers = 0, sum = 0;
      for (int m = kWalk; m <= kSprint; m++) covers += want[m] * clips[m].covers, sum += want[m];
      if (sum > 0.01F) a.round += dt * v / (covers / sum * scale);
      a.round -= std::floor(a.round);
    } else {
      want[now] = 1;
    }
    for (int m = 0; m < kMoves; m++) {
      if (a.weight[m] < 0.01F && want[m] > 0) a.clock[m] = 0;
      a.weight[m] += (want[m] - a.weight[m]) * std::min(1.0F, quick * dt);
      const Clip& c = clips[m];
      const bool once = m == kJump || m == kLand || m == kCast || m == kLie;
      a.clock[m] += c.covers > 0 ? dt * speed * c.length / (c.covers * scale) : dt;
      if (once) a.clock[m] = std::min(a.clock[m], c.length);
      else a.clock[m] -= std::floor(a.clock[m] / c.length) * c.length;
    }
  }

  std::vector<float> pose(const Act& a) const {
    const size_t n = static_cast<size_t>(joints);
    std::vector<float> turn(n * 4, 0.0F), at(n * 3, 0.0F), world(n * 16), out(n * 16);
    float sum = 0;
    for (int m = 0; m < kMoves; m++) {
      const Clip& c = clips[m];
      const float w = a.weight[m];
      if (w < 0.004F || !c.frames) continue;
      const float when = m >= kWalk && m <= kSprint ? a.round : a.clock[m] / c.length;
      const float f = std::clamp(when, 0.0F, 1.0F) * static_cast<float>(c.frames - 1);
      const size_t k = std::min(static_cast<size_t>(f), static_cast<size_t>(c.frames - 1)), l = std::min(k + 1, static_cast<size_t>(c.frames - 1));
      const float t = f - static_cast<float>(k);
      for (size_t j = 0; j < n; j++) {
        const float *p = &c.turn[(k * n + j) * 4], *q = &c.turn[(l * n + j) * 4];
        float* o = &turn[j * 4];
        float r[4], with = 0, dot = 0;
        for (int e = 0; e < 4; e++) dot += p[e] * q[e];
        for (int e = 0; e < 4; e++) r[e] = p[e] + (q[e] * (dot < 0 ? -1.0F : 1.0F) - p[e]) * t, with += r[e] * o[e];
        for (int e = 0; e < 4; e++) o[e] += r[e] * (with < 0 ? -w : w);
        for (size_t e = 0; e < 3; e++) at[j * 3 + e] += (c.at[(k * n + j) * 3 + e] * (1 - t) + c.at[(l * n + j) * 3 + e] * t) * w;
      }
      sum += w;
    }
    if (sum <= 0) return out;
    if (a.hold > 0.01F && clips[kCarry].frames) {
      const Clip& c = clips[kCarry];
      const size_t k = static_cast<size_t>(a.clock[kCarry] / c.length * static_cast<float>(c.frames - 1)) % static_cast<size_t>(c.frames);
      for (size_t j = 0; j < n; j++) {
        bool arm = false;
        for (const char* part : {"clav", "arm", "fore", "hand", "fing", "tips", "thumb"}) arm = arm || names[j].starts_with(part);
        if (!arm) continue;
        const float* q = &c.turn[(k * n + j) * 4];
        float *o = &turn[j * 4], dot = 0, len = 0;
        for (int e = 0; e < 4; e++) len += o[e] * o[e], dot += o[e] * q[e];
        len = std::sqrt(std::max(len, 1e-9F));
        for (int e = 0; e < 4; e++) o[e] = o[e] / len * (1 - a.hold) + q[e] * (dot < 0 ? -a.hold : a.hold);
      }
    }
    for (size_t j = 0; j < n; j++) {
      const float* q = &turn[j * 4];
      const float len = std::sqrt(std::max(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3], 1e-9F));
      const float x = q[0] / len, y = q[1] / len, z = q[2] / len, w = q[3] / len;
      const float own[16] = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0,
                             2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0,
                             2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0,
                             at[j * 3] / sum, at[j * 3 + 1] / sum, at[j * 3 + 2] / sum, 1};
      float* o = &world[j * 16];
      if (parent[j] >= 0 && parent[j] < static_cast<int>(j)) times(&world[static_cast<size_t>(parent[j]) * 16], own, o);
      else std::memcpy(o, own, sizeof own);
      times(o, &inverse[j * 16], &out[j * 16]);
    }
    places = world;
    return out;
  }

 private:
  static void times(const float* a, const float* b, float* out) {
    for (int c = 0; c < 4; c++)
      for (int r = 0; r < 4; r++) {
        float t = 0;
        for (int e = 0; e < 4; e++) t += a[e * 4 + r] * b[c * 4 + e];
        out[c * 4 + r] = t;
      }
  }

  static cgltf_data* open(const char* file) {
    cgltf_options o{};
    cgltf_data* d = nullptr;
    if (cgltf_parse_file(&o, file, &d) != cgltf_result_success) return nullptr;
    if (cgltf_load_buffers(&o, d, file) != cgltf_result_success || !d->skins_count || !d->animations_count) {
      cgltf_free(d);
      return nullptr;
    }
    return d;
  }

  // Reads a move at 30 frames a second. A joint whose parent isn't a joint
  // gets its place in the world, so nothing outside the skeleton counts.
  Clip read(cgltf_data* d, const cgltf_animation& a, float covers) const {
    Clip c;
    c.covers = covers, c.length = 0;
    for (size_t i = 0; i < a.samplers_count; i++) c.length = std::max(c.length, a.samplers[i].input->max[0]);
    c.length = std::max(c.length, 0.01F);
    c.frames = std::max(2, static_cast<int>(std::lround(c.length * 30)) + 1);
    const cgltf_skin& s = d->skins[0];
    for (int f = 0; f < c.frames; f++) {
      apply(a, c.length * static_cast<float>(f) / static_cast<float>(c.frames - 1));
      for (int k = 0; k < joints; k++) {
        const cgltf_node* node = s.joints[k];
        float turn[4] = {0, 0, 0, 1}, at[3] = {0, 0, 0};
        if (parent[static_cast<size_t>(k)] >= 0) {
          if (node->has_rotation) std::memcpy(turn, node->rotation, 16);
          if (node->has_translation) std::memcpy(at, node->translation, 12);
        } else {
          cgltf_float w[16];
          cgltf_node_transform_world(node, w);
          std::memcpy(at, w + 12, 12);
          asTurn(w, turn);
        }
        c.turn.insert(c.turn.end(), turn, turn + 4);
        c.at.insert(c.at.end(), at, at + 3);
      }
    }
    return c;
  }

  static void asTurn(const float* w, float* q) {
    float m[3][3];
    for (int c = 0; c < 3; c++) {
      const float len = std::max(std::sqrt(w[c * 4] * w[c * 4] + w[c * 4 + 1] * w[c * 4 + 1] + w[c * 4 + 2] * w[c * 4 + 2]), 1e-9F);
      for (int r = 0; r < 3; r++) m[r][c] = w[c * 4 + r] / len;
    }
    const float t = 1 + m[0][0] + m[1][1] + m[2][2];
    if (t > 1e-3F) {
      const float s = std::sqrt(t) * 2;
      q[0] = (m[2][1] - m[1][2]) / s, q[1] = (m[0][2] - m[2][0]) / s, q[2] = (m[1][0] - m[0][1]) / s, q[3] = s / 4;
      return;
    }
    const int i = m[0][0] > m[1][1] ? (m[0][0] > m[2][2] ? 0 : 2) : (m[1][1] > m[2][2] ? 1 : 2), j = (i + 1) % 3, k = (i + 2) % 3;
    const float s = std::sqrt(std::max(1 + m[i][i] - m[j][j] - m[k][k], 1e-9F)) * 2;
    q[i] = s / 4, q[j] = (m[j][i] + m[i][j]) / s, q[k] = (m[k][i] + m[i][k]) / s, q[3] = (m[k][j] - m[j][k]) / s;
  }

  static void apply(const cgltf_animation& a, float t) {
    for (size_t i = 0; i < a.channels_count; i++) {
      const cgltf_animation_channel& ch = a.channels[i];
      const cgltf_accessor *in = ch.sampler->input, *out = ch.sampler->output;
      size_t k = 0;
      float t0 = 0, t1 = 0;
      cgltf_accessor_read_float(in, 0, &t1, 1);
      while (k + 1 < in->count) {
        cgltf_accessor_read_float(in, k + 1, &t1, 1);
        if (t1 > t) break;
        k++;
      }
      cgltf_accessor_read_float(in, k, &t0, 1);
      const size_t n = std::min(k + 1, in->count - 1);
      const float f = t1 > t0 ? std::clamp((t - t0) / (t1 - t0), 0.0F, 1.0F) : 0.0F;
      float p[4] = {0, 0, 0, 0}, q[4] = {0, 0, 0, 0};
      const int m = ch.target_path == cgltf_animation_path_type_rotation ? 4 : 3;
      cgltf_accessor_read_float(out, k, p, static_cast<cgltf_size>(m));
      cgltf_accessor_read_float(out, n, q, static_cast<cgltf_size>(m));
      float sign = 1;
      if (m == 4 && p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3] < 0) sign = -1;
      float r[4], len = 0;
      for (int e = 0; e < m; e++) {
        r[e] = p[e] + (q[e] * sign - p[e]) * f;
        len += r[e] * r[e];
      }
      cgltf_node* node = ch.target_node;
      if (!node) continue;
      if (m == 4) {
        len = std::sqrt(len);
        for (int e = 0; e < 4; e++) node->rotation[e] = r[e] / len;
        node->has_rotation = 1;
      } else if (ch.target_path == cgltf_animation_path_type_translation) {
        std::memcpy(node->translation, r, 12);
        node->has_translation = 1;
      } else if (ch.target_path == cgltf_animation_path_type_scale) {
        std::memcpy(node->scale, r, 12);
        node->has_scale = 1;
      }
    }
  }

  // The skeleton's height, standing, decides the scale.
  float measure(float wanted) const {
    const std::vector<float>& at = clips[kIdle].at;
    Act a;
    const std::vector<float> m = pose(a);
    float hi = -1e9F, lo = 1e9F;
    for (size_t k = 0; k < static_cast<size_t>(joints) && !at.empty(); k++) {
      // The joint itself: the inverse of its bind matrix's place, posed.
      const float* v = &inverse[k * 16];
      float d2 = 0, home[3];
      for (int c = 0; c < 3; c++) d2 = v[c * 4] * v[c * 4] + v[c * 4 + 1] * v[c * 4 + 1] + v[c * 4 + 2] * v[c * 4 + 2], home[c] = -(v[c * 4] * v[12] + v[c * 4 + 1] * v[13] + v[c * 4 + 2] * v[14]) / d2;
      const float y = m[k * 16 + 1] * home[0] + m[k * 16 + 5] * home[1] + m[k * 16 + 9] * home[2] + m[k * 16 + 13];
      hi = std::max(hi, y), lo = std::min(lo, y);
    }
    return hi > lo ? wanted / ((hi - lo) * 1.06F) : 1.0F;
  }

  void plain() {
    Shape s;
    const float tunic[3] = {0.20F, 0.48F, 0.47F}, fur[3] = {0.85F, 0.50F, 0.18F}, dark[3] = {0.25F, 0.18F, 0.13F};
    s.box({0, 0.85F, 0}, {0.23F, 0.35F, 0.15F}, tunic);
    s.box({0, 1.42F, 0}, {0.17F, 0.18F, 0.17F}, fur);
    for (float q : {-1.0F, 1.0F}) {
      s.box({q * 0.11F, 1.66F, 0}, {0.05F, 0.10F, 0.03F}, fur);
      s.box({q * 0.11F, 0.28F, 0}, {0.08F, 0.28F, 0.09F}, dark);
      s.box({q * 0.31F, 0.86F, 0}, {0.06F, 0.30F, 0.07F}, fur);
    }
    s.box({0, 0.62F, -0.30F}, {0.08F, 0.10F, 0.25F}, fur, 0.4F);
    mesh = M::makeMesh(s.v, s.i);
  }

  float skin(const cgltf_data* d) {
    std::vector<M::Vertex> v;
    std::vector<uint32_t> ix;
    float top = 0;
    for (size_t n = 0; n < d->nodes_count; n++) {
      const cgltf_node& node = d->nodes[n];
      if (!node.mesh || !node.skin) continue;
      for (size_t k = 0; k < node.mesh->primitives_count; k++) {
        const cgltf_primitive& p = node.mesh->primitives[k];
        const uint32_t base = static_cast<uint32_t>(v.size());
        for (size_t a = 0; a < p.attributes_count; a++) {
          const cgltf_attribute& at = p.attributes[a];
          if (v.size() < base + at.data->count) {
            M::Vertex blank{};
            std::memset(blank.color, 255, 4);
            v.resize(base + at.data->count, blank);
          }
          for (size_t q = 0; q < at.data->count; q++) {
            M::Vertex& o = v[base + q];
            float f[4] = {0, 0, 0, 0};
            cgltf_uint u[4] = {0, 0, 0, 0};
            if (at.type == cgltf_attribute_type_position) {
              cgltf_accessor_read_float(at.data, q, o.pos, 3);
              top = std::max(top, o.pos[1]);
            } else if (at.type == cgltf_attribute_type_normal) {
              cgltf_accessor_read_float(at.data, q, o.normal, 3);
            } else if (at.type == cgltf_attribute_type_texcoord && at.index == 0) {
              cgltf_accessor_read_float(at.data, q, o.uv, 2);
            } else if (at.type == cgltf_attribute_type_joints && at.index == 0) {
              cgltf_accessor_read_uint(at.data, q, u, 4);
              for (int e = 0; e < 4; e++) o.joints[e] = static_cast<uint8_t>(u[e]);
            } else if (at.type == cgltf_attribute_type_weights && at.index == 0) {
              cgltf_accessor_read_float(at.data, q, f, 4);
              const float sum = std::max(f[0] + f[1] + f[2] + f[3], 1e-5F);
              int left = 255;
              for (int e = 1; e < 4; e++) {
                o.weights[e] = static_cast<uint8_t>(f[e] / sum * 255);
                left -= o.weights[e];
              }
              o.weights[0] = static_cast<uint8_t>(left);
            }
          }
        }
        for (size_t q = 0; q < p.indices->count; q++)
          ix.push_back(base + static_cast<uint32_t>(cgltf_accessor_read_index(p.indices, q)));
      }
    }
    mesh = M::makeMesh(v, ix);
    if (std::getenv("WANDER_FUR")) {  // a metre to a width of the picture: a guess, good enough to look at
      for (M::Vertex& q : v) q.color[0] = 64, q.color[1] = q.color[2] = q.color[3] = 255;
      hair = M::makeMesh(v, ix);
    }
    const auto picture = [](const cgltf_texture* t) {
      if (!t || !t->image || !t->image->buffer_view) return -1;
      const cgltf_buffer_view* bv = t->image->buffer_view;
      int w, h, n, made = -1;
      unsigned char* px = stbi_load_from_memory(static_cast<const unsigned char*>(bv->buffer->data) + bv->offset, static_cast<int>(bv->size), &w, &h, &n, 4);
      if (px) made = M::makeTexture(w, h, px);
      stbi_image_free(px);
      return made;
    };
    int rough = -1, bumps = -1;
    for (size_t k = 0; k < d->materials_count && texture < 0; k++) {
      texture = picture(d->materials[k].pbr_metallic_roughness.base_color_texture.texture);
      rough = picture(d->materials[k].pbr_metallic_roughness.metallic_roughness_texture.texture);
      bumps = picture(d->materials[k].normal_texture.texture);
    }
    M::Surface fur = M::surfaceType("fur");
    fur.color = texture, fur.rough = rough, fur.normal = bumps;
    // Those two are painted by place in the world: they would crawl over a
    // body that moves.
    fur.brush = 0, fur.moss = 0;
    if (rough >= 0) fur.roughness = 1, fur.metal = 1;
    surface = M::makeSurface(fur);
    return top;
  }
};

}  // namespace
