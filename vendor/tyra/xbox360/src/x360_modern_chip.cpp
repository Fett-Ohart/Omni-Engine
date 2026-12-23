/*
# TyraX Xbox 360 target - the modern look on Xenos: what the PS3's
# ps3_modern.cpp asks of its graphics chip (modern/rsx/rsx.h and
# ../ps3/src/ps3_gpu.hpp), done with xsdk (docs/xbox360-target.md, "The Modern
# look").
# Licensed under Apache License 2.0
#
# What the 360's chip likes differently:
#  - values for the pixel programs live in registers, not in the program: each
#    use of a program (told apart by its offset) keeps a copy here, sent when
#    it is drawn with;
#  - a vertex program is made for one layout of the vertices and one pixel
#    program: another copy for each that comes up;
#  - pictures are drawn in the chip's 10 MB of fast memory. All start at its
#    front, so whoever leaves one has it copied out into the memory it names;
#    the frame's depth lies behind and stays;
#  - graphics memory takes whole words and is slow to read, so what is written
#    for one picture is put together in ordinary memory first.
*/

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "omni_spu.h"
#include "ps3_gpu.hpp"
#include "ps3_large.hpp"
#include "ps3_spu.hpp"
#include "x360_gpu.hpp"
#include "x360_modern_programs.hpp"

extern "C" size_t tyraX360FreeRamBytes(void);
extern "C" size_t tyraPs3FreeRamBytes(void) { return tyraX360FreeRamBytes(); }

u64 sysGetSystemTime() {
  return static_cast<u64>(__builtin_ppc_get_timebase()) * 1000 / 49875;
}

