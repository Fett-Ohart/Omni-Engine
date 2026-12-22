/*
 * tyra-pc-modernview <folder> - draws the world an editor keeps in <folder>
 * (modern_link.hpp) with the modern path of the Vulkan PC build.
 *
 * Two uses, both started by the editor (src/modernview.cpp):
 *  - TYRA_PC_HIDDEN=1: no window; draws the view the editor asks for and hands
 *    the picture back, so the editor shows it in its own viewport;
 *  - MODERNVIEW_WALK="x,z,yaw": its own window, with a character to walk
 *    through the same world. Edits keep arriving while you walk.
 * MODERNVIEW_ORBIT="x,y,z,lookx,looky,lookz" looks from a fixed place (tests).
 */
#include <tyra>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include "../common/hero.hpp"
#include "../common/pieces.hpp"
#include "modern_link.hpp"
#ifdef WITH_LOGIC
#include "logic/runner.hpp"
#endif
#include "pc_internal.hpp"
#include "pc_vk_internal.hpp"

namespace L = modernlink;

namespace {

static_assert(sizeof(L::Vertex) == sizeof(M::Vertex));

std::string folder;
L::Control* control = nullptr;

bool openControl() {
  const int fd = open((folder + "/control").c_str(), O_RDWR);
  if (fd < 0) return false;
  struct stat st {};
  const bool whole = fstat(fd, &st) == 0 && st.st_size >= static_cast<off_t>(L::kControlBytes);
  void* p = whole ? mmap(nullptr, L::kControlBytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0) : MAP_FAILED;
  close(fd);
  if (p == MAP_FAILED) return false;
  control = static_cast<L::Control*>(p);
  return control->version == L::kVersion;
}

// ------------------------------------------------------------- the land

class Ground {
 public:
  float water = 0.35F;

  // The height of the triangles the editor's grid makes: the same diagonal.
  float at(float x, float z) const {
    if (now.w < 2 || now.d < 2) return -1000;
    const float gx = (x / now.width + 0.5F) * static_cast<float>(now.w - 1);
    const float gz = (z / now.depth + 0.5F) * static_cast<float>(now.d - 1);
    if (gx < 0 || gz < 0 || gx > now.w - 1 || gz > now.d - 1) return kAbyss;
    const int i = std::min(static_cast<int>(gx), now.w - 2), j = std::min(static_cast<int>(gz), now.d - 2);
    const float u = gx - static_cast<float>(i), v = gz - static_cast<float>(j);
    const float* p = &now.height[static_cast<size_t>(j) * now.w + i];
    const float b = p[1], c = p[now.w];
    if (u + v <= 1) return p[0] + u * (b - p[0]) + v * (c - p[0]);
    const float d = p[now.w + 1];
    return d + (1 - v) * (b - d) + (1 - u) * (c - d);
  }
  bool any() const { return now.w >= 2; }
  float halfX() const { return now.width / 2; }
  float halfZ() const { return now.depth / 2; }

  void load(const std::string& file) {
    L::Land next;
    if (!L::load(file, next)) return;
    const auto corners = static_cast<size_t>(std::max(next.w, 0)) * std::max(next.d, 0);
    if (next.w < 2 || next.d < 2 || next.height.size() != corners || next.path.size() != corners ||
        next.bare.size() != corners) {
      now = L::Land{};
      tiles.clear();  // no land in this scene
      return;
    }
    const bool same = next.w == now.w && next.d == now.d && next.width == now.width && next.depth == now.depth;
    const L::Land old = std::move(now);
    now = std::move(next);
    if (!same) tiles.clear();
    // Only the tiles a brush touched are made again.
    size_t t = 0;
    for (int j = 0; j < now.d - 1; j += kTile)
      for (int i = 0; i < now.w - 1; i += kTile, t++) {
        const int w = std::min(kTile, now.w - 1 - i), h = std::min(kTile, now.d - 1 - j);
        if (same && t < tiles.size()) {
          bool changed = false;
          for (int q = std::max(j - 1, 0); q <= std::min(j + h + 1, now.d - 1) && !changed; q++) {
            const int from = std::max(i - 1, 0), to = std::min(i + w + 1, now.w - 1);
            const size_t k = static_cast<size_t>(q) * now.w + from;
            changed = std::memcmp(&old.height[k], &now.height[k], sizeof(float) * (to - from + 1)) != 0;
          }
          if (!changed) continue;
        }
        makeTile(t, i, j, w, h);
      }
  }

