/*
 * modern_link - what the editor (src/modernview.cpp) and the modern viewer
 * (tyra-pc-modernview) tell each other. The two are separate programs: the
 * editor draws with OpenGL and is built for the PC, the viewer is a PC game
 * built on the engine's Vulkan backend.
 *
 * They share one folder in memory. The editor writes the world there as files,
 * whole and renamed into place, and counts them up in `Control`; the viewer
 * draws the view Control asks for and leaves the picture behind it. Both sides
 * must come from the same build: kVersion guards that.
 *
 * Metres, Y up, column-major matrices. No engine or editor headers here.
 */
#pragma once

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace modernlink {

constexpr uint32_t kVersion = 1;
constexpr int kMaxWidth = 3840, kMaxHeight = 2160;

// The mapped file "control": this, then two pictures (RGBA8, bottom row first,
// as OpenGL likes them). One is read while the next is drawn.
struct Control {
  uint32_t version;
  // editor -> viewer
  std::atomic<uint32_t> want;  // counts up: draw picture number `want`
  std::atomic<uint32_t> land, things;  // count up when those files change
  std::atomic<uint32_t> quit;
  int32_t width, height;
  float eye[3], look[3], fovY;
  float hour, water, grass;  // grass: 0 none .. 1 full
  // viewer -> editor
  std::atomic<uint32_t> done;  // the last finished picture
  int32_t madeWidth[2], madeHeight[2];
  float cardMs;
  uint32_t triangles;
};
constexpr size_t kPictureAt = 4096;
constexpr size_t kPictureBytes = static_cast<size_t>(kMaxWidth) * kMaxHeight * 4;
constexpr size_t kControlBytes = kPictureAt + 2 * kPictureBytes;

struct Vertex {  // the same bytes as Platform::Modern::Vertex
  float pos[3], normal[3], uv[2];
  uint8_t color[4], joints[4], weights[4];
};
struct Level {  // the shape from this distance on
  float from = 0;
  std::vector<Vertex> v;
  std::vector<uint32_t> i;
};
struct Part {
  int32_t material = 0;  // Platform::Modern::Material
  int32_t shadow = 1;
  float wind = 0, gone = 0;
  std::string texture;  // a picture file, or empty
  std::vector<Level> levels;
};
// A box that stops the walking character, or that they stand on.
struct Solid {
  float lo[3], hi[3];
};
struct Lamp {
  float at[3], reach;
};
// One model. A "<model>.modern" file beside an .obj is one of these too, and
// is then shown instead of the .obj.
struct Piece {
  std::vector<Part> parts;
  std::vector<Solid> solids;
  std::vector<Lamp> lamps;
  float lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
};
struct Land {
  int32_t w = 0, d = 0;  // corners each way
  float width = 0, depth = 0;
  std::vector<float> height;
  std::vector<uint8_t> path, bare;  // 0..255 a corner
};
struct Thing {
  std::string file;  // a Piece
  float m[16];
  float tint[3];
  uint32_t solid;
};
struct Things {
  std::vector<Thing> list;
  std::vector<Lamp> lamps;
};

// ---- files: one walk over the fields, for reading and for writing
struct File {
  std::FILE* f;
  bool writing, ok = true;
  void raw(void* p, size_t n) {
    if (!ok || !n) return;
    ok = (writing ? std::fwrite(p, 1, n, f) : std::fread(p, 1, n, f)) == n;
  }
  template <class T>
  void one(T& t) {
    raw(&t, sizeof(T));
  }
  template <class T>
  uint32_t count(std::vector<T>& v) {
    auto n = static_cast<uint32_t>(v.size());
    one(n);
    if (n > (1u << 28)) ok = false;
    if (!writing && ok) v.resize(n);
    return ok ? n : 0;
  }
  template <class T>
  void plain(std::vector<T>& v) {
    const size_t n = count(v);
    raw(v.data(), n * sizeof(T));
  }
  void text(std::string& s) {
    std::vector<char> c(s.begin(), s.end());
    plain(c);
    if (!writing) s.assign(c.begin(), c.end());
  }
  void item(Piece& p) {
    for (uint32_t k = 0, n = count(p.parts); k < n && ok; k++) {
      Part& q = p.parts[k];
      one(q.material), one(q.shadow), one(q.wind), one(q.gone);
      text(q.texture);
      for (uint32_t j = 0, m = count(q.levels); j < m && ok; j++)
        one(q.levels[j].from), plain(q.levels[j].v), plain(q.levels[j].i);
    }
    plain(p.solids), plain(p.lamps);
    one(p.lo), one(p.hi);
  }
  void item(Land& l) {
    one(l.w), one(l.d), one(l.width), one(l.depth);
    plain(l.height), plain(l.path), plain(l.bare);
  }
  void item(Things& t) {
    for (uint32_t k = 0, n = count(t.list); k < n && ok; k++) {
      Thing& q = t.list[k];
      text(q.file);
      one(q.m), one(q.tint), one(q.solid);
    }
    plain(t.lamps);
  }
};
template <class T>
bool load(const std::string& path, T& out) {
  File f{std::fopen(path.c_str(), "rb"), false};
  if (!f.f) return false;
  uint32_t v = 0;
  f.one(v);
  out = T{};
  if (v == kVersion) f.item(out);
  std::fclose(f.f);
  return f.ok && v == kVersion;
}
/** Whole or not at all: written beside, then renamed over. */
template <class T>
bool save(const std::string& path, T& in) {
  const std::string half = path + ".part";
  File f{std::fopen(half.c_str(), "wb"), true};
  if (!f.f) return false;
  uint32_t v = kVersion;
  f.one(v);
  f.item(in);
  const bool closed = std::fclose(f.f) == 0;
  return f.ok && closed && std::rename(half.c_str(), path.c_str()) == 0;
}
inline void measure(Piece& p) {
  bool first = true;
  for (const Part& q : p.parts)
    for (const Level& l : q.levels)
      for (const Vertex& v : l.v) {
        for (int k = 0; k < 3; k++) {
          if (first || v.pos[k] < p.lo[k]) p.lo[k] = v.pos[k];
          if (first || v.pos[k] > p.hi[k]) p.hi[k] = v.pos[k];
        }
        first = false;
      }
}

}  // namespace modernlink