namespace TyraPs3 {
namespace {

constexpr float kMegabyte = 1024.0F * 1024.0F;
constexpr u32 kAll = 0x20000000;  // all of the console's memory
// The frame's colours and depth, as addresses no memory has.
constexpr u32 kFrameColor = 0x7FFF0000, kFrameDepth = 0x7FFF8000;

u32 bits(volatile const void* p) {
  return static_cast<u32>(reinterpret_cast<uintptr_t>(p));
}

// ------------------------------------------------------------ graphics memory

// Taken from the system in blocks, as it gives out no less than 64 KB. What is
// as large as a block has one of its own.
constexpr u32 kBlock = 4 * 1024 * 1024;
struct Block {
  volatile uint32_t* memory;
  u32 address, size;
  std::map<u32, u32> open;  // free pieces: where, how many bytes
};
struct Piece {
  u8* memory;
  u32 size;
  Block* block;
};
std::vector<std::unique_ptr<Block>> blocks;
std::map<u32, Piece> pieces;  // by address
std::mutex roomLock;
std::unordered_set<u32> drawnInto;  // pieces that are pictures the chip fills
bool fresh = false;  // some was given out: the chip may remember what was there
u32 usedRoom = 0;

const Piece* pieceAt(u32 address, u32* start = nullptr) {
  auto it = pieces.upper_bound(address);
  if (it == pieces.begin()) return nullptr;
  --it;
  if (address - it->first >= it->second.size) return nullptr;
  if (start) *start = it->first;
  return &it->second;
}

void takeFrom(Block& b, std::map<u32, u32>::iterator at, u32 from, u32 bytes) {
  const u32 start = at->first, size = at->second;
  b.open.erase(at);
  if (from > start) b.open[start] = from - start;
  if (start + size > from + bytes) b.open[from + bytes] = start + size - from - bytes;
}

// ----------------------------------------------------- what one picture brings

// stream(): kept in ordinary memory until the next draw.
struct Waiting {
  const u8* from;
  void* to;
  u32 bytes;
};
struct Given {
  u32 address, bytes;
  u8* memory;
};
constexpr u32 kPage = 1024 * 1024;
std::vector<std::unique_ptr<u8[]>> pages;
std::vector<std::unique_ptr<u8[]>> largePages;
u32 pageNow = 0, pageUsed = 0;
std::vector<Waiting> waitingPieces;
std::vector<Given> givenNow;  // rising addresses

// ------------------------------------------------------------------- programs

struct Named {
  char name[24];
  rsxProgramConst found;
  bool there;
};
struct Vertex {
  const TyraX360::ModernProgram* built = nullptr;
  XsdkShader shader;  // asked for names only
  std::vector<std::unique_ptr<Named>> names;
};
struct Pixel {
  const TyraX360::ModernProgram* built = nullptr;
  XsdkShader shader;
  std::vector<std::unique_ptr<Named>> names;
};
struct Values {
  std::vector<std::pair<u32, std::array<float, 4>>> own;  // by register
};
struct Variant {
  XsdkShader shader;
  bool fine = false;
};
std::unordered_map<const void*, Vertex> vertexPrograms;
std::unordered_map<const void*, Pixel> pixelPrograms;
std::unordered_map<u32, Values> values;
std::unordered_map<u64, Variant> variants;

[[noreturn]] void stop(const char* what, u32 status) {
  std::printf("TyraX 360: the modern look: %s (0x%08X)\n", what, status);
  std::fflush(stdout);
  std::exit(1);
}
template <class P>
P& loaded(std::unordered_map<const void*, P>& all, const void* object) {
  P& p = all[object];
  if (p.built) return p;
  p.built = static_cast<const TyraX360::ModernProgram*>(object);
  const NTSTATUS s = xsdk_shader_load(&p.shader, p.built->container, p.built->bytes);
  if (!NT_SUCCESS(s)) stop("a program did not load", s);
  return p;
}
// "uDark[3]" is the third register after the one uDark begins at.
template <class P>
const rsxProgramConst* named(P& p, const char* name) {
  for (const auto& n : p.names)
    if (!std::strcmp(n->name, name)) return n->there ? &n->found : nullptr;
  auto n = std::make_unique<Named>();
  std::snprintf(n->name, sizeof(n->name), "%s", name);
  char base[24];
  std::strcpy(base, n->name);
  u32 more = 0;
  if (char* bracket = std::strchr(base, '[')) more = static_cast<u32>(std::atoi(bracket + 1)), *bracket = 0;
  XsdkShaderConstant c;
  n->there = xsdk_shader_constant(&p.shader, base, XSDK_SHADER_FLOAT, &c) && more < c.count;
  if (n->there) n->found = {static_cast<u32>(c.index) + more, RSX_SHADER_RES_CONST};
  p.names.push_back(std::move(n));
  return named(p, name);
}

// ------------------------------------------------ the numbers programs are told

/** Only what differs from what the chip holds goes out, in groups of four
 * registers as it takes them: most of what one draw is told, the last one was
 * told too. */
struct Told {
  float now[256][4];
  u64 known[4], fresh;  // a bit for each register, for each group
  void set(u32 first, const float* from, u32 many) {
    for (u32 r = first; r < first + many; r++, from += 4) {
      const u64 bit = 1ULL << (r & 63);
      if ((known[r >> 6] & bit) && !std::memcmp(now[r], from, 16)) continue;
      known[r >> 6] |= bit, fresh |= 1ULL << (r >> 2);
      std::memcpy(now[r], from, 16);
    }
  }
  void send(void (*to)(uint32_t, const float*, uint32_t)) {
    while (fresh) {
      const u32 from = static_cast<u32>(__builtin_ctzll(fresh));
      u32 many = 0;
      for (; from + many < 64 && (fresh >> (from + many) & 1); many++) fresh &= ~(1ULL << (from + many));
      to(from * 4, now[from * 4], many * 4);
    }
  }
  void forget() { std::memset(known, 0, sizeof(known)); }
};
alignas(16) Told vertexTold, pixelTold;

// --------------------------------------------------- the chip's state to draw

struct Attribute {
  u32 offset = 0, stride = 0, size = 0, type = 0;
  u16 each = 0;
};
constexpr int kAttributes = 8;
struct Bound {
  XsdkTexture texture;
  int sampler = 0;
  bool there = false, sent = false;
};
constexpr u32 kUnits = 16;
struct State {
  Vertex* vertex = nullptr;
  Pixel* pixel = nullptr;
  Values* values = nullptr;
  bool programs = false, numbers = false;  // sent
  Attribute at[kAttributes];
  u32 starts = 0;  // attributes that start again instead of moving on
  bool layout = false, streams = false;    // sent
  Variant* variant = nullptr;
  u32 streamCount = 0, streamOffset[kAttributes + 1], streamStride[kAttributes + 1];
  bool depthTest = false, depthWrite = false, blend = false, push = false;
  u32 depthFunc = GCM_LEQUAL, mine = 1, theirs = 0, mineAlpha = 1, theirsAlpha = 0, writes = 15;
  float slope = 0, units = 0;
  bool sent = false;  // depth, blending and the like
  Bound bound[kUnits];
} now;

enum class Place { Frame, Sheet, Shadow };
Place place = Place::Frame;
bool drewFrame = false;   // more than its clearing
XsdkTexture leaveInto;    // of a sheet
Surface frameSurface;
u8 *frameColor = nullptr, *frameDepth = nullptr;
u32 frameSeen = ~0U;
double waitedBefore = 0, waitedOne = 0;
u32 standardAt = 0;  // what a program reads of an input nobody gives it

void anew() {
  now.programs = now.numbers = now.streams = now.sent = false;
  vertexTold.forget(), pixelTold.forget();
  for (Bound& b : now.bound) b.sent = false;
}

void newFrame() {
  if (frameSeen == TyraX360::frameNumber()) return;
  frameSeen = TyraX360::frameNumber();
  waitedOne = TyraX360::waited() - waitedBefore, waitedBefore = TyraX360::waited();
  waitingPieces.clear(), givenNow.clear(), largePages.clear();
  pageNow = pageUsed = 0;
  place = Place::Frame, drewFrame = false;
  anew();
}

void sendStreams() {
  if (waitingPieces.empty()) return;
  for (const Waiting& w : waitingPieces) std::memcpy(w.to, w.from, w.bytes);
  waitingPieces.clear();
}

/** A picture in graphics memory as the chip reads or fills it. `pitch`: dots
 * from one row to the next. */
XsdkTexture pictureAt(u32 address, int width, int height, int pitch, u32 format, bool tiled = true) {
  XsdkTexture t;
  const NTSTATUS s = xsdk_texture_init(&t, format, pitch, height, 1, tiled);
  u32 start = 0;
  const Piece* p = pieceAt(address, &start);
  if (!NT_SUCCESS(s) || !p) stop("a picture that isn't there", address);
  if (tiled) xsdk_texture_base_at_corner(&t);
  xsdk_texture_attach(&t, reinterpret_cast<volatile uint32_t*>(p->memory + (address - start)));
  if (width != pitch) t.fetch[2] = (t.fetch[2] & ~0x1FFFU) | static_cast<u32>(width - 1);
  return t;
}
// A copy out of the fast memory goes in steps of 8 rows.
int rows8(int height) { return (height + 7) & ~7; }

void copyOut() {
  static const float none[4] = {0, 0, 0, 0};
  if (place == Place::Frame && drewFrame) {
    const int w = frameSurface.width, h = frameSurface.height;
    const XsdkTexture color = pictureAt(bits(xsdk_gpu_address(reinterpret_cast<uint32_t*>(frameColor))), w, h, w, XSDK_FORMAT_A8R8G8B8);
    const XsdkTexture depth = pictureAt(bits(xsdk_gpu_address(reinterpret_cast<uint32_t*>(frameDepth))), w, h, w, XSDK_FORMAT_D24S8);
    xsdk_gpu_set_resolve_clears(false, false);
    xsdk_gpu_resolve_texture(&color, 0);
    xsdk_gpu_resolve_depth_texture(&depth);
  } else if (place == Place::Sheet) {
    xsdk_gpu_set_resolve_clears(false, false);
    xsdk_gpu_resolve_target(0, &leaveInto, none);
  }
}

// ---------------------------------------------------------------------- draws

XsdkVertexElement elementOf(int k, const Attribute& a, u32 stream, u32 offset) {
  static const u32 usage[kAttributes][2] = {{XSDK_USAGE_POSITION, 0}, {XSDK_USAGE_NORMAL, 0}, {XSDK_USAGE_COLOR, 0}, {XSDK_USAGE_TEXCOORD, 0}, {XSDK_USAGE_TEXCOORD, 1}, {XSDK_USAGE_TEXCOORD, 2}, {XSDK_USAGE_TEXCOORD, 3}, {XSDK_USAGE_TEXCOORD, 4}};
  XsdkVertexElement e;
  std::memset(&e, 0, sizeof(e));
  e.usage = usage[k][0], e.usage_index = usage[k][1];
  e.stream = stream, e.offset_bytes = offset;
  e.per_instance = a.each && !(now.starts >> k & 1);
  // The chip counts the parts of a word from its low end, memory from its high.
  const auto parts = [&e](u8 x, u8 y, u8 z, u8 w) { e.components[0] = x, e.components[1] = y, e.components[2] = z, e.components[3] = w; };
  if (a.type == GCM_VERTEX_DATA_TYPE_F32) e.format = XSDK_VERTEX_FLOAT1 + a.size - 1;
  else if (a.type == 1) e.format = XSDK_VERTEX_SHORT4N, parts(XSDK_COMPONENT_Y, XSDK_COMPONENT_X, XSDK_COMPONENT_W, XSDK_COMPONENT_Z);
  else if (a.type == 4) e.format = XSDK_VERTEX_UBYTE4N, parts(XSDK_COMPONENT_W, XSDK_COMPONENT_Z, XSDK_COMPONENT_Y, XSDK_COMPONENT_X);
  else e.format = XSDK_VERTEX_BYTE4N;
  return e;
}

// The inputs share a stream where they lie in one row of the same table.
void layOut() {
  XsdkVertexElement elements[kAttributes];
  now.streamCount = 0;
  u64 name = 14695981039346656037ULL;
  const auto mix = [&name](u32 v) { name = (name ^ v) * 1099511628211ULL; };
  if (!standardAt) {
    float* v = static_cast<float*>(room(16, &standardAt));
    if (v) v[0] = v[1] = v[2] = 0, v[3] = 1;
  }
  bool standard = false;
  u32 standardStream = 0;
  bool each[kAttributes + 1] = {};
  for (int k = 0; k < kAttributes; k++) {
    Attribute a = now.at[k];
    u32 s = 0, offset = 0;
    if (!a.size) {
      a = {standardAt, 0, 4, GCM_VERTEX_DATA_TYPE_F32, 0};
      if (!standard) standard = true, standardStream = now.streamCount, now.streamOffset[now.streamCount] = standardAt, now.streamStride[now.streamCount++] = 0;
      s = standardStream;
    } else {
      const bool moves = a.each && !(now.starts >> k & 1);
      for (; s < now.streamCount; s++) {
        offset = a.offset - now.streamOffset[s];
        if (now.streamStride[s] == a.stride && each[s] == moves && offset < a.stride) break;
      }
      if (s == now.streamCount) offset = 0, each[s] = moves, now.streamOffset[s] = a.offset, now.streamStride[now.streamCount++] = a.stride;
    }
    elements[k] = elementOf(k, a, s, offset);
    mix(s << 24 | offset << 12 | a.stride), mix(a.type << 8 | a.size << 4 | elements[k].per_instance);
  }
  mix(bits(now.vertex)), mix(bits(now.pixel));
  Variant& v = variants[name];
  if (!v.shader.microcode) {
    const TyraX360::ModernProgram& b = *now.vertex->built;
    NTSTATUS s = xsdk_shader_load(&v.shader, b.container, b.bytes);
    if (!NT_SUCCESS(s)) stop("a vertex program did not load", s);
    s = xsdk_shader_link(&v.shader, &now.pixel->shader);
    if (NT_SUCCESS(s)) {
      uint32_t strides[kAttributes + 1];
      for (u32 k = 0; k < now.streamCount; k++) strides[k] = now.streamStride[k];
      s = xsdk_shader_set_vertex_layout(&v.shader, elements, kAttributes, strides);
    }
    v.fine = NT_SUCCESS(s);
    if (!v.fine) std::printf("TyraX 360: a vertex program that doesn't fit what it is given (0x%08X)\n", static_cast<u32>(s));
  }
  if (now.variant != &v) now.programs = false;
  now.variant = &v;
  now.layout = true, now.streams = false;
}

/** All that has changed since the last draw; `from`: the first vertex. */
bool ready(u32 from) {
  newFrame();
  sendStreams();
  if (fresh) fresh = false, xsdk_gpu_invalidate(0, kAll);
  if (!now.vertex || !now.pixel) return false;
  if (place == Place::Frame) drewFrame = true;
  if (!now.layout) layOut();
  if (!now.variant->fine) return false;
  if (!now.programs) {
    TyraX360::forgetProgram();
    xsdk_gpu_set_shaders(&now.variant->shader, &now.pixel->shader);
    now.vertex->built->literals([](uint32_t at, const float* four) { vertexTold.set(at, four, 1); });
    now.programs = true, now.numbers = false;
  }
  if (!now.numbers) {
    if (now.values)
      for (const auto& v : now.values->own) pixelTold.set(v.first, v.second.data(), 1);
    now.pixel->built->literals([](uint32_t at, const float* four) { pixelTold.set(at, four, 1); });
    now.numbers = true;
  }
  vertexTold.send(xsdk_gpu_set_vertex_constants), pixelTold.send(xsdk_gpu_set_pixel_constants);
  if (!now.sent) {
    now.sent = true;
    XsdkDepthStencil d;
    std::memset(&d, 0, sizeof(d));
    d.depth_test = now.depthTest || now.depthWrite, d.depth_write = now.depthWrite;
    d.depth_compare = now.depthTest ? now.depthFunc : static_cast<u32>(XSDK_COMPARE_ALWAYS);
    XsdkDepthStencilState ds;
    xsdk_gpu_depth_stencil_state(&ds, &d);
    xsdk_gpu_set_depth_stencil(&ds);
    XsdkBlend b;
    std::memset(&b, 0, sizeof(b));
    b.color_source = now.blend ? now.mine : 1U, b.color_dest = now.blend ? now.theirs : 0U;
    b.alpha_source = now.blend ? now.mineAlpha : 1U, b.alpha_dest = now.blend ? now.theirsAlpha : 0U;
    b.write_mask = now.writes;
    XsdkBlendState bs;
    xsdk_gpu_blend_state(&bs, &b);
    xsdk_gpu_set_blend(&bs);
    XsdkRaster r;
    std::memset(&r, 0, sizeof(r));
    if (now.push) r.depth_bias = now.units / 65536.0F, r.depth_bias_slope = now.slope;
    XsdkRasterState rs;
    xsdk_gpu_raster_state(&rs, &r);
    xsdk_gpu_set_raster(&rs);
  }
  if (!now.streams || from) {
    for (u32 k = 0; k < now.streamCount; k++) {
      const u32 at = now.streamOffset[k] + from * now.streamStride[k];
      u32 left = 0, start = 0;
      if (const Piece* p = pieceAt(at, &start)) left = p->size - (at - start);
      else {
        auto g = std::upper_bound(givenNow.begin(), givenNow.end(), at, [](u32 a, const Given& b) { return a < b.address; });
        if (g != givenNow.begin() && at - (--g)->address < g->bytes) left = g->bytes - (at - g->address);
      }
      if (!left) return false;
      xsdk_gpu_set_vertices(k, at, left);
    }
    now.streams = !from;
  }
  for (u32 k = 0; k < kUnits; k++) {
    Bound& b = now.bound[k];
    if (!b.there || b.sent) continue;
    b.sent = true;
    static XsdkSamplerState states[16];
    static bool made[16];
    if (!made[b.sampler]) {
      made[b.sampler] = true;
      const bool nearest = b.sampler & 4, levels = b.sampler & 8;
      XsdkSampler s;
      std::memset(&s, 0, sizeof(s));
      s.mag_filter = s.min_filter = nearest ? XSDK_FILTER_POINT : XSDK_FILTER_LINEAR;
      s.mip_filter = levels ? XSDK_FILTER_LINEAR : XSDK_FILTER_POINT;
      s.address_u = b.sampler & 1 ? XSDK_ADDRESS_CLAMP : XSDK_ADDRESS_WRAP;
      s.address_v = b.sampler & 2 ? XSDK_ADDRESS_CLAMP : XSDK_ADDRESS_WRAP;
      s.max_anisotropy = levels ? 4 : 0;
      xsdk_texture_sampler_state(&states[b.sampler], &s);
    }
    xsdk_gpu_set_texture(k, &b.texture, &states[b.sampler]);
  }
  return true;
}

// The order of a thing's corners again and again, for a program that draws many
// of it at once (grass): as the list at `offset` begins.
const XsdkRepeatedIndices* repeated(u32 offset, u32 corners) {
  static std::unordered_map<u32, XsdkRepeatedIndices> all;
  const auto it = all.find(corners);
  if (it != all.end()) return &it->second;
  u32 start = 0;
  const Piece* p = pieceAt(offset, &start);
  if (!p || corners > 64) return nullptr;
  uint32_t order[64];
  for (u32 k = 0; k < corners; k++) order[k] = reinterpret_cast<const volatile u16*>(p->memory + (offset - start))[k];
  u32 most = 0, step = 1;
  for (u32 k = 0; k < corners; k++) most = std::max<u32>(most, order[k]);
  while (step <= most) step *= 2;
  const u32 copies = std::min(65536 / step, 65535 / corners);  // 16 bits each
  u32 at = 0;
  void* to = room(xsdk_gpu_repeated_index_bytes(order, corners, copies), &at);
  if (!to) return nullptr;
  XsdkRepeatedIndices& r = all[corners];
  xsdk_gpu_repeat_indices(&r, static_cast<volatile uint32_t*>(to), order, corners, copies);
  return &r;
}

// The same for a whole mesh (drawMany), by where its own list lies. As many
// copies as go into a small piece of memory; one is the list itself.
struct Copies {
  XsdkRepeatedIndices list;
  void* memory = nullptr;
};
std::unordered_map<u32, Copies> copies;
std::mutex copiesLock;
const XsdkRepeatedIndices& copiesOf(u32 offset, u32 count, bool wide) {
  constexpr u32 kMost = 24000;  // corners in all copies together
  const std::lock_guard<std::mutex> only(copiesLock);
  const auto it = copies.find(offset);
  if (it != copies.end()) return it->second.list;
  Copies& c = copies[offset];
  u32 start = 0, most = 0, step = 1, at = 0;
  const Piece* p = pieceAt(offset, &start);
  const volatile void* from = p->memory + (offset - start);
  std::vector<uint32_t> order(count);
  for (u32 k = 0; k < count; k++) most = std::max<u32>(most, order[k] = wide ? static_cast<const volatile u32*>(from)[k] : static_cast<const volatile u16*>(from)[k]);
  while (step <= most) step *= 2;
  const u32 many = std::min({kMost / count, 65536 / step, 256U});
  if (many > 1 && (c.memory = room(xsdk_gpu_repeated_index_bytes(order.data(), count, many), &at)))
    xsdk_gpu_repeat_indices(&c.list, static_cast<volatile uint32_t*>(c.memory), order.data(), count, many), xsdk_gpu_invalidate(at, xsdk_gpu_repeated_index_bytes(order.data(), count, many));
  else
    c.list.address = offset, c.list.index_count = count, c.list.step = step, c.list.copies = 1, c.list.indices_32_bit = wide;
  return c.list;
}

}  // namespace

// --------------------------------------------------------------- ps3_gpu.hpp

gcmContextData* gpu() {
  static gcmContextData none;
  return &none;
}
int screenWidth() { return TyraX360::screenWidth(); }
int screenHeight() { return TyraX360::screenHeight(); }
float screenAspect() { return TyraX360::screenAspect(); }
double waited() { return TyraX360::waited(); }
double waitedLast() { return waitedOne; }
double cardTime() { return 0; }  // not measured yet
void grabFrame(u8* rgba) { std::memset(rgba, 0, static_cast<size_t>(screenWidth()) * screenHeight() * 4); }
void finish() { TyraX360::finish(); }

const Surface& backBuffer() {
  if (!frameSurface.width) {
    const TyraX360::Surface& f = TyraX360::backBuffer();
    frameSurface.width = f.width, frameSurface.height = f.height;
    frameSurface.colorOffset = kFrameColor, frameSurface.depthOffset = kFrameDepth;
    frameSurface.colorPitch = frameSurface.depthPitch = static_cast<u32>(f.width) * 4;
    u32 at = 0;
    frameColor = static_cast<u8*>(room(tiledBytes(f.width, f.height, false), &at));
    frameDepth = static_cast<u8*>(room(tiledBytes(f.width, f.height, false), &at));
    if (!frameColor || !frameDepth) stop("no memory for the picture", 0);
  }
  return frameSurface;
}
const Surface& nextShown() { return backBuffer(); }

u32 tiledBytes(int width, int height, bool wide) {
  return static_cast<u32>((width + 31) & ~31) * static_cast<u32>((height + 31) & ~31) * (wide ? 8 : 4);
}

void setSurface(const Surface& s) {
  newFrame();
  copyOut();
  const TyraX360::Surface& f = TyraX360::backBuffer();
  TyraX360::Surface part;
  part.width = s.width, part.height = s.height;
  if (s.colorOffset == kFrameColor) {
    place = Place::Frame;
    TyraX360::setSurface(f);
    // The shadows and mirrors were drawn where it lies.
    if (!drewFrame) TyraX360::clearSurface(0, 0, 0, 255, true, true, 0xFF);
  } else {
    place = Place::Sheet;
    drawnInto.insert(s.colorOffset);
    leaveInto = pictureAt(s.colorOffset, static_cast<int>(s.colorPitch / (s.wide ? 8 : 4)), rows8(s.height), static_cast<int>(s.colorPitch / (s.wide ? 8 : 4)), s.wide ? XSDK_FORMAT_R16G16B16A16F : XSDK_FORMAT_A8R8G8B8);
    TyraX360::Surface t;
    t.width = static_cast<int>(leaveInto.pitch), t.height = rows8(s.height);
    t.colorTile = f.colorTile, t.depthTile = f.depthTile;
    if (s.wide) t.format = XSDK_TARGET_16_16_16_16_FLOAT;
    TyraX360::setSurface(t);
  }
  TyraX360::setWindow(part, -1);
  anew();
}
void clearSurface(float r, float g, float b, float a, bool color, bool depth, bool, u32 stencilMask) {
  TyraX360::clearSurface(r, g, b, a, color, depth, static_cast<uint8_t>(stencilMask));
  anew();
}

void beginShadow(int side) {
  newFrame();
  copyOut();
  place = Place::Shadow;
  TyraX360::Surface t;
  t.width = t.height = side;  // nothing is written into its colours
  TyraX360::setSurface(t);
  TyraX360::clearSurface(0, 0, 0, 0, false, true, 0xFF);
  anew();
}
void endShadow(int side, int map, const TextureImage& all) {
  const XsdkTexture t = pictureAt(all.offset + static_cast<u32>(map * side * side * 4), side, side, side, XSDK_FORMAT_D24S8);
  xsdk_gpu_set_resolve_clears(false, false);
  xsdk_gpu_resolve_depth_texture(&t);
  anew();
}

void* stream(u32 bytes, u32* offset) {
  newFrame();
  uint32_t address = 0;
  void* to = TyraX360::stream(bytes, &address);
  if (!to) return nullptr;
  bytes = (bytes + 127) & ~127U;
  u8* from = nullptr;
  if (bytes > kPage) {
    largePages.emplace_back(new u8[bytes]);
    from = largePages.back().get();
  } else {
    if (pageUsed + bytes > kPage) pageNow++, pageUsed = 0;
    if (pageNow >= pages.size()) pages.emplace_back(new u8[kPage]);
    from = pages[pageNow].get() + pageUsed;
    pageUsed += bytes;
  }
  waitingPieces.push_back({from, to, bytes});
  givenNow.push_back({static_cast<u32>(address), bytes, from});
  *offset = address;
  return from;
}
void* streamAt(u32 offset) {
  for (const Given& g : givenNow)
    if (offset - g.address < g.bytes) return g.memory + (offset - g.address);
  return nullptr;
}

void* room(u32 bytes, u32* offset, bool) {
  const std::lock_guard<std::mutex> only(roomLock);
  // Pictures begin on a page; they are made of whole ones.
  const u32 step = bytes >= 4096 && bytes % 4096 == 0 ? 4096 : 128;
  bytes = (std::max<u32>(bytes, 1) + 127) & ~127U;
  Block* from = nullptr;
  std::map<u32, u32>::iterator at;
  u32 start = 0;
  const auto look = [&](Block& b) {
    for (at = b.open.begin(); at != b.open.end(); ++at) {
      start = (at->first + step - 1) & ~(step - 1);
      if (start + bytes <= at->first + at->second) return from = &b, true;
    }
    return false;
  };
  if (bytes < kBlock / 2)
    for (const auto& b : blocks)
      if (b->size == kBlock && look(*b)) break;
  if (!from) {
    const u32 size = bytes < kBlock / 2 ? kBlock : (bytes + 0xFFFF) & ~0xFFFFU;
    volatile uint32_t* memory = xsdk_gpu_alloc(size);
    if (!memory) return nullptr;
    blocks.push_back(std::make_unique<Block>(Block{memory, static_cast<u32>(xsdk_gpu_address(memory)), size, {}}));
    blocks.back()->open[blocks.back()->address] = size;
    look(*blocks.back());
  }
  takeFrom(*from, at, start, bytes);
  u8* memory = reinterpret_cast<u8*>(const_cast<uint32_t*>(from->memory)) + (start - from->address);
  pieces[start] = {memory, bytes, from};
  usedRoom += bytes, fresh = true;
  *offset = start;
  return memory;
}
void freeRoom(void* memory) {
  const u32 address = static_cast<u32>(xsdk_gpu_address(static_cast<uint32_t*>(memory)));
  void* also = nullptr;
  {
    const std::lock_guard<std::mutex> only(copiesLock);
    const auto it = copies.find(address);
    if (it != copies.end()) also = it->second.memory, copies.erase(it);
  }
  if (also) freeRoom(also);
  const std::lock_guard<std::mutex> only(roomLock);
  const auto it = pieces.find(address);
  if (it == pieces.end()) return;
  Block& b = *it->second.block;
  const u32 bytes = it->second.size;
  pieces.erase(it), drawnInto.erase(address);
  usedRoom -= bytes;
  auto at = b.open.emplace(address, bytes).first;
  const auto next = std::next(at);
  if (next != b.open.end() && at->first + at->second == next->first) at->second += next->second, b.open.erase(next);
  if (at != b.open.begin()) {
    const auto before = std::prev(at);
    if (before->first + before->second == at->first) before->second += at->second, b.open.erase(at);
  }
  if (b.open.size() != 1 || b.open.begin()->second != b.size) return;
  xsdk_gpu_free(b.memory);
  blocks.erase(std::find_if(blocks.begin(), blocks.end(), [&b](const auto& o) { return o.get() == &b; }));
}
void trimRoom(void*, u32) {}  // nothing is asked for before its size is known
u32 roomBytes(const void* memory) {
  if (!memory) return 0;
  const std::lock_guard<std::mutex> only(roomLock);
  const auto it = pieces.find(static_cast<u32>(xsdk_gpu_address(static_cast<uint32_t*>(const_cast<void*>(memory)))));
  return it == pieces.end() ? 0 : it->second.size;
}
void roomUsed(float* card, float* main, float* held) {
  *card = static_cast<float>(usedRoom) / kMegabyte, *main = 0;
  if (held) *held = 0;
}
size_t largeBytes() { return 0; }     // the kit has no such pieces
bool smoothEdges() { return false; }  // one sample a pixel

void bindVec4(int attribute, u32 offset, u32 stride) {
  rsxBindVertexArrayAttrib(gpu(), static_cast<u32>(attribute), 0, offset, stride, 4, GCM_VERTEX_DATA_TYPE_F32, 0);
}
void unbind(int attribute) { rsxBindVertexArrayAttrib(gpu(), static_cast<u32>(attribute), 0, 0, 0, 0, GCM_VERTEX_DATA_TYPE_F32, 0); }

namespace {
std::unordered_map<u32, XsdkTexture> made;  // by address
bool place_(TextureImage& out, u32 format, int width, int height, int levels, XsdkTexture& t) {
  out.width = width, out.height = height, out.levels = levels;
  if (NT_SUCCESS(xsdk_texture_init(&t, format, width, height, levels, true))) out.memory = room((t.size_bytes + 4095) & ~4095U, &out.offset);
  if (!out.memory) {
    std::printf("TyraX 360: out of graphics memory for a %dx%d texture\n", width, height);
    return false;
  }
  xsdk_texture_attach(&t, static_cast<volatile uint32_t*>(out.memory));
  return true;
}
}  // namespace

bool makeTexture(TextureImage& out, const u8* rgba, int width, int height, bool mipmaps) {
  out = {};
  // How many bytes a dot really needs, without losing anything: 1 if it is all
  // white and only more or less solid, 2 if there is only red and green.
  bool lone = true, two = true;
  for (size_t k = 0, n = static_cast<size_t>(width) * height; k < n && (lone || two); k++) {
    const u8* d = rgba + k * 4;
    lone = lone && (d[0] & d[1] & d[2]) == 255, two = two && !d[2] && d[3] == 255;
  }
  const u32 each = lone ? 1 : two ? 2 : 4;
  int levels = 1;
  if (mipmaps)
    while ((width >> levels) || (height >> levels)) levels++;
  XsdkTexture t;
  if (!place_(out, each == 1 ? XSDK_FORMAT_R8 : each == 2 ? XSDK_FORMAT_R8G8 : XSDK_FORMAT_A8R8G8B8, width, height, levels, t)) return false;
  if (lone) {
    const uint32_t from[4] = {XSDK_CHANNEL_ONE, XSDK_CHANNEL_ONE, XSDK_CHANNEL_ONE, XSDK_CHANNEL_RED};
    xsdk_texture_swizzle(&t, from);
  } else if (two) {
    const uint32_t from[4] = {XSDK_CHANNEL_RED, XSDK_CHANNEL_GREEN, XSDK_CHANNEL_ZERO, XSDK_CHANNEL_ONE};
    xsdk_texture_swizzle(&t, from);
  }
  std::vector<u8> level, smaller;
  std::vector<u32> packed;
  const u8* from = rgba;
  for (int l = 0, w = width, h = height; l < levels; l++, w = std::max(w / 2, 1), h = std::max(h / 2, 1)) {
    const u32 row = (static_cast<u32>(w) * each + 3) & ~3U;
    packed.assign(row / 4 * static_cast<size_t>(h), 0);
    for (int y = 0; y < h; y++) {
      u8* to = reinterpret_cast<u8*>(packed.data()) + static_cast<size_t>(y) * row;
      const u8* d = from + static_cast<size_t>(y) * w * 4;
      for (int x = 0; x < w; x++, d += 4, to += each)
        if (each == 1) to[0] = d[3];
        else if (each == 2) to[0] = d[0], to[1] = d[1];
        else to[0] = d[3], to[1] = d[0], to[2] = d[1], to[3] = d[2];
    }
    xsdk_texture_upload(&t, l, packed.data(), row);
    if (l + 1 == levels) break;
    TyraX360::halve(from, w, h, smaller);
    level.swap(smaller);
    from = level.data();
  }
  xsdk_gpu_invalidate(t.address, t.size_bytes);
  made[out.offset] = t;
  return true;
}
bool makePacked(TextureImage& out, const u8* blocks, int width, int height, int levels, bool soft) {
  out = {};
  XsdkTexture t;
  if (!place_(out, soft ? XSDK_FORMAT_DXT5 : XSDK_FORMAT_DXT1, width, height, levels, t)) return false;
  std::vector<u16> words;
  for (int l = 0, w = width, h = height; l < levels; l++, w = std::max(w / 2, 1), h = std::max(h / 2, 1)) {
    const size_t row = static_cast<size_t>((w + 3) / 4) * (soft ? 16 : 8), all = row * static_cast<size_t>((h + 3) / 4);
    words.resize(all / 2);
    for (size_t k = 0; k < words.size(); k++) words[k] = static_cast<u16>(blocks[k * 2] | blocks[k * 2 + 1] << 8);  // the file: little end
    xsdk_texture_upload(&t, l, words.data(), row);
    blocks += all;
  }
  xsdk_gpu_invalidate(t.address, t.size_bytes);
  made[out.offset] = t;
  return true;
}
void freeTexture(TextureImage& t) {
  if (!t.memory) return;
  finish();
  freeRoom(t.memory);
  t.memory = nullptr;
}

void bindTexture(int unit, const TextureImage& t, bool clampS, bool clampT, bool nearest) {
  Bound& b = now.bound[unit];
  const Bound before = b;
  b.there = true, b.sent = false;
  if (t.compare) nearest = true;  // the programs compare by themselves
  b.sampler = (clampS ? 1 : 0) | (clampT ? 2 : 0) | (nearest ? 4 : 0) | (t.levels > 1 ? 8 : 0);
  if (t.offset == kFrameColor || t.offset == kFrameDepth) {
    const bool depth = t.offset == kFrameDepth;
    b.texture = pictureAt(static_cast<u32>(xsdk_gpu_address(reinterpret_cast<uint32_t*>(depth ? frameDepth : frameColor))), t.width, t.height, frameSurface.width, depth ? XSDK_FORMAT_D24S8 : XSDK_FORMAT_A8R8G8B8);
  } else if (t.compare) {
    b.texture = pictureAt(t.offset, t.width, t.height, t.width, XSDK_FORMAT_D24S8);
  } else if (t.linear) {
    const bool wide = t.format == GCM_TEXTURE_FORMAT_W16_Z16_Y16_X16_FLOAT;
    // What the processor writes itself (the land's picture) lies row by row.
    const bool rows = !drawnInto.count(t.offset);
    b.texture = pictureAt(t.offset, t.width, t.height, static_cast<int>(t.pitch / (wide ? 8 : 4)), wide ? XSDK_FORMAT_R16G16B16A16F : XSDK_FORMAT_A8R8G8B8, !rows);
  } else {
    const auto it = made.find(t.offset);
    b.there = it != made.end();
    if (b.there) b.texture = it->second;
  }
  b.sent = before.sent && b.there == before.there && b.sampler == before.sampler && !std::memcmp(&b.texture, &before.texture, sizeof(b.texture));
}

bool drawMany(u32 indexOffset, u32 count, bool wide, u32 many) {
  if (count > 65532 || !ready(0) || !now.variant->shader.instanced) return false;
  xsdk_gpu_draw_indexed_instanced(XSDK_PRIMITIVE_TRIANGLE_LIST, &copiesOf(indexOffset, count, wide), 0, many);
  return true;
}

}  // namespace TyraPs3