  // Heights, grass, path and rock for the shaders, a texel a corner, or finer.
  void paint(const std::function<bool(float, float)>& covered) {
    if (!any()) {
      M::setGround(1, 1, {-100, 0, 0, 0});
      return;
    }
    const float cell = std::max(now.width / (now.w - 1), now.depth / (now.d - 1));
    const float across = std::max(now.width, now.depth) + cell;
    int n = std::max(now.w, now.d);
    while (n < 200) n *= 2;
    const float step = across / n;
    std::vector<float> map(static_cast<size_t>(n) * n * 4);
    for (int j = 0; j < n; j++)
      for (int i = 0; i < n; i++) {
        const float x = (i + 0.5F) * step - across / 2, z = (j + 0.5F) * step - across / 2;
        float* m = &map[(static_cast<size_t>(j) * n + i) * 4];
        const float h = at(x, z);
        // The rim is sunk, so the sea beyond the land is deep.
        if (h == kAbyss || i == 0 || j == 0 || i == n - 1 || j == n - 1) {
          m[0] = std::min(h, water - 20);
          continue;
        }
        const V3 up = normal(x, z);
        const float path = cornerValue(now.path, x, z), bare = cornerValue(now.bare, x, z);
        float grass = smooth(0.45F, 1.0F, h - water) * smooth(0.72F, 0.86F, up.y) * (1 - smooth(0.1F, 0.6F, path)) *
                      (1 - smooth(0.1F, 0.6F, bare));
        if (grass > 0 && covered(x, z)) grass = 0;
        m[0] = h, m[1] = grass, m[2] = path, m[3] = bare;
      }
    M::setGround(n, across, map);
  }

  void draw() const {
    for (const M::Draw& d : tiles) M::add(d);
  }

 private:
  static constexpr int kTile = 64;
  static constexpr float kAbyss = -1000;
  L::Land now;
  std::vector<M::Draw> tiles;

  float cornerValue(const std::vector<uint8_t>& v, float x, float z) const {
    const float gx = std::clamp((x / now.width + 0.5F) * (now.w - 1), 0.0F, now.w - 1.001F);
    const float gz = std::clamp((z / now.depth + 0.5F) * (now.d - 1), 0.0F, now.d - 1.001F);
    const int i = static_cast<int>(gx), j = static_cast<int>(gz);
    const uint8_t* p = &v[static_cast<size_t>(j) * now.w + i];
    return mix(mix(p[0], p[1], gx - i), mix(p[now.w], p[now.w + 1], gx - i), gz - j) / 255;
  }
  V3 cornerNormal(int i, int j) const {
    auto h = [&](int a, int b) {
      return now.height[static_cast<size_t>(std::clamp(b, 0, now.d - 1)) * now.w + std::clamp(a, 0, now.w - 1)];
    };
    const float cx = now.width / (now.w - 1), cz = now.depth / (now.d - 1);
    const V3 n{(h(i - 1, j) - h(i + 1, j)) / (2 * cx), 1, (h(i, j - 1) - h(i, j + 1)) / (2 * cz)};
    const float len = std::sqrt(n.x * n.x + 1 + n.z * n.z);
    return {n.x / len, 1 / len, n.z / len};
  }
  V3 normal(float x, float z) const {
    return cornerNormal(static_cast<int>(std::lround((x / now.width + 0.5F) * (now.w - 1))),
                        static_cast<int>(std::lround((z / now.depth + 0.5F) * (now.d - 1))));
  }

