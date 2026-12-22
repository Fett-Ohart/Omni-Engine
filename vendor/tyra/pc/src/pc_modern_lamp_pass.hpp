/*
# TyraX PC target - draws the shadows of lamps. Part of pc_modern_vk.cpp.
# Licensed under Apache License 2.0
#
# Which lamps, and what needs drawing: pc_modern_lamp_shade.hpp.
*/
#pragma once
#include "pc_modern_lamp_shade.hpp"

namespace Tyra {
namespace Platform {
namespace Modern {
namespace {
constexpr uint32_t kLampSide = 512;  // dots a side; 6 MB a lamp
struct LampPass {
  LampShades shades;
  Img map;
  std::vector<VkImageView> layer;
  bool fresh = false;  // its memory holds nothing yet
  Stream stream[kFrameSlots];
  VkImageView bound[kFrameSlots] = {};
  int sides = 0;  // drawn for this picture

  // The smallest that will do, until somebody wants shadows.
  void make(uint32_t side, uint32_t lamps) {
    map = makeImg(side, side, 1, lamps * LampShades::kSides, VK_SAMPLE_COUNT_1_BIT, kDepth,
                  VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    layer.resize(lamps * LampShades::kSides);
    for (uint32_t i = 0; i < layer.size(); i++) {
      VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      vi.image = map.image, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = kDepth;
      vi.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, i, 1};
      check(vkCreateImageView(device(), &vi, nullptr, &layer[i]), "view");
    }
    fresh = true;
  }

  // Before the lamps go to the card: it is told which have shadows.
  void choose(const Scene& sc, std::vector<float>& all, const SceneBlock& b, float dusk, int shut) {
    if (!map.image) make(1, 1);
    if (sc.lampShadows > 0 && layer.size() < LampShades::kMost * LampShades::kSides)
      make(kLampSide, LampShades::kMost);  // the tiny one stays: a picture on its way may still use it
    const float dt = std::clamp(sc.time - last, 0.0F, 0.1F);
    last = sc.time;
    // As lamps() in modern_common.glsl: by day they shine in dark places only.
    const auto shines = [&](int lamp) {
      const float* l = &all[static_cast<size_t>(lamp) * 8];
      float part = dusk;
      for (int k = 0; k < shut; k++) {
        const V3 to{l[0] - b.dark[k][0], l[1] - b.dark[k][1], l[2] - b.dark[k][2]};
        const float far = b.dark[k][3] + l[3];
        if (dot(to, to) < far * far) part = std::max(part, b.darkHow[k]);
      }
      return part;
    };
    const Sides view = sidesOf(b.viewProj);
    const auto seen = [&](const float* at, float reach) {
      for (int k = 0; k < 4; k++) {
        const float* p = view.p[k];
        if (p[0] * at[0] + p[1] * at[1] + p[2] * at[2] + p[3] < -reach) return false;
      }
      return true;
    };
    shades.choose(all, sc.eye, sc.lampShadows, dt, shines, seen);
    shades.mark(all);
  }
  float last = 0;

  // What can throw a shadow near a lamp: one copy of one thing.
  struct Caster {
    size_t draw;
    const Instance* at;
    int mesh;
    float ball[4];
    uint64_t print;
  };
  std::vector<Caster> near[LampShades::kMost];

  static uint64_t mix(uint64_t h, uint64_t v) {
    h = (h ^ v) * 0x9E3779B97F4A7C15ULL;
    return h ^ (h >> 29);
  }

  // Is this spot within the box round a thing?
  static bool holds(const Instance& at, const Mesh& m, const float spot[3]) {
    const float* r = at.rows;
    const float centre[3] = {m.centre.x, m.centre.y, m.centre.z}, half[3] = {m.half.x, m.half.y, m.half.z};
    for (int k = 0; k < 3; k++) {
      float along = 0, size = 0;
      for (int q = 0; q < 3; q++) along += r[q * 4 + k] * (spot[q] - r[q * 4 + 3]), size += r[q * 4 + k] * r[q * 4 + k];
      size = std::max(size, 1e-6F);
      if (std::fabs(along / size - centre[k]) > half[k] + 0.02F / std::sqrt(size)) return false;
    }
    return true;
  }