// ----------------------------------------------------------------- rsx/rsx.h

using namespace TyraPs3;

void rsxVertexProgramGetUCode(const rsxVertexProgram* p, void** code, u32* size) {
  loaded(vertexPrograms, p);
  *code = nullptr, *size = 0;
}
const rsxProgramConst* rsxVertexProgramGetConst(const rsxVertexProgram* p, const char* name) { return named(loaded(vertexPrograms, p), name); }
void rsxLoadVertexProgram(gcmContextData*, const rsxVertexProgram* p, const void*) {
  Vertex* v = &loaded(vertexPrograms, p);
  if (now.vertex != v) now.layout = now.programs = false;
  now.vertex = v;
}
void rsxLoadVertexProgramParameterBlock(gcmContextData*, u32 at, u32 many, const float* numbers) { vertexTold.set(at, numbers, many); }
void rsxFragmentProgramGetUCode(const rsxFragmentProgram* p, void** code, u32* size) {
  static u8 nothing[16];
  loaded(pixelPrograms, p);
  *code = nothing, *size = sizeof(nothing);  // room of its own tells its uses apart
}
const rsxProgramConst* rsxFragmentProgramGetConst(const rsxFragmentProgram* p, const char* name) { return named(loaded(pixelPrograms, p), name); }
void rsxSetFragmentProgramParameter(gcmContextData*, const rsxFragmentProgram*, const rsxProgramConst* c, const float* four, u32 offset, u32) {
  Values& v = values[offset];
  auto it = std::lower_bound(v.own.begin(), v.own.end(), c->index, [](const auto& a, u32 b) { return a.first < b; });
  if (it == v.own.end() || it->first != c->index) it = v.own.insert(it, {c->index, {}});
  std::memcpy(it->second.data(), four, 16);
  if (now.values == &v) now.numbers = false;
}
void rsxLoadFragmentProgramLocation(gcmContextData*, const rsxFragmentProgram* p, u32 offset, u32) {
  Pixel* f = &loaded(pixelPrograms, p);
  Values* v = &values[offset];
  if (now.pixel != f) now.layout = now.programs = false;
  if (now.values != v) now.numbers = false;
  now.pixel = f, now.values = v;
}