  void makeTile(size_t t, int ti, int tj, int w, int h) {
    const float white[3] = {1, 1, 1};
    M::Draw d = t < tiles.size() ? tiles[t] : M::Draw{};
    const float cell = now.width / (now.w - 1);
    int k = -1;
    for (int step : {1, 2, 4, 8}) {
      std::vector<int> ci, cj;
      for (int i = 0; i < w; i += step) ci.push_back(i);
      for (int j = 0; j < h; j += step) cj.push_back(j);
      ci.push_back(w), cj.push_back(h);
      const int nx = static_cast<int>(ci.size()), nz = static_cast<int>(cj.size());
      Shape s;
      // A skirt hangs from the edges, so no gap shows between two kinds of
      // tile, and the land has a side where it ends.
      for (int j = -1; j <= nz; j++)
        for (int i = -1; i <= nx; i++) {
          const int a = ti + ci[std::clamp(i, 0, nx - 1)], b = tj + cj[std::clamp(j, 0, nz - 1)];
          float y = now.height[static_cast<size_t>(b) * now.w + a];
          if (i < 0 || j < 0 || i == nx || j == nz) {
            y -= 0.5F + 1.5F * static_cast<float>(step) * cell;
            const bool rim = (i < 0 && a == 0) || (j < 0 && b == 0) || (i == nx && a == now.w - 1) || (j == nz && b == now.d - 1);
            if (rim) y = std::min(y, water - 4);
          }
          s.vert({(static_cast<float>(a) / (now.w - 1) - 0.5F) * now.width, y,
                  (static_cast<float>(b) / (now.d - 1) - 0.5F) * now.depth},
                 cornerNormal(a, b), 0, 0, white);
        }
      for (int j = 0; j <= nz; j++)
        for (int i = 0; i <= nx; i++) {
          const uint32_t a = j * (nx + 2) + i, b = a + 1, c = a + nx + 2, e = c + 1;
          for (uint32_t q : {a, c, b, b, c, e}) s.i.push_back(q);
        }
      int& mesh = k < 0 ? d.mesh : d.lod[k].mesh;
      if (mesh < 0) mesh = M::makeMesh(s.v, s.i);
      else M::setMesh(mesh, s.v, s.i);
      if (k >= 0) d.lod[k].from = (k == 0 ? 90.0F : k == 1 ? 190.0F : 380.0F) * std::max(1.0F, cell);
      k++;
    }
    d.material = M::Material::Terrain;
    d.shadow = false;
    if (t < tiles.size()) return;
    d.instances = M::makeInstances({place(0, 0, 0, 0, 1)});
    tiles.push_back(d);
  }
};

// ------------------------------------------------------------- the things

struct Kind {  // one model, on the graphics card
  L::Piece piece;
  std::vector<M::Draw> parts;
  int group = -1;
  std::vector<M::Instance> where;
};
struct Block {  // a solid box of one placed thing
  float back[12];  // world -> model, the top three rows
  L::Solid box;
  float up;  // model height -> world height
  float base;
  float x, z, reach;
};

class World {
 public:
  Ground land;
  std::vector<float> lamps;
  std::vector<Block> blocks;

  void update() {
    if (control->water != land.water || !started) land.water = control->water, seenLand = 0, waterMoved = true;
    const uint32_t l = control->land, t = control->things;
    bool repaint = false;
    if (l != seenLand || waterMoved) {
      seenLand = l;
      waterMoved = false;
      land.load(folder + "/land.bin");
      makeWater();
      repaint = true;
    }
    if (t != seenThings) {
      seenThings = t;
      loadThings();
      settled = 0;
    } else if (settled >= 0 && ++settled > 12) {
      // Grass keeps out of houses; worked out again once a move has ended.
      repaint = true;
    }
    if (!started) repaint = true;
    if (repaint) {
      land.paint([&](float x, float z) { return covered(x, z); });
      settled = -1;
    }
    started = true;
  }

  void draw() const {
    land.draw();
    for (const auto& k : kinds)
      if (!k.second.where.empty())
        for (const M::Draw& d : k.second.parts) M::add(d);
    if (sea.mesh >= 0) M::add(sea);
  }

  // The highest thing to stand on at (x, z) for feet at height y, and whether
  // a body there would be stuck in something.
  float floorAt(float x, float z, float y) const {
    float h = land.at(x, z);
    for (const Block& b : blocks) {
      if (!over(b, x, z, y, 0)) continue;
      const float top = b.base + b.box.hi[1] * b.up;
      if (top <= y + 0.5F) h = std::max(h, top);
    }
    return h;
  }
  bool blocked(float x, float z, float y, float pad) const {
    for (const Block& b : blocks)
      if (over(b, x, z, y, pad) && b.base + b.box.hi[1] * b.up > y + 0.5F && b.base + b.box.lo[1] * b.up < y + 1.7F)
        return true;
    return false;
  }

  // What the logic blocks made of a thing since the walk began.
  struct Change {
    float m[16], tint[3];
    bool shown = true, tinted = false;
  };
  std::map<std::string, Change> changes;                // by the thing's name
  std::vector<std::pair<std::string, Change>> copies;  // and the name of what it copies

 private:
  L::Things all;
  std::vector<std::string> names;  // of all.list
  std::map<std::string, Kind> kinds;
  std::map<std::string, int> textures;
  uint32_t seenLand = 0, seenThings = 0;
  int settled = -1;
  bool started = false, waterMoved = false;
  M::Draw sea;

  static bool over(const Block& b, float x, float z, float y, float pad) {
    if (std::fabs(x - b.x) > b.reach + pad || std::fabs(z - b.z) > b.reach + pad) return false;
    const float* r = b.back;
    const float px = r[0] * x + r[1] * y + r[2] * z + r[3], pz = r[8] * x + r[9] * y + r[10] * z + r[11];
    const float gx = pad * std::sqrt(r[0] * r[0] + r[2] * r[2]), gz = pad * std::sqrt(r[8] * r[8] + r[10] * r[10]);
    return px > b.box.lo[0] - gx && px < b.box.hi[0] + gx && pz > b.box.lo[2] - gz && pz < b.box.hi[2] + gz;
  }
  bool covered(float x, float z) const {
    const float y = land.at(x, z);
    for (const Block& b : blocks)
      if (over(b, x, z, y, 0.5F) && b.base + b.box.lo[1] * b.up < y + 0.3F && b.base + b.box.hi[1] * b.up > y) return true;
    return false;
  }

