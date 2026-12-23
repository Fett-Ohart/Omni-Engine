/*
# TyraX PS3 target - grass of the modern look (docs/ps3-target.md). The PC lets
# its graphics card think up every blade for every picture; the PS3's cannot, so
# they are thought up in square patches that stand still in the world, once
# each, and the card makes their corners and sways them (shaders/ps3_m_grass.vcg). Same blades, same number:
# modern_grass.vert is the model. How a patch grows is in spu/grass.h; an SPU
# does it while the picture goes on, or the main processor on the spot. Only
# ps3_modern.cpp includes this.
# Licensed under Apache License 2.0
*/
#pragma once


using OmniSpu::GrassLook;
using OmniSpu::GrassBlade;
using OmniSpu::hashAt;
using OmniSpu::kPatchCells;
using OmniSpu::kPatchSide;
using OmniSpu::mixed;
using OmniSpu::step01;

constexpr int kGrassAcross = 12;  // patches from side to side of a ring
// A patch on its way: some at once, the rest wait their turn.
struct GrassGrowing {
  TyraPs3::Spu::Batch batch;
  OmniSpu::Grown grown __attribute__((aligned(16)));
  bool taken = false;
  void* place = nullptr;  // room for the most a patch can have; what grew moves out
  u32 bytes = 0;
};
GrassGrowing* growings() {
  static GrassGrowing all[16];
  return all;
}
struct GrassPatch {
  int x = 0, z = 0;
  bool full = false;  // five triangles a blade
  void* memory = nullptr;
  u32 offset = 0;
  int blades = 0;  // of a tuft: each of its three
  float y = 0, low = 0, high = 0;
  GrassGrowing* growing = nullptr;
  GrassLook look{};  // when it was planted
  bool stale = false;  // the land under it is another one now
  u32 born = 0;
};
struct GrassRing {
  float radius = 0, inner = 0, step = 0;
  int cells = 0;  // blades a side of a patch
  std::vector<GrassPatch> patches;
};
GrassRing grassRings[2];
int grassWave = 0;  // rises when all of the land is another one: everything grows anew
struct LandPart {
  int x, z, w, h;  // of the land's picture
};
std::vector<LandPart> landChanged;  // since the last picture: only what grows there does
GrassLook grassLook{};

// The noise the shaders look up, on this side: the same pictures.
std::vector<u8> patchesRed;
std::vector<float> hashes;  // for whole places from -128 to 127, repeating
struct GrassLand {
  float high(float x, float z) const { return groundAt(x, z); }
  float grass(float x, float z) const { return grassAt(x, z); }
  float hash(int i, int j) const { return hashes[static_cast<size_t>((j & 255) * 256 + (i & 255))]; }
  float patches(float x, float z) const {
    x = x * (kPatchSide / kPatchCells) - 0.5F, z = z * (kPatchSide / kPatchCells) - 0.5F;
    const int i = OmniSpu::down(x), j = OmniSpu::down(z);
    const float a = x - static_cast<float>(i), b = z - static_cast<float>(j);
    const auto at = [&](int p, int q) { return static_cast<float>(patchesRed[static_cast<size_t>((q & (kPatchSide - 1)) * kPatchSide + (p & (kPatchSide - 1)))]); };
    return ((at(i, j) * (1 - a) + at(i + 1, j) * a) * (1 - b) + (at(i, j + 1) * (1 - a) + at(i + 1, j + 1) * a) * b) / 255.0F;
  }
};
struct Roll {
  u32 s;
  float operator()() {
    s ^= s << 13, s ^= s >> 17, s ^= s << 5;
    return static_cast<float>(s >> 8) / 16777216.0F;
  }
};