void rsxBindVertexArrayAttrib(gcmContextData*, u32 attribute, u16 each, u32 offset, u32 stride, u32 size, u32 type, u32) {
  now.at[attribute] = {offset, stride, size, type, each};
  now.layout = false;
}
void rsxSetFrequencyDividerOperation(gcmContextData*, u32 attributes) { now.starts = attributes, now.layout = false; }

void rsxDrawVertexArray(gcmContextData*, u32 type, u32 first, u32 count) {
  if (type == GCM_TYPE_TRIANGLES) {
    for (; count; first += std::min<u32>(count, 65535), count -= std::min<u32>(count, 65535))
      if (ready(first)) xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, std::min<u32>(count, 65535));
    return;
  }
  if (type == GCM_TYPE_TRIANGLE_STRIP) {
    if (ready(first)) xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_STRIP, count);
    return;
  }
  // Four corners each: two triangles.
  constexpr u32 kMost = 10922;
  static u32 order = 0;
  if (!order) {
    u32* to = static_cast<u32*>(room(kMost * 12, &order));
    if (!to) return;
    for (u32 q = 0; q < kMost * 4; q += 4) *to++ = q << 16 | (q + 1), *to++ = (q + 2) << 16 | q, *to++ = (q + 2) << 16 | (q + 3);
    xsdk_gpu_invalidate(order, kMost * 12);
  }
  for (u32 q = count / 4; q; first += std::min(q, kMost) * 4, q -= std::min(q, kMost))
    if (ready(first)) xsdk_gpu_draw_indexed(XSDK_PRIMITIVE_TRIANGLE_LIST, order, std::min(q, kMost) * 6, false);
}
void rsxDrawIndexArray(gcmContextData*, u32, u32 offset, u32 count, u32 width, u32) {
  const u32 each = now.at[GCM_VERTEX_ATTRIB_POS].each;
  if (each) {
    const u32 corners = each == 7 ? 15 : 3;
    if (!ready(0) || !now.variant->shader.instanced) return;
    if (const XsdkRepeatedIndices* r = repeated(offset, corners)) xsdk_gpu_draw_indexed_instanced(XSDK_PRIMITIVE_TRIANGLE_LIST, r, 0, count / corners);
    return;
  }
  if (!ready(0)) return;
  const bool wide = width == GCM_INDEX_TYPE_32B;
  constexpr u32 kMost = 65532;  // whole triangles, and whole words of 16-bit numbers
  for (u32 at = 0; at < count; at += kMost) xsdk_gpu_draw_indexed(XSDK_PRIMITIVE_TRIANGLE_LIST, offset + at * (wide ? 4 : 2), std::min(count - at, kMost), wide);
}