  void makeWater() {
    const float r = 4000;
    const float white[3] = {1, 1, 1};
    Shape w;
    for (int k = 0; k < 4; k++) w.vert({k == 1 || k == 2 ? r : -r, land.water, k > 1 ? r : -r}, {0, 1, 0}, 0, 0, white);
    for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) w.i.push_back(k);
    if (sea.mesh >= 0) {
      M::setMesh(sea.mesh, w.v, w.i);
      return;
    }
    sea.mesh = M::makeMesh(w.v, w.i);
    sea.instances = M::makeInstances({place(0, 0, 0, 0, 1)});
    sea.material = M::Material::Water;
    sea.shadow = false;
  }

  int texture(const std::string& file) {
    if (file.empty()) return -1;
    const auto known = textures.find(file);
    if (known != textures.end()) return known->second;
    int w = 0, h = 0, n = 0, id = -1;
    if (unsigned char* px = stbi_load(file.c_str(), &w, &h, &n, 4)) {
      id = M::makeTexture(w, h, px);
      stbi_image_free(px);
    } else {
      std::printf("modernview: cannot read the picture %s\n", file.c_str());
    }
    return textures[file] = id;
  }

  Kind& kind(const std::string& file) {
    const auto known = kinds.find(file);
    if (known != kinds.end()) return known->second;
    Kind& k = kinds[file];
    if (!L::load(file, k.piece)) std::printf("modernview: cannot read the model %s\n", file.c_str());
    k.group = M::makeInstances({});
    std::vector<M::Vertex> v;
    for (L::Part& p : k.piece.parts) {
      M::Draw d;
      d.instances = k.group;
      d.material = static_cast<M::Material>(p.material);
      d.shadow = p.shadow != 0;
      d.wind = p.wind, d.gone = p.gone;
      d.texture = texture(p.texture);
      for (size_t n = 0; n < p.levels.size() && n < 4; n++) {
        L::Level& l = p.levels[n];
        if (l.i.empty()) continue;
        v.resize(l.v.size());
        std::memcpy(v.data(), l.v.data(), l.v.size() * sizeof(L::Vertex));
        const int mesh = M::makeMesh(v, l.i);
        if (n == 0) d.mesh = mesh;
        else d.lod[n - 1].mesh = mesh, d.lod[n - 1].from = l.from;
      }
      if (d.mesh >= 0) k.parts.push_back(d);
      p.levels.clear();  // the graphics card has it now
    }
    return k;
  }

  void loadThings() {
    if (!L::load(folder + "/things.bin", all)) return;
    names.clear();
    std::ifstream f(folder + "/names.txt");
    for (std::string n; std::getline(f, n);) names.push_back(n);
    if (names.size() != all.list.size()) names.assign(all.list.size(), "");
    placeThings();
  }

 public:
  void placeThings() {
    for (auto& k : kinds) k.second.where.clear();
    lamps.clear(), blocks.clear();
    std::vector<L::Thing> now;
    std::map<std::string, const L::Thing*> first;
    for (size_t n = 0; n < all.list.size(); n++) {
      first.try_emplace(names[n], &all.list[n]);
      const auto c = changes.find(names[n]);
      if (c == changes.end()) now.push_back(all.list[n]);
      else if (c->second.shown) now.push_back(changed(all.list[n], c->second));
    }
    for (const auto& [of, c] : copies)
      if (const auto t = first.find(of); t != first.end() && c.shown) now.push_back(changed(*t->second, c));
    for (const L::Thing& t : now) {
      Kind& k = kind(t.file);
      M::Instance in{};
      const float* m = t.m;
      for (int r = 0; r < 3; r++)
        for (int c = 0; c < 4; c++) in.rows[r * 4 + c] = m[c * 4 + r];
      for (int c = 0; c < 3; c++) in.tint[c] = t.tint[c];
      in.tint[3] = 1;
      k.where.push_back(in);
      const float* q = in.rows;
      const float big = std::max({std::hypot(q[0], q[4], q[8]), std::hypot(q[1], q[5], q[9]), std::hypot(q[2], q[6], q[10])});
      for (const L::Lamp& l : k.piece.lamps) {
        for (int r = 0; r < 3; r++) lamps.push_back(q[r * 4] * l.at[0] + q[r * 4 + 1] * l.at[1] + q[r * 4 + 2] * l.at[2] + q[r * 4 + 3]);
        lamps.push_back(l.reach * big);
      }
      if (!t.solid) continue;
      Block b;
      if (!invert(q, b.back)) continue;
      b.up = q[5], b.base = q[7];
      auto add = [&](const L::Solid& s) {
        b.box = s;
        const float far = std::max({std::fabs(s.lo[0]), std::fabs(s.hi[0]), std::fabs(s.lo[2]), std::fabs(s.hi[2])});
        const float tall = std::max(std::fabs(s.lo[1]), std::fabs(s.hi[1]));
        b.x = q[3], b.z = q[11], b.reach = (far * 1.415F + (std::fabs(q[1]) + std::fabs(q[9]) > 0.01F ? tall : 0)) * big;
        blocks.push_back(b);
      };
      if (k.piece.solids.empty()) {
        L::Solid whole;
        std::memcpy(whole.lo, k.piece.lo, 12), std::memcpy(whole.hi, k.piece.hi, 12);
        add(whole);
      }
      for (const L::Solid& s : k.piece.solids) add(s);
    }
    for (const L::Lamp& l : all.lamps)
      for (float f : {l.at[0], l.at[1], l.at[2], l.reach}) lamps.push_back(f);
    for (auto& k : kinds) M::setInstances(k.second.group, k.second.where);
  }