OmniSpu::GrassAsk askFor(const GrassRing& ring, const GrassPatch& p) {
  OmniSpu::GrassAsk a = {};
  a.heights = TyraPs3::Spu::at(groundHigh.data()), a.grass = TyraPs3::Spu::at(groundGrass.data()), a.patches = TyraPs3::Spu::at(patchesRed.data());
  a.how = (ring.inner > 0 ? OmniSpu::kTufts : 0) | (p.full ? OmniSpu::kFull : 0) | (groundRolls ? OmniSpu::kRolls : 0);
  a.texels = groundTexels, a.x = p.x, a.z = p.z, a.cells = ring.cells;
  a.size = groundSize, a.shift = groundShift, a.step = ring.step, a.radius = ring.radius, a.look = p.look;
  return a;
}
// What came of a patch, into memory of just its size.
void grew(GrassPatch& p, const OmniSpu::Grown& g, const void* blades) {
  p.y = g.y, p.low = g.low, p.high = g.high;
  const u32 bytes = static_cast<u32>(g.blades) * sizeof(GrassBlade);
  p.memory = bytes ? cardMemory(bytes, &p.offset, true) : nullptr;
  if (p.memory) std::memcpy(p.memory, blades, bytes);
  p.blades = p.memory ? g.blades : 0;
}
void growHere(const GrassRing& ring, GrassPatch& p) {
  static std::vector<GrassBlade> out;
  out.clear();
  GrassLand land;
  const OmniSpu::Grown g = OmniSpu::growGrass(askFor(ring, p), land, [](const GrassBlade& v) { out.push_back(v); });
  grew(p, g, out.data());
}
#ifdef TYRA_XBOX360
void growJob(const TyraPs3::Spu::Job& job) {
  OmniSpu::GrassAsk ask;
  std::memcpy(&ask, job.a, sizeof(ask));
  auto* out = reinterpret_cast<GrassBlade*>(ask.out);
  GrassLand land;
  *reinterpret_cast<OmniSpu::Grown*>(ask.grown) = OmniSpu::growGrass(ask, land, [&](const GrassBlade& v) { *out++ = v; });
}
#endif
void growPatch(const GrassRing& ring, GrassPatch& p) {
  namespace Spu = TyraPs3::Spu;
  GrassGrowing* free = nullptr;
  if (Spu::takes(OmniSpu::kGrass))
    for (int k = 0; k < 16 && !free; k++)
      if (!growings()[k].taken) free = &growings()[k];
  // An SPU sends its last piece rounded up to 16 bytes.
  const u32 most = (static_cast<u32>(ring.cells * ring.cells * (ring.inner > 0 ? 3 : 1)) * sizeof(GrassBlade) + 127) & ~127U;
  if (free && free->bytes < most) {
    std::free(free->place);
    free->place = memalign(128, most), free->bytes = free->place ? most : 0;
  }
  if (!free || !free->place) return growHere(ring, p);
  p.growing = free, free->taken = true;
  Spu::Job& job = Spu::blank();
  OmniSpu::GrassAsk ask = askFor(ring, p);
  ask.out = Spu::at(free->place), ask.grown = Spu::at(&free->grown);
  std::memcpy(job.a, &ask, sizeof(ask));
  Spu::post(OmniSpu::kGrass, OmniSpu::kGrow, free->batch);
}
// TYRA_PS3_PROVE=1: everything the SPUs work out is worked out again here, and
// what differs is told. For tests; slow.
bool proving() {
  static const bool on = std::getenv("TYRA_PS3_PROVE") != nullptr;
  return on;
}
void prove(const GrassRing& ring, const GrassPatch& p, const OmniSpu::Grown& g) {
  static int patches = 0, blades = 0, other = 0, far = 0;
  const auto* made = static_cast<const GrassBlade*>(p.growing->place);
  int k = 0;
  GrassLand land;
  const OmniSpu::Grown mine = OmniSpu::growGrass(askFor(ring, p), land, [&](const GrassBlade& v) {
    if (k < g.blades) {
      const GrassBlade w = made[k];
      // The dice (hashAt) magnify the last bit of a number, and an SPU cuts off
      // where the main processor rounds: far from the middle of the world its
      // blades are others, just as many and just as mixed.
      int most = 0;
      for (int q = 0; q < 4; q++) most = std::max({most, std::abs(v.at[q] - w.at[q]), std::abs(v.low[q] - w.low[q])});
      far += most > 16;  // 8 mm
    }
    k++;
  });
  patches++, blades += mine.blades, other += mine.blades != g.blades;
  if (patches % 20 == 0) std::printf("TyraX PS3: SPU grass: %d patches, %d blades, %d patches with another number of them, %d more than 8 mm apart\n", patches, blades, other, far);
}
// Takes in a patch that has grown. False: not yet.
bool harvest(const GrassRing& ring, GrassPatch& p, bool wait) {
  if (!p.growing) return true;
  if (wait) TyraPs3::Spu::wait(p.growing->batch);
  else if (!p.growing->batch.done()) return false;
  const OmniSpu::Grown g = p.growing->grown;
  if (proving() && g.blades >= 0) prove(ring, p, g);
  if (g.blades >= 0) grew(p, g, p.growing->place);
  p.growing->taken = false, p.growing = nullptr;
  if (g.blades >= 0) return true;
  return growHere(ring, p), true;
}
void dropPatch(GrassPatch& p) {
  if (p.growing) TyraPs3::Spu::wait(p.growing->batch), p.growing->taken = false;
  letGo(p.memory), p = {};
}