namespace {
template <class T, class V>
void told(T& what, V is) {
  if (what != static_cast<T>(is)) what = static_cast<T>(is), now.sent = false;
}
}  // namespace
void rsxSetDepthTestEnable(gcmContextData*, u32 on) { told(now.depthTest, on != 0); }
void rsxSetDepthWriteEnable(gcmContextData*, u32 on) { told(now.depthWrite, on != 0); }
void rsxSetDepthFunc(gcmContextData*, u32 how) { told(now.depthFunc, how); }
void rsxSetBlendEnable(gcmContextData*, u32 on) { told(now.blend, on != 0); }
void rsxSetBlendFunc(gcmContextData*, u32 mine, u32 theirs, u32 mineAlpha, u32 theirsAlpha) { told(now.mine, mine), told(now.theirs, theirs), told(now.mineAlpha, mineAlpha), told(now.theirsAlpha, theirsAlpha); }
void rsxSetColorMask(gcmContextData*, u32 which) { told(now.writes, which); }
void rsxSetPolygonOffsetFillEnable(gcmContextData*, u32 on) { told(now.push, on != 0); }
void rsxSetPolygonOffset(gcmContextData*, float slope, float units) { told(now.slope, slope), told(now.units, units); }
void rsxSetScissor(gcmContextData*, u16 x, u16 y, u16 w, u16 h) { xsdk_gpu_set_scissor(x, y, w, h); }
void rsxInvalidateVertexCache(gcmContextData*) { xsdk_gpu_invalidate(0, kAll); }
void rsxInvalidateTextureCache(gcmContextData*, u32) { xsdk_gpu_invalidate(0, kAll); }