 private:
  static L::Thing changed(L::Thing t, const Change& c) {
    std::memcpy(t.m, c.m, sizeof(t.m));
    if (c.tinted) std::memcpy(t.tint, c.tint, sizeof(t.tint));
    return t;
  }
  static bool invert(const float* a, float* o) {
    const float c0 = a[5] * a[10] - a[6] * a[9], c1 = a[6] * a[8] - a[4] * a[10], c2 = a[4] * a[9] - a[5] * a[8];
    const float det = a[0] * c0 + a[1] * c1 + a[2] * c2;
    if (std::fabs(det) < 1e-9F) return false;
    const float d = 1 / det;
    o[0] = c0 * d, o[1] = (a[2] * a[9] - a[1] * a[10]) * d, o[2] = (a[1] * a[6] - a[2] * a[5]) * d;
    o[4] = c1 * d, o[5] = (a[0] * a[10] - a[2] * a[8]) * d, o[6] = (a[2] * a[4] - a[0] * a[6]) * d;
    o[8] = c2 * d, o[9] = (a[1] * a[8] - a[0] * a[9]) * d, o[10] = (a[0] * a[5] - a[1] * a[4]) * d;
    for (int r = 0; r < 3; r++) o[r * 4 + 3] = -(o[r * 4] * a[3] + o[r * 4 + 1] * a[7] + o[r * 4 + 2] * a[11]);
    return true;
  }
};

#ifdef WITH_LOGIC
#include "blocks.hpp"
#endif

// ------------------------------------------------------------- the program

class Viewer : public Tyra::Game {
 public:
  explicit Viewer(Tyra::Engine* e) : engine(e), parent(getppid()) {}

  void init() override {
    world.update();
    if (const char* s = std::getenv("MODERNVIEW_ORBIT")) {
      fixed = std::sscanf(s, "%f,%f,%f,%f,%f,%f", eye, eye + 1, eye + 2, eye + 3, eye + 4, eye + 5) == 6;
    } else if (const char* w = std::getenv("MODERNVIEW_WALK")) {
      walking = true;
      std::sscanf(w, "%f,%f,%f", &x, &z, &camYaw);
      face = camYaw;
      hero.load();
      heroAt = M::makeInstances({place(0, 0, 0, 0, 1)});
      // The nearest dry spot outside the houses; a bridge or a dock will do.
      const float x0 = x, z0 = z;
      for (int k = 0; k < 4000; k++) {
        const float r = 0.25F * std::sqrt(static_cast<float>(k)), a = static_cast<float>(k) * 2.4F;
        x = x0 + r * std::cos(a), z = z0 + r * std::sin(a);
        const float ground = world.land.at(x, z);
        y = world.floorAt(x, z, ground < world.land.water ? 1000 : ground);
        if (y > world.land.water - 0.3F && !world.blocked(x, z, y, 0.35F)) break;
      }
      // A quick tap of a key counts even when frames are slow.
      glfwSetInputMode(Tyra::Platform::Pc::window(), GLFW_STICKY_KEYS, GLFW_TRUE);
    }
#ifdef WITH_LOGIC
    if (walking) {
      blocks.emplace(world);
      blocks->me = {x, y, z};
      if (!blocks->start(folder + "/logic")) blocks.reset();
      if (const char* t = std::getenv("MODERNVIEW_TOUR")) tour = t;
    }
#endif
    last = glfwGetTime();
  }