// Patches on land that has changed grow anew, a few with each picture.
void tellPatches(GrassRing& ring) {
  const float side = ring.step * static_cast<float>(ring.cells), dot_ = groundSize / static_cast<float>(groundTexels), rim = 1.5F + dot_;
  // From one place on a round of n to another, both so and so long.
  const auto meet = [n = groundTexels](int a, int longA, int b, int longB) {
    const int d = (((b - a) % n) + n) % n;
    return d < longA || d + longB > n;
  };
  for (GrassPatch& p : ring.patches) {
    const auto from = [&](int at) { return static_cast<int>(std::floor((static_cast<float>(at) * side - rim + groundShift) / dot_)); };
    const int far = static_cast<int>(std::ceil((side + 2 * rim) / dot_)) + 1, x = from(p.x), z = from(p.z);
    for (const LandPart& c : landChanged) p.stale = p.stale || (meet(x, far, c.x, c.w) && meet(z, far, c.z, c.h));
  }
}
// Nobody reads the land any more: it can go.
void stopGrowing() {
  for (GrassRing& r : grassRings)
    for (GrassPatch& p : r.patches)
      if (p.growing) TyraPs3::Spu::wait(p.growing->batch);
}

// Which patches a ring has now: those near whoever plays. New ones grow, a few
// with each picture once the first are there.
void tendRing(GrassRing& ring, const float* mid, float detail, int allowed, bool all) {
  const float side = ring.step * static_cast<float>(ring.cells);
  const auto away = [&](int x, int z) {
    return std::hypot((static_cast<float>(x) + 0.5F) * side - mid[0], (static_cast<float>(z) + 0.5F) * side - mid[2]);
  };
  const auto wanted = [&](int x, int z) {
    const float d = away(x, z);
    return d - side * 0.75F < ring.radius && d + side * 0.75F > ring.inner * 0.72F;
  };
  const auto fine = [&](int x, int z) { return ring.inner <= 0 && away(x, z) < ring.radius * 0.45F * detail; };
  const auto suits = [](const GrassPatch& p) { return !p.stale && p.look == grassLook; };
  // A finer patch takes the place of the plain one once it has grown.
  // So does one that looks as the season and the weather do now.
  const auto finer = [&](const GrassPatch& p) {
    const bool fresh = suits(p);
    for (const GrassPatch& q : ring.patches)
      if (!q.growing && q.x == p.x && q.z == p.z && (suits(q) ? !fresh || (q.full && !p.full) : !fresh && ((q.full && !p.full) || (q.full == p.full && q.born > p.born)))) return true;
    return false;
  };
  for (GrassPatch& p : ring.patches) harvest(ring, p, false);
  for (size_t k = 0; k < ring.patches.size();) {
    GrassPatch& p = ring.patches[k];
    if (wanted(p.x, p.z) && !finer(p)) {
      k++;
      continue;
    }
    dropPatch(p);
    p = ring.patches.back();
    ring.patches.pop_back();
  }
  const int cx = static_cast<int>(std::floor(mid[0] / side)), cz = static_cast<int>(std::floor(mid[2] / side));
  // Bare places first, then those that have changed their look.
  for (int turn = 0; turn < 2; turn++)
  for (int r = 0; r <= kGrassAcross / 2 + 1 && allowed > 0; r++)
    for (int z = cz - r; z <= cz + r && allowed > 0; z++)
      for (int x = cx - r; x <= cx + r && allowed > 0; x += (z == cz - r || z == cz + r || r == 0) ? 1 : 2 * r) {
        if (!wanted(x, z)) continue;
        const bool full = fine(x, z);
        bool there = false;
        for (const GrassPatch& p : ring.patches) there |= p.x == x && p.z == z && (p.full || !full) && (!turn || suits(p));
        if (there) continue;
        GrassPatch p;
        static u32 born = 0;
        p.x = x, p.z = z, p.full = full, p.look = grassLook, p.born = ++born;
        growPatch(ring, p);
        ring.patches.push_back(p);
        allowed--;
        // The first time all of it is wanted at once: room for the next one.
        if (all)
          for (bool full16 = true; full16;) {
            for (int k = 0; k < 16; k++) full16 &= growings()[k].taken;
            if (full16)
              for (GrassPatch& q : ring.patches) harvest(ring, q, false);
          }
      }
  if (all)
    for (GrassPatch& p : ring.patches) harvest(ring, p, true);
}