  // Long and thin, whatever its length: a street lamp's post with its head.
  static bool slim(const Instance& at, const Mesh& m) {
    const float* r = at.rows;
    const float half[3] = {m.half.x, m.half.y, m.half.z};
    float side[3];
    for (int k = 0; k < 3; k++) side[k] = 2 * half[k] * std::sqrt(r[k] * r[k] + r[k + 4] * r[k + 4] + r[k + 8] * r[k + 8]);
    std::sort(side, side + 3);
    return side[1] < 1.6F && side[2] < 12;
  }

  void gather(uint64_t picture) {
    for (auto& n : near) n.clear();
    for (size_t n = 0; n < draws.size(); n++) {
      const Draw& d = draws[n];
      if (!d.shadow || d.material == Material::Water || d.material == Material::Haze || d.material == Material::Clear ||
          d.material == Material::Land || d.material == Material::Terrain)
        continue;
      const Mesh& whole = stands[n];
      const Group& g = groups[d.instances];
      const float room = (std::sqrt(dot(whole.centre, whole.centre)) + whole.radius) * g.biggest;
      int ask[LampShades::kMost], asks = 0;
      for (int k = 0; k < LampShades::kMost; k++) {
        const auto& s = shades.slots[k];
        if (s.lamp < 0) continue;
        const V3 to = sub(g.centre, {s.at[0], s.at[1], s.at[2]});
        const float far = s.reach + g.radius + room;
        if (g.radius < 0 || dot(to, to) < far * far) ask[asks++] = k;
      }
      if (!asks) continue;
      for (const Instance& at : g.list) {
        const float* r = at.rows;
        const V3 c = whole.centre;
        float grow = 0;
        for (int k = 0; k < 3; k++) grow = std::max(grow, r[k] * r[k] + r[k + 4] * r[k + 4] + r[k + 8] * r[k + 8]);
        Caster one{n, &at, d.mesh, {r[0] * c.x + r[1] * c.y + r[2] * c.z + r[3], r[4] * c.x + r[5] * c.y + r[6] * c.z + r[7],
                                    r[8] * c.x + r[9] * c.y + r[10] * c.z + r[11], whole.radius * std::sqrt(grow)}, 0};
        for (int q = 0; q < asks; q++) {
          const auto& s = shades.slots[ask[q]];
          const V3 to{one.ball[0] - s.at[0], one.ball[1] - s.at[1], one.ball[2] - s.at[2]};
          const float far = s.reach + one.ball[3], away = dot(to, to);
          if (away >= far * far) continue;
          // A lantern is not in the way of its own light, nor is its post.
          if (d.skin < 0 && (one.ball[3] < 1.5F || slim(at, whole)) && holds(at, whole, s.at)) continue;
          if (!one.print) {
            // Simpler shapes will do, and for bodies, which move all the time,
            // simpler ones still.
            for (int k = 0; k < (d.skin >= 0 ? 2 : 1); k++)
              if (d.lod[k].mesh >= 0 && meshes[d.lod[k].mesh].count) one.mesh = d.lod[k].mesh;
            uint64_t h = mix(7, static_cast<uint64_t>(one.mesh));
            uint32_t word[12];
            std::memcpy(word, r, sizeof(word));
            for (const uint32_t w : word) h = mix(h, w);
            one.print = (d.skin >= 0 ? mix(h, picture) : h) | 1;  // whoever has joints moves
          }
          near[ask[q]].push_back(one);
        }
      }
    }
  }