  void loop() override {
    if (!walking && !fixed) {
      waitForWork();
      Tyra::Platform::Pc::hiddenSize(std::clamp(control->width, 16, L::kMaxWidth),
                                     std::clamp(control->height, 16, L::kMaxHeight));
    }
    if (walking && getppid() != parent) std::_Exit(0);  // the editor has gone
    const uint32_t picture = control->want;
    world.update();
    const double now = glfwGetTime();
    const float dt = std::getenv("TYRA_PC_SCREENSHOT") ? 1 / 30.0F : std::clamp(static_cast<float>(now - last), 0.001F, 0.05F);
    last = now;
    time += dt;

    M::Scene s;
    s.time = time;
    s.water = world.land.water;
    s.hour = control->hour;
    s.lamps = world.lamps;
    s.grassBlades = static_cast<int>(160000 * control->grass);
    s.renderScale = 0, s.targetMs = 13, s.leastScale = s.leastBraced = 0.5F;
    if (walking) {
      walk(dt, s);
    } else {
      const float* e = fixed ? eye : control->eye;
      const float* a = fixed ? eye + 3 : control->look;
      std::memcpy(s.eye, e, 12), std::memcpy(s.look, a, 12);
      s.fovY = control->fovY > 0.05F ? control->fovY : 0.9F;
      // Grass and lamps gather where the camera looks at the ground, not
      // under a camera high in the air.
      const V3 to{a[0] - e[0], a[1] - e[1], a[2] - e[2]};
      const float len = std::max(std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z), 0.01F);
      float far = std::min(len, 200.0F);
      for (float q = 0; q < far; q += 0.5F)
        if (e[1] + to.y / len * q < world.land.at(e[0] + to.x / len * q, e[2] + to.z / len * q)) far = q;
      const float ahead = std::max(far - 25, 0.0F);  // the near side matters most
      s.player[0] = e[0] + to.x / len * ahead;
      s.player[2] = e[2] + to.z / len * ahead;
      s.player[1] = std::max(world.land.at(s.player[0], s.player[2]), -50.0F);
      s.grassRadius = std::clamp(35 + len * 0.35F, 45.0F, 90.0F);
    }
    world.draw();

    static Tyra::Vec4 from(0, 0, 10), at(0, 0, 0);
    engine->renderer.beginFrame(Tyra::CameraInfo3D(&from, &at));
    M::render(s);
    engine->renderer.endFrame();

    if (!walking && !fixed) handOver(picture);
  }

 private:
  Tyra::Engine* engine;
  pid_t parent;
  World world;
  bool walking = false, fixed = false;
  float eye[6] = {0, 10, 20, 0, 0, 0};
  double last = 0;
  float time = 0;
  std::vector<unsigned char> rows;
  // walking
  Hero hero;
  int heroAt = -1;
  float x = 0, y = 0, z = 0, face = 0, speed = 0, rise = 0, stride = 0;
  float camYaw = 0, camPitch = 0.16F, camDist = 4.6F;
  bool onFloor = true, mouseHeld = false;
  int mouseSettle = 15;
  double mx = 0, my = 0;

  // Nothing is drawn until the editor wants a new picture. The editor ending,
  // in whatever way, ends this program.
  void waitForWork() {
    while (control->want == control->done) {
      if (control->quit || getppid() != parent) std::_Exit(0);
      usleep(1000);
    }
    if (control->quit || getppid() != parent) std::_Exit(0);
  }
  void handOver(uint32_t picture) {
    int w = 0, h = 0;
    Tyra::Platform::Pc::Vk::frameSize(&w, &h);
    const size_t row = static_cast<size_t>(w) * 4;
    rows.resize(row * h);
    Tyra::Platform::Pc::grabFrame(rows.data());
    const int slot = static_cast<int>(picture & 1);
    unsigned char* out = reinterpret_cast<unsigned char*>(control) + L::kPictureAt + slot * L::kPictureBytes;
    for (int q = 0; q < h; q++) std::memcpy(out + row * (h - 1 - q), &rows[row * q], row);
    control->madeWidth[slot] = w, control->madeHeight[slot] = h;
    control->cardMs = M::stats().cardMs;
    control->triangles = static_cast<uint32_t>(M::stats().triangles);
    control->done = picture;
  }

  bool canStand(float px, float pz) const {
    if (std::fabs(px) > world.land.halfX() - 1 || std::fabs(pz) > world.land.halfZ() - 1) return false;
    if (world.blocked(px, pz, y, 0.3F)) return false;
    const float to = world.floorAt(px, pz, y);
    return to > world.land.water - 1.0F && to - y < 0.5F;
  }
  void move(float dx, float dz) {
    if (canStand(x + dx, z + dz)) x += dx, z += dz;
    else if (canStand(x + dx, z)) x += dx;
    else if (canStand(x, z + dz)) z += dz;
    else speed *= 0.5F;
  }

  void walk(float dt, M::Scene& s) {
    GLFWwindow* win = Tyra::Platform::Pc::window();
    auto down = [&](int k) { return glfwGetKey(win, k) == GLFW_PRESS; };
    if (!mouseHeld) {
      glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
      glfwGetCursorPos(win, &mx, &my);
      mouseHeld = true;
    }
    double nx, ny;
    glfwGetCursorPos(win, &nx, &ny);
    // Taking hold of the mouse moves it once; that is not the player looking.
    if (mouseSettle > 0) mouseSettle--, mx = nx, my = ny;
    camYaw -= static_cast<float>(nx - mx) * 0.0026F;
    camPitch += static_cast<float>(ny - my) * 0.0022F;
    mx = nx, my = ny;
    auto stick = [](int v) { const float f = (v - 127) / 127.5F; return std::fabs(f) < 0.18F ? 0.0F : f; };
    const auto& r = engine->pad.getRightJoyPad();
    camYaw -= stick(r.h) * 2.6F * dt;
    camPitch = std::clamp(camPitch + stick(r.v) * 1.8F * dt, -0.35F, 1.25F);
    const auto& l = engine->pad.getLeftJoyPad();
    const float sx = stick(l.h), sy = -stick(l.v), amount = std::min(1.0F, std::hypot(sx, sy));
    const bool run = down(GLFW_KEY_LEFT_SHIFT) || engine->pad.getPressed().R1;
    if (amount > 0.05F) {
      const float turn = std::remainder(camYaw + std::atan2(-sx, sy) - face, 2 * kPi);
      face += turn * std::min(1.0F, 12 * dt);
      speed += (amount * (run ? 6.2F : 2.3F) - speed) * std::min(1.0F, 8 * dt);
    } else {
      speed += (0 - speed) * std::min(1.0F, 10 * dt);
    }
    move(std::sin(face) * speed * dt, std::cos(face) * speed * dt);

    const float floor = world.floorAt(x, z, y);
    if (onFloor && (down(GLFW_KEY_SPACE) || engine->pad.getClicked().Cross)) rise = 5.4F, onFloor = false;
    if (onFloor && floor < y - 0.6F) rise = 0, onFloor = false;  // walked off an edge
    if (onFloor) {
      y = floor;
    } else {
      rise -= 14 * dt;
      y += rise * dt;
      if (y <= floor) y = floor, rise = 0, onFloor = true;
    }
    stride += dt * std::max(speed, 0.0F) / 1.45F * (run ? 0.72F : 1.0F);
    M::Draw d;
    d.mesh = hero.mesh, d.texture = hero.texture, d.instances = heroAt;
    if (hero.loaded) {
      const auto j = hero.pose(stride, std::clamp(speed / 1.8F, 0.0F, 1.0F));
      d.skin = M::addSkin(j.data(), static_cast<int>(j.size() / 16));
    }
    M::moveInstance(heroAt, 0, place(x, y, z, face, hero.loaded ? hero.scale : 1));
    M::add(d);

    const float side = 0.45F, lx = x - std::cos(camYaw) * side, lz = z + std::sin(camYaw) * side, ly = y + 1.45F;
    float far = 4.6F;
    for (float q = 0.6F; q <= 4.6F; q += 0.2F) {
      const float ex = lx - std::sin(camYaw) * std::cos(camPitch) * q, ez = lz - std::cos(camYaw) * std::cos(camPitch) * q;
      const float ey = ly + std::sin(camPitch) * q;
      if (ey < world.land.at(ex, ez) + 0.25F || world.blocked(ex, ez, ey - 0.6F, 0.15F)) {
        far = std::max(q - 0.25F, 0.6F);
        break;
      }
    }
    camDist += (far - camDist) * (far < camDist ? 1.0F : std::min(1.0F, 4 * dt));
    s.eye[0] = lx - std::sin(camYaw) * std::cos(camPitch) * camDist;
    s.eye[1] = ly + std::sin(camPitch) * camDist;
    s.eye[2] = lz - std::cos(camYaw) * std::cos(camPitch) * camDist;
    s.look[0] = lx, s.look[1] = ly, s.look[2] = lz;
    s.player[0] = x, s.player[1] = y, s.player[2] = z;
#ifdef WITH_LOGIC
    runBlocks(dt);
#endif
  }