  void draw(VkCommandBuffer cmd, int slot, int most, uint64_t picture) {
    sides = 0;
    if (bound[slot] != map.view)
      bindImage(sceneSet[slot], kLampShadeAt, shadowSampler, bound[slot] = map.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    const auto kRead = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, kDraw = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    const bool any = std::any_of(std::begin(shades.slots), std::end(shades.slots), [](const auto& s) { return s.lamp >= 0; });
    if (any) gather(picture);
    static uint64_t now[LampShades::kMost][LampShades::kSides];
    for (int k = 0; any && k < LampShades::kMost; k++)
      for (int q = 0; q < LampShades::kSides; q++) {
        now[k][q] = 1;
        for (const Caster& c : near[k])
          if (LampShades::inSide(q, shades.slots[k].at, c.ball, c.ball[3])) now[k][q] = mix(now[k][q], c.print);
      }
    static const std::vector<LampShades::Job> none;
    const auto& jobs = any ? shades.todo(now, most) : none;
    if (jobs.empty()) {
      if (fresh) barrier(cmd, map.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, kRead);
      fresh = false;
      return;
    }
    size_t need = 0;
    for (const auto& j : jobs) need += near[j.slot].size();
    Stream& to = stream[slot];
    if (need > to.room) {
      if (to.buf.buffer) vkDestroyBuffer(device(), to.buf.buffer, nullptr), vkFreeMemory(device(), to.buf.memory, nullptr);
      to.room = need * 3 / 2 + 64;
      to.buf = hostBuf(to.room * sizeof(Instance), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    }
    auto* out = static_cast<Instance*>(to.buf.map);
    size_t used = 0;
    barrier(cmd, map.image, VK_IMAGE_ASPECT_DEPTH_BIT, fresh ? VK_IMAGE_LAYOUT_UNDEFINED : kRead, kDraw);
    fresh = false;
    for (const auto& j : jobs) {
      VkRenderingAttachmentInfo d{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
      d.imageView = layer[static_cast<size_t>(j.slot * LampShades::kSides + j.side)], d.imageLayout = kDraw;
      d.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, d.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
      d.clearValue.depthStencil = {1.0F, 0};
      VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
      ri.renderArea.extent = {kLampSide, kLampSide}, ri.layerCount = 1, ri.pDepthAttachment = &d;
      vkCmdBeginRendering(cmd, &ri);
      view(cmd, kLampSide, kLampSide, false);
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pShadow);
      const auto& s = shades.slots[j.slot];
      const auto& all = near[j.slot];
      for (size_t a = 0; a < all.size();) {
        const size_t first = used, thing = all[a].draw;
        const int mesh = all[a].mesh;
        for (; a < all.size() && all[a].draw == thing; a++)
          if (LampShades::inSide(j.side, s.at, all[a].ball, all[a].ball[3])) out[used] = *all[a].at, out[used++].tint[3] = 1;
        const Mesh& m = meshes[mesh];
        if (used == first || !m.count) continue;
        const Draw& q = draws[thing];
        const VkDescriptorSet sets[2] = {sceneSet[slot], q.surface >= 0 ? paints[q.surface].set : texs[q.texture < 0 ? whiteTex : q.texture].paint};
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 2, sets, 0, nullptr);
        // A lantern built into a house: what is that close to the light is it.
        const Push p{q.skin, kCascades + s.lamp * LampShades::kSides + j.side, static_cast<int>(q.material), q.wind, {stands[thing].radius > 2.5F ? 0.38F : 0.0F}, {}, {}};
        vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(p), &p);
        const VkBuffer bufs[2] = {blocks[m.v.block].buffer, to.buf.buffer};
        const VkDeviceSize offs[2] = {m.v.at, first * sizeof(Instance)};
        vkCmdBindVertexBuffers(cmd, 0, 2, bufs, offs);
        vkCmdBindIndexBuffer(cmd, blocks[m.i.block].buffer, m.i.at, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, m.count, static_cast<uint32_t>(used - first), 0, 0, 0);
        counted.triangles += m.count / 3 * (used - first);
      }
      vkCmdEndRendering(cmd);
      sides++;
    }
    barrier(cmd, map.image, VK_IMAGE_ASPECT_DEPTH_BIT, kDraw, kRead);
  }
};
LampPass lampPass;
}  // namespace
}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