#ifdef WITH_LOGIC
  std::optional<Blocks> blocks;
  bool eWas = false;
  std::string tour;  // tests: "go part-a;use generator;wait;shot"

  bool padButton(const std::string& n, bool fresh) const {
    const Tyra::PadButtons& b = fresh ? engine->pad.getClicked() : engine->pad.getPressed();
    static const std::map<std::string, u8 Tyra::PadButtons::*> k = {
        {"Cross", &Tyra::PadButtons::Cross}, {"Square", &Tyra::PadButtons::Square}, {"Triangle", &Tyra::PadButtons::Triangle},
        {"Circle", &Tyra::PadButtons::Circle}, {"DpadUp", &Tyra::PadButtons::DpadUp}, {"DpadDown", &Tyra::PadButtons::DpadDown},
        {"DpadLeft", &Tyra::PadButtons::DpadLeft}, {"DpadRight", &Tyra::PadButtons::DpadRight}, {"L1", &Tyra::PadButtons::L1},
        {"L2", &Tyra::PadButtons::L2}, {"L3", &Tyra::PadButtons::L3}, {"R1", &Tyra::PadButtons::R1}, {"R2", &Tyra::PadButtons::R2},
        {"R3", &Tyra::PadButtons::R3}, {"Start", &Tyra::PadButtons::Start}, {"Select", &Tyra::PadButtons::Select}};
    const auto f = k.find(n);
    return f != k.end() && b.*(f->second);
  }

  void runBlocks(float dt) {
    if (!blocks) return;
    blocks->button = [this](const std::string& n, bool fresh) { return padButton(n, fresh); };
    blocks->me = {x, y, z}, blocks->lookYaw = face;
    const bool e = blocks->listen(GLFW_KEY_E) || engine->pad.getPressed().Square;
    const bool use = e && !eWas;
    eWas = e;
    blocks->step(dt, use);
    if (!tour.empty()) nextStop();
    if (blocks->moved) {
      x = static_cast<float>(blocks->me.x), z = static_cast<float>(blocks->me.z);
      y = world.floorAt(x, z, static_cast<float>(blocks->me.y));
      blocks->moved = false;
    }
    if (blocks->missing() && blocks->note.empty()) blocks->note = "These blocks do nothing here yet: " + blocks->missingNames();
    int w = 1280, h = 720;
    glfwGetFramebufferSize(Tyra::Platform::Pc::window(), &w, &h);
    blocks->draw(static_cast<float>(w), static_cast<float>(h));
  }

  // The next stop of a test's tour, one a picture.
  void nextStop() {
    const size_t end = std::min(tour.find(';'), tour.size());
    const std::string stop = tour.substr(0, end);
    tour.erase(0, std::min(end + 1, tour.size()));
    const std::string what = stop.substr(0, stop.find(' ')), name = what.size() < stop.size() ? stop.substr(what.size() + 1) : "";
    if (what == "fact") std::printf("tour: %s = %g\n", name.c_str(), blocks->fact(name));
    const rpg::logic::Ref r = blocks->find(name);
    if ((what == "go" || what == "use") && r < 0) std::printf("tour: there is no %s\n", name.c_str());
    if (what == "go" && r >= 0) x = static_cast<float>(blocks->where(r).x), z = static_cast<float>(blocks->where(r).z);
    if (what == "use" && r >= 0) {
      // Beside it, looking at it, as a player would stand.
      const auto at = blocks->where(r);
      const auto size = blocks->size(r);
      blocks->me = {at.x, y, at.z + std::fabs(size.z) / 2 + 1};
      blocks->lookYaw = kPi;
      blocks->step(1 / 60.0, true);
      if (blocks->canUse != name) std::printf("tour: E would use \"%s\", not %s\n", blocks->canUse.c_str(), name.c_str());
      x = static_cast<float>(blocks->me.x), z = static_cast<float>(blocks->me.z), face = camYaw = kPi;
    }
    if (what == "end") blocks->report(), std::fflush(stdout), std::_Exit(0);
  }
#endif
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2 || (folder = argv[1], !openControl())) {
    std::printf("tyra-pc-modernview is started by the TyraX Omni editor (View > Modern look).\n");
    return 2;
  }
  // Between pictures it waits for the editor, which can be hours: that is not
  // the freeze the watchdog looks for (docs/pc-target.md).
  if (!std::getenv("MODERNVIEW_WALK")) setenv("TYRA_PC_PATIENCE", "0", 0);
  Tyra::EngineOptions options;
  options.showBanner = false;  // the editor is waiting
  Tyra::Engine engine(options);
  Viewer game(&engine);
  engine.run(&game);
  return 0;
}
