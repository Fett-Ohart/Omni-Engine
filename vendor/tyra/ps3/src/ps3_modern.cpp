/*
# TyraX PS3 target - the modern draw path on the RSX (docs/ps3-target.md, "The
# Modern look"): the same calls as the PC's (vendor/tyra/pc/src/pc_modern.hpp),
# so a game made for one runs on the other.
# Licensed under Apache License 2.0
#
# What differs from the PC's pc_modern_vk.cpp:
#  - the scene's colours are kept squeezed into 8 bits, and spread out again by
#    the passes over the finished picture (ps3_modern_finish.hpp);
#  - air and lamps are worked out for each corner of a mesh, not each dot;
#  - every value a fragment program reads is written into the program itself,
#    once a picture (tellPrograms): the chip has no other place for them;
#  - grass is made by the processor (ps3_modern_grass.hpp).
# The numbers of the look are the PC's. Change both.
#
# The Xbox 360 builds this file too (TYRA_XBOX360, docs/xbox360-target.md, "The
# Modern look"): its chip is of the same age. ../../xbox360/modern/rsx/rsx.h
# stands in for the kit's calls there.
*/

#include <malloc.h>
#include <sys/systime.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <map>
#include <mutex>
#include <vector>

#include "pc_internal.hpp"
#include "pc_modern.hpp"
#include "pc_paint.hpp"
#include "pc_style.hpp"
#include "../spu/grass.h"
#include "pc_modern_crowd.hpp"
#include "pc_modern_hide.hpp"
#include "pc_modern_lamp_shade.hpp"
#include "pc_modern_ripples.hpp"
#include "pc_modern_simpler.hpp"
#include "pc_modern_pace.hpp"
#include "ps3_gpu.hpp"
#include "ps3_large.hpp"
#include "ps3_orders.hpp"
#include "ps3_spu.hpp"
#ifdef TYRA_PS3_ADDON
#include "addon_first.hpp"
#else
static void addonBegin() {}  // when a game first uses the modern look
#endif

extern "C" size_t tyraPs3FreeRamBytes(void);
#define TYRA_PS3_PROGRAM(name) extern "C" const u8 name[];
TYRA_PS3_PROGRAM(ps3_m_mesh_vpo)
TYRA_PS3_PROGRAM(ps3_m_mesh_night_vpo)
TYRA_PS3_PROGRAM(ps3_m_skin_vpo)
TYRA_PS3_PROGRAM(ps3_m_skin_night_vpo)
TYRA_PS3_PROGRAM(ps3_m_shadow_vpo)
TYRA_PS3_PROGRAM(ps3_m_shadow_skin_vpo)
TYRA_PS3_PROGRAM(ps3_m_stand_vpo)
TYRA_PS3_PROGRAM(ps3_m_shadow_stand_vpo)
TYRA_PS3_PROGRAM(ps3_m_stands_vpo)
TYRA_PS3_PROGRAM(ps3_m_banks_mesh_vpo)
TYRA_PS3_PROGRAM(ps3_m_banks_mesh_night_vpo)
TYRA_PS3_PROGRAM(ps3_m_banks_skin_vpo)
TYRA_PS3_PROGRAM(ps3_m_banks_skin_night_vpo)
TYRA_PS3_PROGRAM(ps3_m_banks_fur_vpo)
TYRA_PS3_PROGRAM(ps3_m_banks_stand_vpo)
TYRA_PS3_PROGRAM(ps3_m_banks_stands_vpo)
TYRA_PS3_PROGRAM(ps3_m_banks_grass_vpo)
TYRA_PS3_PROGRAM(ps3_m_banks_night_grass_vpo)
TYRA_PS3_PROGRAM(ps3_m_banks_haze_vpo)
TYRA_PS3_PROGRAM(ps3_m_banks_sheet_vpo)
TYRA_PS3_PROGRAM(ps3_m_shadow_stands_vpo)
TYRA_PS3_PROGRAM(ps3_m_grass_vpo)
TYRA_PS3_PROGRAM(ps3_m_night_grass_vpo)
TYRA_PS3_PROGRAM(ps3_m_sky_vpo)
TYRA_PS3_PROGRAM(ps3_m_haze_vpo)
TYRA_PS3_PROGRAM(ps3_m_sheet_vpo)
TYRA_PS3_PROGRAM(ps3_m_screen_vpo)
TYRA_PS3_PROGRAM(ps3_m_fur_vpo)
TYRA_PS3_PROGRAM(ps3_m_fur_fpo)
TYRA_PS3_PROGRAM(ps3_m_fur_fine_fpo)
TYRA_PS3_PROGRAM(ps3_m_coat_fpo)
TYRA_PS3_PROGRAM(ps3_m_things_fpo)
TYRA_PS3_PROGRAM(ps3_m_aside_fpo)
TYRA_PS3_PROGRAM(ps3_m_worn_fpo)
TYRA_PS3_PROGRAM(ps3_m_shiny_fpo)
TYRA_PS3_PROGRAM(ps3_m_detail_fpo)
TYRA_PS3_PROGRAM(ps3_m_special_fpo)
TYRA_PS3_PROGRAM(ps3_m_special_leaves_fpo)
TYRA_PS3_PROGRAM(ps3_m_special_grass_fpo)
TYRA_PS3_PROGRAM(ps3_m_special_land_fpo)
TYRA_PS3_PROGRAM(ps3_m_leaves_fpo)
TYRA_PS3_PROGRAM(ps3_m_land_fpo)
TYRA_PS3_PROGRAM(ps3_m_stand_fpo)
TYRA_PS3_PROGRAM(ps3_m_special_stand_fpo)
TYRA_PS3_PROGRAM(ps3_m_glow_fpo)
TYRA_PS3_PROGRAM(ps3_m_water_fpo)
TYRA_PS3_PROGRAM(ps3_m_sea_fpo)
TYRA_PS3_PROGRAM(ps3_m_stream_fpo)
TYRA_PS3_PROGRAM(ps3_m_basin_fpo)
TYRA_PS3_PROGRAM(ps3_m_clear_fpo)
TYRA_PS3_PROGRAM(ps3_m_mirror_fpo)
TYRA_PS3_PROGRAM(ps3_m_sky_fpo)
TYRA_PS3_PROGRAM(ps3_m_sky_day_fpo)
TYRA_PS3_PROGRAM(ps3_m_sky_night_fpo)
TYRA_PS3_PROGRAM(ps3_m_strange_vpo)
#ifdef TYRA_XBOX360
TYRA_PS3_PROGRAM(x360_m_mesh_many_vpo)
TYRA_PS3_PROGRAM(x360_m_banks_mesh_many_vpo)
TYRA_PS3_PROGRAM(x360_m_banks_mesh_night_many_vpo)
TYRA_PS3_PROGRAM(x360_m_banks_stand_many_vpo)
TYRA_PS3_PROGRAM(x360_m_mesh_night_many_vpo)
TYRA_PS3_PROGRAM(x360_m_stand_many_vpo)
TYRA_PS3_PROGRAM(x360_m_shadow_many_vpo)
TYRA_PS3_PROGRAM(x360_m_shadow_stand_many_vpo)
#endif
TYRA_PS3_PROGRAM(ps3_m_veins_fpo)
TYRA_PS3_PROGRAM(ps3_m_ring_fpo)
TYRA_PS3_PROGRAM(ps3_m_planet_fpo)
TYRA_PS3_PROGRAM(ps3_m_whirl_fpo)
TYRA_PS3_PROGRAM(ps3_m_pillar_fpo)
TYRA_PS3_PROGRAM(ps3_m_plates_fpo)
TYRA_PS3_PROGRAM(ps3_m_storm_fpo)
TYRA_PS3_PROGRAM(ps3_m_grass_fpo)
TYRA_PS3_PROGRAM(ps3_m_none_fpo)
TYRA_PS3_PROGRAM(ps3_m_haze_fpo)
TYRA_PS3_PROGRAM(ps3_m_sheet_fpo)
TYRA_PS3_PROGRAM(ps3_m_rain_water_fpo)
TYRA_PS3_PROGRAM(ps3_m_banks_sky_fpo)
TYRA_PS3_PROGRAM(ps3_m_banks_sky_day_fpo)
TYRA_PS3_PROGRAM(ps3_m_banks_sky_night_fpo)
TYRA_PS3_PROGRAM(ps3_m_banks_storm_fpo)
TYRA_PS3_PROGRAM(ps3_m_banks_glow_fpo)
TYRA_PS3_PROGRAM(ps3_m_banks_window_fpo)
TYRA_PS3_PROGRAM(ps3_m_rain_sea_fpo)
TYRA_PS3_PROGRAM(ps3_m_rain_land_fpo)
TYRA_PS3_PROGRAM(ps3_m_holes_fpo)
TYRA_PS3_PROGRAM(ps3_m_screen_fpo)
TYRA_PS3_PROGRAM(ps3_m_copy_fpo)
TYRA_PS3_PROGRAM(ps3_m_corner_fpo)
TYRA_PS3_PROGRAM(ps3_m_rays_fpo)
TYRA_PS3_PROGRAM(ps3_m_beams_fpo)
TYRA_PS3_PROGRAM(ps3_m_soften_fpo)
TYRA_PS3_PROGRAM(ps3_m_small_fpo)
TYRA_PS3_PROGRAM(ps3_m_finish_fpo)
TYRA_PS3_PROGRAM(ps3_m_finish_ink_fpo)
TYRA_PS3_PROGRAM(ps3_m_blur_fpo)
TYRA_PS3_PROGRAM(ps3_m_smear_fpo)
TYRA_PS3_PROGRAM(ps3_m_flare_fpo)
TYRA_PS3_PROGRAM(ps3_m_heat_fpo)
TYRA_PS3_PROGRAM(ps3_m_window_fpo)
TYRA_PS3_PROGRAM(ps3_m_bounce_fpo)
TYRA_PS3_PROGRAM(ps3_m_eyes_fpo)
TYRA_PS3_PROGRAM(ps3_m_light_fpo)
TYRA_PS3_PROGRAM(ps3_m_lamp_shade_fpo)
TYRA_PS3_PROGRAM(ps3_m_lamp_air_fpo)
TYRA_PS3_PROGRAM(ps3_m_sharp_fpo)
TYRA_PS3_PROGRAM(ps3_m_eighth_fpo)
TYRA_PS3_PROGRAM(ps3_m_shiny_round_fpo)
TYRA_PS3_PROGRAM(ps3_m_detail_round_fpo)
TYRA_PS3_PROGRAM(ps3_m_special_round_fpo)

// Dots a side of each of the sun's three shadow maps. 2048 as on the PC: 32 MB
// of graphics memory with the fourth square of the picture they share.
#ifndef TYRA_PS3_MODERN_SHADOWS
#ifdef TYRA_XBOX360  // the largest that fits into the chip's fast memory
#define TYRA_PS3_MODERN_SHADOWS 1536
#else
#define TYRA_PS3_MODERN_SHADOWS 2048
#endif
#endif

namespace Tyra {
namespace Platform {
namespace Modern {
namespace {

using TyraPs3::gpu;

// ------------------------------------------------------------ a little maths

struct M4 {
  float m[16] = {};
};
struct V3 {
  float x, y, z;
};
M4 mul(const M4& a, const M4& b) {
  M4 r;
  for (int c = 0; c < 4; c++)
    for (int i = 0; i < 4; i++)
      for (int k = 0; k < 4; k++) r.m[c * 4 + i] += a.m[k * 4 + i] * b.m[c * 4 + k];
  return r;
}
V3 sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V3 unit(V3 a) {
  const float l = std::sqrt(std::max(dot(a, a), 1e-20F));
  return {a.x / l, a.y / l, a.z / l};
}
M4 lookAt(V3 eye, V3 at, V3 up) {
  const V3 f = unit(sub(at, eye)), s = unit(cross(f, up)), u = cross(s, f);
  return {{s.x, u.x, -f.x, 0, s.y, u.y, -f.y, 0, s.z, u.z, -f.z, 0, -dot(s, eye), -dot(u, eye), dot(f, eye), 1}};
}
void rowsOf(const M4& m, float* out, int rows) {
  for (int r = 0; r < rows; r++)
    for (int c = 0; c < 4; c++) out[r * 4 + c] = m.m[c * 4 + r];
}

// ------------------------------------------------------ the card's own memory

// The card may still read what the last pictures used, so memory goes back
// three pictures after it was let go.
struct Gone {
  void* memory;
  u32 when;
};
std::vector<Gone> gone;
u32 pictureNumber = 0;

// `main`: rather in main memory, for what the processor writes often and what
// is large but read once a picture.
void* cardMemory(u32 bytes, u32* offset, bool main = false) {
  void* m = TyraPs3::room(bytes, offset, main);
  // What was let go of waits three pictures for the chip. When there is no room
  // otherwise, rather wait for the chip right now: a shape that finds none stays
  // away for good. This picture's own may still be about to be drawn.
  if (!m && std::any_of(gone.begin(), gone.end(), [](const Gone& g) { return g.when != pictureNumber; })) {
    TyraPs3::finish();
    for (size_t k = 0; k < gone.size();)
      if (gone[k].when != pictureNumber) TyraPs3::freeRoom(gone[k].memory), gone[k] = gone.back(), gone.pop_back();
      else k++;
    m = TyraPs3::room(bytes, offset, main);
  }
  static bool said = false;
  if (!m && !said) std::printf("TyraX PS3: the modern look is out of memory (%u bytes wanted)\n", bytes), said = true;
  return m;
}
// The 360 writes to such memory in whole words only.
template <class From>
void putShorts(void* to, size_t many, From&& from) {
  u32* w = static_cast<u32*>(to);
  for (size_t k = 0; k < many; k += 2) *w++ = static_cast<u32>(from(k)) << 16 | (k + 1 < many ? static_cast<u32>(from(k + 1)) : 0U);
}
void letGo(void* memory) {
  if (memory) gone.push_back({memory, pictureNumber});
}
// For what is drawn into, which has to be graphics memory. A game that fills all
// of it with pictures and shapes may only light its first lamp afterwards, so
// some is held back for that from the start (keepSheets).
constexpr u32 kSheets = 18 << 20;  // the lens, two mirrors with their depth, lamps
void* sheetsKept = nullptr;
u32 sheetsLeft = 0;
void keepSheets() {
  u32 offset = 0;
  if (sheetsLeft && (sheetsKept = TyraPs3::room(sheetsLeft, &offset)) && TyraPs3::locationOf(offset) != GCM_LOCATION_RSX) TyraPs3::freeRoom(sheetsKept), sheetsKept = nullptr;
}
void* sheetMemory(u32 bytes, u32* offset) {
  if (sheetsKept) TyraPs3::freeRoom(sheetsKept), sheetsKept = nullptr;
  void* m = TyraPs3::room(bytes, offset);
  if (m && TyraPs3::locationOf(*offset) != GCM_LOCATION_RSX) TyraPs3::freeRoom(m), m = nullptr;
  static bool said = false;
  if (!m && !said) std::printf("TyraX PS3: no graphics memory left to draw into (%u bytes wanted); something is not shown\n", bytes), said = true;
  sheetsLeft -= std::min(sheetsLeft, bytes);
  keepSheets();
  return m;
}
void sweep() {
  // All the grass let go of twice in a row, after a jump, is more than there is
  // room for: rather wait once until the chip has read it.
  u32 held = 0;
  for (const Gone& g : gone) held += TyraPs3::roomBytes(g.memory);
  const bool now = held > (8U << 20);
  if (now) TyraPs3::finish();
  for (size_t k = 0; k < gone.size();)
    if (now || pictureNumber - gone[k].when > 3) TyraPs3::freeRoom(gone[k].memory), gone[k] = gone.back(), gone.pop_back();
    else k++;
}

// ------------------------------------------------------------------ programs

struct VertexSide {
  const rsxVertexProgram* vp = nullptr;
  void* code = nullptr;
  int fur, mud, row, view, wind, kind, tint, eye, near, drift, sun, sunColor, top, horizon, joint, lamp, lampColor, at, player, blade, year, banks, bankSize, bankMuch;
  void load(const u8* vpo) {
    vp = reinterpret_cast<const rsxVertexProgram*>(vpo);
    u32 size = 0;
    rsxVertexProgramGetUCode(vp, &code, &size);
    const auto find = [&](const char* name) {
      const rsxProgramConst* c = rsxVertexProgramGetConst(vp, name);
      return c && c->res == RSX_SHADER_RES_CONST ? static_cast<int>(c->index) : -1;
    };
    fur = find("uFur"), mud = find("uMud"), row = find("uRow[0]"), view = find("uView[0]"), wind = find("uWind"), kind = find("uKind"), tint = find("uTint");
    eye = find("uEye"), near = find("uNear[0]"), drift = find("uDrift"), sun = find("uSun"), sunColor = find("uSunColor");
    top = find("uTop"), horizon = find("uHorizon"), joint = find("uJoint[0]"), lamp = find("uLamp[0]"), lampColor = find("uLampColor[0]");
    at = find("uAt"), player = find("uPlayer"), blade = find("uBlade"), year = find("uYear"), banks = find("uBanks"), bankSize = find("uBankSize"), bankMuch = find("uBankMuch");
  }
  void use() const { rsxLoadVertexProgram(gpu(), vp, code); }
  static void set(int where, const float* v, u32 many = 1) {
    if (where >= 0) rsxLoadVertexProgramParameterBlock(gpu(), static_cast<u32>(where), many, v);
  }
};

struct FragmentSide {
  const rsxFragmentProgram* fp = nullptr;
  u32 offset = 0;
  void load(const u8* fpo) {
    fp = reinterpret_cast<const rsxFragmentProgram*>(fpo);
    void* code = nullptr;
    u32 size = 0;
    rsxFragmentProgramGetUCode(fp, &code, &size);
    void* placed = cardMemory(size, &offset);
    if (!placed) std::exit(1);
    std::memcpy(placed, code, size);
  }
  // Written into the program by the card itself, in its turn between two
  // draws. use() afterwards, so that the card reads the program anew.
  // Light, weather and each mirror's view go to all programs, but a picture is
  // drawn with a few of them. So set() only keeps the numbers, and use() writes
  // those that are others than what the program has.
  struct Number {
    char name[20];
    const rsxProgramConst* place;  // null: this program has none of that name
    float wanted[4], written[4];
    bool any, waits;  // has it ever been written; is `wanted` still to be
  };
  mutable std::vector<Number> numbers;
  mutable size_t next = 0;  // they are asked for in the same order each time
  mutable bool waits = false;
  Number& numberOf(const char* name) const {
    for (size_t k = 0; k < numbers.size(); k++, next++) {
      if (next >= numbers.size()) next = 0;
      if (!std::strcmp(numbers[next].name, name)) return numbers[next++];
    }
    Number n{};
    if (std::strlen(name) >= sizeof(n.name)) std::printf("TyraX PS3: %s is too long a name\n", name), std::exit(1);
    std::strcpy(n.name, name), n.place = rsxFragmentProgramGetConst(fp, name);
    numbers.push_back(n), next = numbers.size();
    return numbers.back();
  }
  void set(const char* name, const float* v) const {
    Number& n = numberOf(name);
    if (!n.place) return;
#ifndef TYRA_XBOX360
    if (n.place->rows) return rsxSetFragmentProgramParameter(gpu(), fp, n.place, v, offset, GCM_LOCATION_RSX);
#endif
    std::memcpy(n.wanted, v, sizeof(n.wanted));
    n.waits = !n.any || std::memcmp(n.wanted, n.written, sizeof(n.wanted)) != 0;
    waits = waits || n.waits;
  }
  void use() const {
    if (waits)
      for (Number& n : numbers)
        if (n.waits) {
          rsxSetFragmentProgramParameter(gpu(), fp, n.place, n.wanted, offset, GCM_LOCATION_RSX);
          std::memcpy(n.written, n.wanted, sizeof(n.wanted)), n.any = true, n.waits = false;
        }
    waits = false;
    rsxLoadFragmentProgramLocation(gpu(), fp, offset, GCM_LOCATION_RSX);
  }
};

enum VertexKind { kMesh, kMeshNight, kSkin, kSkinNight, kFurV, kShadow, kShadowSkin, kStandV, kShadowStand, kGrassV, kGrassNight, kSkyV, kStrangeV, kHazeV, kSheetV, kScreenV,
                  kStandMany, kShadowStandMany,  // many of one thing with one order
#ifdef TYRA_XBOX360
                  kMeshMany, kMeshNightMany, kShadowMany,
#endif
                  // With fog in banks (ps3_modern_banks.hpp).
                  kBanksMesh, kBanksMeshNight, kBanksSkin, kBanksSkinNight, kBanksFur, kBanksStand, kBanksStandMany, kBanksGrass, kBanksGrassNight, kBanksHaze, kBanksSheet,
#ifdef TYRA_XBOX360
                  kBanksMeshMany, kBanksMeshNightMany,
#endif
                  kVertexKinds };
// Things, people and plants have programs of their own, because each kind is
// cel shaded in its own measure (Scene::cel).
enum FragmentKind {
  kThings, kPeople, kWood, kAside, kShiny, kShinyPeople, kShinyWood, kDetail, kDetailPeople, kDetailWood, kSpecial, kSpecialPeople, kSpecialWood, kShinyRound, kShinyPeopleRound, kDetailRound, kDetailPeopleRound, kSpecialRound, kSpecialPeopleRound, kCoat, kWorn, kFurF, kFurFine, kLeaves, kSpecialLeaves, kStand, kSpecialStand, kLand, kSpecialLand, kGlow, kWindow, kWater, kSea, kStream, kBasin, kClear, kMirror, kSky, kSkyDay, kSkyNight, kVeins, kRing, kPlanet, kWhirl, kPillar, kPlates, kStorm, kGrassF, kSpecialGrass, kLit,
  kHazeF = kLit, kNone, kHoles, kLeafHoles, kScreenF, kCopy, kCorner, kRays, kBeams, kSoften, kSmall, kFinish, kFinishInk, kBlur, kSmear, kFlare, kHeat, kBounce, kEyes, kLight, kLampShade, kLampAir, kSharp, kEighth, kSheetF, kRainWater, kRainSea, kRainLand, kBanksSky, kBanksSkyDay, kBanksSkyNight, kBanksStorm, kBanksGlow, kBanksWindow, kFragmentKinds
};
VertexSide vertexSide[kVertexKinds];
FragmentSide fragmentSide[kFragmentKinds];

// ------------------------------------------------------------------ pictures

struct Picture {
  TyraPs3::TextureImage image;
  bool holes = false, taken = false;
};
std::vector<Picture> pictures;
int white = -1, even = -1;  // no picture, and no bumps
TyraPs3::TextureImage turfSheet, rockSheet, earthSheet, patchSheet, waveSheet, leafSheet, hashSheet, slabSheet, hairSheet, thinSheet, groundSheet, shadowSheet;
TyraPs3::TextureImage ringSheet[3];  // rings on the water; the chip may still read the last two
int ringNow = 0;
std::vector<Surface> surfaces;
std::vector<int> freeSurfaces;

int bitsOf(int v) {
  int n = 0;
  while ((1 << n) < v) n++;
  return n;
}

// The land as the processor knows it: heights, and where grass grows.
int groundTexels = 0;
float groundSize = 1, groundShift = 0.5F;
bool groundRolls = false;
std::vector<float> groundHigh;
std::vector<u8> groundGrass;
template <class T>
float groundLook(const std::vector<T>& from, float x, float z) {
  const int n = groundTexels;
  if (n <= 0) return 0;
  const float u = (x + groundShift) / groundSize * static_cast<float>(n) - 0.5F, v = (z + groundShift) / groundSize * static_cast<float>(n) - 0.5F;
  const float fu = std::floor(u), fv = std::floor(v), a = u - fu, b = v - fv;
  const auto at = [&](int i, int j) {
    if (groundRolls) i = ((i % n) + n) % n, j = ((j % n) + n) % n;
    else i = std::clamp(i, 0, n - 1), j = std::clamp(j, 0, n - 1);
    return static_cast<float>(from[static_cast<size_t>(j) * n + i]);
  };
  const int i = static_cast<int>(fu), j = static_cast<int>(fv);
  return (at(i, j) * (1 - a) + at(i + 1, j) * a) * (1 - b) + (at(i, j + 1) * (1 - a) + at(i + 1, j + 1) * a) * b;
}
float groundAt(float x, float z) { return groundLook(groundHigh, x, z); }
float grassAt(float x, float z) { return groundLook(groundGrass, x, z) / 255.0F; }

#include "ps3_modern_grass.hpp"

// -------------------------------------------------------------------- meshes

struct CardVertex {
  float at[3];
  u32 normal;  // 11, 11 and 10 bits; on the 360 bytes, x in the lowest
  float uv[2];
  u8 color[4];
};
static_assert(sizeof(CardVertex) == 28);
// The same in whole numbers of 16 bits: most shapes are small enough that a step
// of them can't be seen, and shapes are what fills the memory.
struct SmallVertex {
  s16 at[4];  // the fourth is of no use
  u32 normal;
  s16 uv[2];
  u8 color[4];
};
static_assert(sizeof(SmallVertex) == 20);
/** The shortest step, a half of a half and so on, that reaches `far` in 16 bits. */
float stepFor(float far) {
  int power = 0;
  std::frexp(std::max(far, 0.0001F) / 32000, &power);
  return std::ldexp(1.0F, std::max(power, -24));
}
struct Mesh {
  void *vertices = nullptr, *indices = nullptr, *skin = nullptr;
  void* orders = nullptr;  // what draws it once, to be called
  u32 ordersAt = 0;
  u32 vertexOffset = 0, indexOffset = 0, skinOffset = 0, count = 0;
  bool wide = false;  // 32-bit indices
  bool small = false;  // SmallVertex
  float box[8] = {0, 0, 0, 1, 1, 0, 0, 0};  // what the vertex programs call uBox and uSheet
  V3 centre{0, 0, 0}, half{0, 0, 0};
  float radius = 0;
  bool flat = false;  // all of it faces one way, so it can be a mirror
  V3 facing{0, 1, 0};
  std::vector<std::pair<V3, V3>> parts;  // of a wide level sheet: the boxes its triangles lie in
  bool stand = false;  // a far tree's flat stand-in (makeStandIn)
  u32 stiff = 0;    // so many corners, all on the first joint: `skin` is only made when it is drawn on one
  int rest = -1, restFrom = 0;  // with more joints than fit at once: the mesh that goes on, and its first joint
  // ps3_modern_share.hpp: a simpler shape has only a list of its own.
  int from = -1;        // whose corners it is drawn with; its `vertices` then stay empty
  bool lent = false;    // `skin` is that one's too
  bool jointed = false;  // `skin` came with the shape
  u32 users = 0, corners = 0;  // who is drawn with its corners, and how many there are
  u64 key = 0;          // what the corners are; 0: nobody can share them
};
// The chip's room for them, three numbers of four each.
#ifdef TYRA_XBOX360
constexpr int kJointsMost = 53;
#else
constexpr int kJointsMost = 60;
#endif
std::vector<Mesh> meshes;
std::vector<int> freeMeshes;

std::vector<std::pair<V3, V3>> partsOf(const Mesh& m, const std::vector<Vertex>& v, const std::vector<uint32_t>& corners);  // pc_modern_mirror.hpp
void writeOrders(Mesh& m) {
  // Its orders, written with the kit's own calls into a place that stays.
  const u32 words = 32 + m.count / 256 + m.count / 256 / 2047;
  if ((m.orders = cardMemory(words * 4, &m.ordersAt, true)) && TyraPs3::locationOf(m.ordersAt) != GCM_LOCATION_RSX) {
    gcmContextData own = *gpu();
    own.begin = own.current = static_cast<u32*>(m.orders), own.end = own.begin + words;
    m.ordersAt = TyraPs3::placeOf(m.ordersAt);
    rsxDrawIndexArray(&own, GCM_TYPE_TRIANGLES, TyraPs3::placeOf(m.indexOffset), m.count, m.wide ? GCM_INDEX_TYPE_32B : GCM_INDEX_TYPE_16B, TyraPs3::locationOf(m.indexOffset));
    rsxSetReturnCommand(&own);
  } else {
    letGo(m.orders), m.orders = nullptr;
  }
}
// A large shape may bring the same corner many times, as trees made of leaves
// do. `first`: each different one, as its place in v; `now`: which of those each
// corner is. False, and both empty: hardly any.
bool alikeCorners(const std::vector<Vertex>& v, std::vector<u32>& first, std::vector<u32>& now) {
  if (v.size() < 16384) return false;
  size_t slots = 1;
  while (slots < v.size() * 3 / 2) slots *= 2;
  std::vector<u32> table(slots, ~0U);
  now.resize(v.size());
  for (size_t k = 0; k < v.size(); k++) {
    u32 words[sizeof(Vertex) / 4], h = 2166136261U;
    static_assert(sizeof(Vertex) % 4 == 0);
    std::memcpy(words, &v[k], sizeof(words));
    for (u32 w : words) h = (h ^ w) * 16777619U, h ^= h >> 15;
    size_t at = h & (slots - 1);
    while (table[at] != ~0U && std::memcmp(&v[first[table[at]]], &v[k], sizeof(Vertex)) != 0) at = (at + 1) & (slots - 1);
    if (table[at] == ~0U) table[at] = static_cast<u32>(first.size()), first.push_back(static_cast<u32>(k));
    now[k] = table[at];
  }
  if (first.size() < v.size() - v.size() / 10) return true;
  first = {}, now = {};
  return false;
}
#include "ps3_modern_share.hpp"
Mesh upload(const std::vector<Vertex>& v, const std::vector<uint32_t>& i) {
  Mesh m;
  if (v.empty() || i.empty()) return m;
  V3 lo{1e9F, 1e9F, 1e9F}, hi{-1e9F, -1e9F, -1e9F};
  bool skinned = false, stiff = false;
  for (const Vertex& q : v) {
    lo = {std::min(lo.x, q.pos[0]), std::min(lo.y, q.pos[1]), std::min(lo.z, q.pos[2])};
    hi = {std::max(hi.x, q.pos[0]), std::max(hi.y, q.pos[1]), std::max(hi.z, q.pos[2])};
    stiff = stiff || q.weights[0];
    skinned = skinned || (q.weights[0] && (q.weights[0] != 255 || q.joints[0]));
  }
  m.centre = {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2}, m.half = {(hi.x - lo.x) / 2, (hi.y - lo.y) / 2, (hi.z - lo.z) / 2};
  for (const Vertex& q : v) {
    const V3 d = sub({q.pos[0], q.pos[1], q.pos[2]}, m.centre);
    m.radius = std::max(m.radius, dot(d, d));
  }
  m.radius = std::sqrt(m.radius);
  m.facing = {v[0].normal[0], v[0].normal[1], v[0].normal[2]}, m.flat = true;
  for (const Vertex& q : v) m.flat = m.flat && dot(m.facing, {q.normal[0], q.normal[1], q.normal[2]}) > 0.9999F * dot(m.facing, m.facing);
  if (m.flat && m.facing.y > 0.99F && m.radius > 4) m.parts = partsOf(m, v, i);
  if (shareCorners(m, v, i, stiff, skinned)) return m;
  std::vector<u32> first, now;
  const bool fewer = alikeCorners(v, first, now);
  const size_t corners = fewer ? first.size() : v.size();
  const auto corner = [&](size_t k) -> const Vertex& { return v[fewer ? first[k] : k]; };
  const auto index = [&](size_t k) { return fewer ? now[i[k]] : i[k]; };
  m.wide = corners > 65535;
  // As makeStandIn() makes them, and nothing else: a table top is four corners too.
  m.stand = v.size() == 4 && v[0].uv[0] == -1 && v[1].uv[0] == -2 && v[2].uv[0] == -2 && v[3].uv[0] == -1;
#ifndef TYRA_XBOX360
  float sheet = 0;
  for (const Vertex& q : v) sheet = std::max({sheet, std::fabs(q.uv[0]), std::fabs(q.uv[1])});
  // Half a millimetre at most, and a quarter of a dot of a picture 1024 wide.
  const float step = stepFor(std::max({m.half.x, m.half.y, m.half.z}) + 0.001F), across = stepFor(sheet);
  m.small = !m.stand && step <= 1.0F / 1024 && across <= 1.0F / 2048;
  // The middle lies on a step too, so that the edges of neighbours still meet.
  if (m.small) m.box[0] = std::round(m.centre.x / step) * step, m.box[1] = std::round(m.centre.y / step) * step, m.box[2] = std::round(m.centre.z / step) * step, m.box[3] = step, m.box[4] = across;
#endif
  auto* to = static_cast<u8*>(cardMemory(static_cast<u32>(corners * (m.small ? sizeof(SmallVertex) : sizeof(CardVertex))), &m.vertexOffset));
  void* ix = cardMemory(static_cast<u32>(i.size() * (m.wide ? 4 : 2)), &m.indexOffset);
  if (!to || !ix) {
    if (to) TyraPs3::freeRoom(to);
    if (ix) TyraPs3::freeRoom(ix);
    return m;
  }
  m.vertices = to, m.indices = ix, m.count = static_cast<u32>(i.size()), m.corners = static_cast<u32>(corners);
  for (size_t at = 0; at < corners; at++) {
    const Vertex& q = corner(at);
    CardVertex c;
    std::memcpy(c.at, q.pos, 12);
    const auto part = [&](int k, float most) { return static_cast<u32>(static_cast<s32>(std::lround(std::clamp(q.normal[k], -1.0F, 1.0F) * most))); };
#ifdef TYRA_XBOX360
    c.normal = (part(0, 127) & 255U) | (part(1, 127) & 255U) << 8 | (part(2, 127) & 255U) << 16;
#else
    c.normal = (part(0, 1023) & 2047U) | (part(1, 1023) & 2047U) << 11 | part(2, 511) << 22;
#endif
    c.uv[0] = q.uv[0], c.uv[1] = q.uv[1];
    std::memcpy(c.color, q.color, 4);
    if (!m.small) {
      std::memcpy(to, &c, sizeof c), to += sizeof c;
      continue;
    }
    const auto whole = [](float x) { return static_cast<s16>(static_cast<s32>(x + (x < 0 ? -0.5F : 0.5F))); };
    SmallVertex n{};
    for (int k = 0; k < 3; k++) n.at[k] = whole((q.pos[k] - m.box[k]) / m.box[3]);
    n.normal = c.normal, n.uv[0] = whole(q.uv[0] / m.box[4]), n.uv[1] = whole(q.uv[1] / m.box[4]);
    std::memcpy(n.color, q.color, 4);
    std::memcpy(to, &n, sizeof n), to += sizeof n;
  }
  writeOrders(m);
  if (m.wide)
    for (size_t k = 0; k < i.size(); k++) static_cast<u32*>(ix)[k] = index(k);
  else
    putShorts(ix, i.size(), index);
  if (stiff && !skinned) m.stiff = static_cast<u32>(corners);
  if (skinned) {
    auto* s = static_cast<u8*>(cardMemory(static_cast<u32>(corners * 8), &m.skinOffset));
    m.skin = s, m.jointed = s != nullptr;
    if (s)
      for (size_t at = 0; at < corners; at++) {
        const Vertex& q = corner(at);
        // A joint without weight may be any number, also one past the last the
        // chip has room for: what it reads there times 0 is not always 0.
        for (int k = 0; k < 4; k++) s[k] = q.weights[k] ? q.joints[k] : 0, s[k + 4] = q.weights[k];
        s += 8;
      }
  }
  return m;
}
void dropMesh(Mesh& m) {
  handOver(m);
  letGo(m.vertices), letGo(m.indices), letGo(m.orders);
  if (!m.lent) letGo(m.skin);
  m = {};
}
#ifndef TYRA_XBOX360
/** While a game loads, shapes and pictures often find the chip's memory full and stay
 * in main memory. Once there is room again they move over, some with each picture. What
 * can't yet moves up to earlier blocks of main memory, so that the last ones empty
 * and the program gets them back. */
void moveHome(float frameMs) {
  constexpr u32 kLooks = 256;
  // A megabyte for each sixtieth of a second that a picture takes.
  const u32 most = static_cast<u32>(std::clamp(frameMs / 16.7F, 1.0F, 6.0F) * 1048576);
  static size_t next = 0;
  u32 moved = 0;
  const auto move = [&](void*& memory, u32& offset) {
    if (!memory || TyraPs3::locationOf(offset) == GCM_LOCATION_RSX) return false;
    u32 at = 0;
    void* to = TyraPs3::betterRoom(memory, &at);
    if (!to) to = TyraPs3::betterRoom(memory, &at, true);
    if (!to) return false;
    moved += TyraPs3::roomBytes(to), letGo(memory), memory = to, offset = at;
    return true;
  };
  for (u32 k = 0; k < kLooks && k < meshes.size() && moved < most; k++) {
    next = (next + 1) % meshes.size();
    Mesh& m = meshes[next];
    if (move(m.vertices, m.vertexOffset) && m.users) tellUsers(static_cast<int>(next));
    if (!m.lent && move(m.skin, m.skinOffset) && m.users) tellUsers(static_cast<int>(next));
    if (move(m.indices, m.indexOffset)) letGo(m.orders), m.orders = nullptr, writeOrders(m);
    else if (m.orders) {
      u32 at = m.ordersAt | 0x80000000U;
      if (void* to = TyraPs3::betterRoom(m.orders, &at, true)) letGo(m.orders), m.orders = to, m.ordersAt = TyraPs3::placeOf(at);
    }
  }
  // Pictures are larger than most shapes: one that stayed kept a whole block from going back.
  static size_t nextPicture = 0;
  for (size_t k = 0; k < 32 && k < pictures.size() && moved < most; k++) {
    nextPicture = (nextPicture + 1) % pictures.size();
    TyraPs3::TextureImage& image = pictures[nextPicture].image;
    move(image.memory, image.offset);
  }
  // Grass comes and goes, and is never drawn from anywhere else.
  static size_t nextPatch = 0;
  nextPatch++;
  for (GrassRing& r : grassRings) {
    if (r.patches.empty()) continue;
    GrassPatch& p = r.patches[nextPatch % r.patches.size()];
    u32 at = 0;
    if (p.memory && TyraPs3::locationOf(p.offset) != GCM_LOCATION_RSX)
      if (void* to = TyraPs3::betterRoom(p.memory, &at, true)) letGo(p.memory), p.memory = to, p.offset = at;
  }
}
#else
void moveHome(float) {}
#endif

// Lists that an SPU may fetch start on a line of theirs.
template <class T>
struct OnLines {
  using value_type = T;
  OnLines() = default;
  template <class U>
  OnLines(const OnLines<U>&) {}
  T* allocate(size_t n) { return static_cast<T*>(::operator new(n * sizeof(T), std::align_val_t(128))); }
  void deallocate(T* p, size_t) { ::operator delete(p, std::align_val_t(128)); }
  template <class U>
  bool operator==(const OnLines<U>&) const { return true; }
  template <class U>
  bool operator!=(const OnLines<U>&) const { return false; }
};
// So many of a group, one after the other in its list: a game puts together
// what stands together, so most can be passed over at once.
constexpr size_t kFlock = 16;
struct Flock {
  V3 centre, half;
  float radius, biggest;
};
struct Group {
  std::vector<Instance, OnLines<Instance>> list;
  V3 centre{0, 0, 0}, half{0, 0, 0};
  float radius = -1, biggest = 1;  // radius < 0: ask each one
  std::vector<Flock> flocks;       // of a large one; empty: ask each one
  struct alignas(16) Spot {
    float v[4];
    float operator[](int k) const { return v[k]; }
  };
  std::vector<Spot> spots;  // with them: where each stands, and its size
  u32 edition = 0;                 // another number whenever the list changes
};
u32 newEdition() {
  static u32 last = 0;
  return ++last;
}
std::vector<Group> groups;
std::vector<int> freeGroups;
// Simple shapes inside hills and houses (ps3_modern_hide.hpp).
struct Hider {
  std::vector<float, OnLines<float>> points;
  std::vector<uint32_t, OnLines<uint32_t>> triangles;
  V3 centre{0, 0, 0};
  float radius = 0;
};
std::vector<Hider> hiders;
std::vector<int> freeHiders;
std::vector<std::pair<int, int>> hiding;  // this picture's, and where they stand
HidePicture hidden;
float sizeOf(const Instance& at) {
  const float* r = at.rows;
  float grow = 0;
  for (int k = 0; k < 3; k++) grow = std::max(grow, r[k] * r[k] + r[k + 4] * r[k + 4] + r[k + 8] * r[k + 8]);
  return std::sqrt(grow);
}
// Where they stand, without how large they are.
Flock flockOf(const Instance* from, size_t many) {
  V3 lo{1e9F, 1e9F, 1e9F}, hi{-1e9F, -1e9F, -1e9F};
  Flock f;
  f.biggest = 0;
  for (size_t k = 0; k < many; k++) {
    const float* r = from[k].rows;
    lo = {std::min(lo.x, r[3]), std::min(lo.y, r[7]), std::min(lo.z, r[11])};
    hi = {std::max(hi.x, r[3]), std::max(hi.y, r[7]), std::max(hi.z, r[11])};
    f.biggest = std::max(f.biggest, sizeOf(from[k]));
  }
  f.centre = {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2};
  f.half = sub(hi, f.centre), f.radius = std::sqrt(dot(f.half, f.half));
  return f;
}
Group grouped(const std::vector<Instance>& list) {
  Group g;
  g.edition = newEdition();
  g.list.assign(list.begin(), list.end());
  if (list.empty()) return g;
  const Flock all = flockOf(list.data(), list.size());
  g.centre = all.centre, g.half = all.half, g.radius = all.radius, g.biggest = all.biggest;
  if (list.size() >= kFlock * 2) {
    g.flocks.reserve((list.size() + kFlock - 1) / kFlock);
    for (size_t k = 0; k < list.size(); k += kFlock) g.flocks.push_back(flockOf(&list[k], std::min(kFlock, list.size() - k)));
    g.spots.reserve(list.size());
    for (const Instance& at : list) g.spots.push_back({{at.rows[3], at.rows[7], at.rows[11], sizeOf(at)}});
  }
  return g;
}

std::vector<Draw> draws;
std::vector<float> joints;  // this picture's, three rows a joint
std::map<int, float> muddyJoints;  // how high up mud reaches, by a skin's first joint (addSkin)
#ifdef TYRA_PS3_ADDON
#include "addon_crowd.hpp"
#else
#include "ps3_modern_crowd.hpp"
#endif
Stats counted, shown;
int ordersSent = 0;  // one for each thing in each view

// Which part of the picture is being drawn, and what each has sent to the chip:
// one line every five seconds, beside the speed (countFrame in ps3_platform.cpp).
constexpr int kStages = 24;
struct Stage {
  const char* name;
  size_t triangles;
  int things;
  u64 took;
} stages[kStages] = {};
int stageNow = -1, stagePictures = 0;
size_t stageTriangles = 0;
int stageThings = 0;
u64 stageFrom = 0;
void stage(const char* name) {
  const u64 now = sysGetSystemTime();
  if (stageNow >= 0) {
    Stage& s = stages[stageNow];
    s.triangles += counted.triangles - stageTriangles, s.things += ordersSent - stageThings, s.took += now - stageFrom;
  }
  stageFrom = now, stageTriangles = counted.triangles, stageThings = ordersSent, stageNow = -1;
  if (!name) return;
  TyraPs3::doingNow = name;
  for (int k = 0; k < kStages && stageNow < 0; k++)
    if (!stages[k].name || stages[k].name == name) stages[k].name = name, stageNow = k;
}
// TYRA_PS3_MEMORY=1: what the graphics chip's memory holds, every ten seconds.
void tellMemory() {
  static const bool on = std::getenv("TYRA_PS3_MEMORY") != nullptr;
  static u64 next = 0;
  if (!on || sysGetSystemTime() < next) return;
  next = sysGetSystemTime() + 10000000;
  constexpr double mega = 1048576;
  u32 all = 0;
  int many = 0;
  std::map<std::pair<int, u32>, std::pair<int, u32>> sizes;  // width and format: how many, and their bytes
  for (const Picture& p : pictures) {
    const u32 bytes = TyraPs3::roomBytes(p.image.memory);
    if (!bytes) continue;
    all += bytes, many++;
    auto& s = sizes[{p.image.width, bytes}];
    s.first++, s.second += bytes;
  }
  std::printf("graphics memory: %d pictures %.1f MB", many, all / mega);
  std::vector<std::pair<u32, std::pair<int, int>>> most;
  for (const auto& [size, s] : sizes) most.push_back({s.second, {s.first, size.first}});
  std::sort(most.rbegin(), most.rend());
  for (size_t k = 0; k < most.size() && k < 8; k++) std::printf("%s%d of %d wide %.1f", k ? ", " : " (", most[k].second.first, most[k].second.second, most[k].first / mega);
  u32 corners = 0, indices = 0, skins = 0, orders = 0, shared = 0;
  many = 0;
  std::vector<std::pair<u32, size_t>> heavy;
  for (size_t k = 0; k < meshes.size(); k++) {
    const Mesh& m = meshes[k];
    const u32 v = TyraPs3::roomBytes(m.vertices), i = TyraPs3::roomBytes(m.indices), s = m.lent ? 0 : TyraPs3::roomBytes(m.skin);
    if (i) heavy.push_back({v + i + s, k}), many++;
    if (m.from >= 0) shared += m.corners * ((m.small ? sizeof(SmallVertex) : sizeof(CardVertex)) + (m.lent ? 8 : 0));
    corners += v, indices += i, skins += s, orders += TyraPs3::roomBytes(m.orders);
  }
  std::sort(heavy.rbegin(), heavy.rend());
  std::printf("); %d shapes: corners %.1f MB, indices %.1f, joints %.1f, orders %.1f (", many, corners / mega, indices / mega, skins / mega, orders / mega);
  for (size_t k = 0; k < heavy.size() && k < 12; k++) std::printf("%s%.2f", k ? " " : "", heavy[k].first / mega);
  u32 grass = 0;
  for (const GrassRing& r : grassRings)
    for (const GrassPatch& p : r.patches) grass += TyraPs3::roomBytes(p.memory);
  std::printf("); without sharing corners %.1f MB more; grass %.1f MB; on its way out %.1f MB\n", shared / mega, grass / mega, [] {
    u32 n = 0;
    for (const Gone& g : gone) n += TyraPs3::roomBytes(g.memory);
    return n / 1048576.0;
  }());
}
void tellStages() {
  tellMemory();
  static u64 since = sysGetSystemTime();
  stagePictures++;
  if (sysGetSystemTime() - since < 5000000) return;
  const double each = 1.0 / stagePictures;
  char line[1200];
  size_t n = 0;
  for (Stage& s : stages) {
    if (s.name && (s.took * each > 100 || s.triangles) && n < sizeof(line) - 90)
      n += static_cast<size_t>(std::snprintf(line + n, sizeof(line) - n, "%s%s %.1f ms, %.0f orders, %.0f thousand triangles", n ? "; " : "", s.name, s.took * each / 1000, s.things * each, static_cast<double>(s.triangles) * each / 1000));
    s.triangles = 0, s.things = 0, s.took = 0;
  }
  if (n) std::printf("TyraX PS3: each picture: %s\n", line);
  since = sysGetSystemTime(), stagePictures = 0;
}
#include "ps3_modern_pace.hpp"

// ----------------------------------------------- pictures made at the start

u16 halfOf(float f) {
  union {
    float f;
    u32 u;
  } in{f};
  const u32 sign = (in.u >> 16) & 0x8000U;
  const int e = static_cast<int>((in.u >> 23) & 255) - 112;
  if (e <= 0) return static_cast<u16>(sign);
  if (e >= 31) return static_cast<u16>(sign | 0x7BFFU);
  return static_cast<u16>(sign | (static_cast<u32>(e) << 10) | ((in.u >> 13) & 1023U));
}

void makeSheets() {
  Pc::doing("painting the land's pictures");
  using Painted::kSide;
  TyraPs3::makeTexture(turfSheet, Painted::turf().data(), kSide, kSide, true);
  TyraPs3::makeTexture(rockSheet, Painted::rock().data(), kSide, kSide, true);
  TyraPs3::makeTexture(earthSheet, Painted::earth().data(), kSide, kSide, true);

  // Four hashes for each of 256 x 256 whole places, the first makeHashes() of
  // pc_modern_vk.cpp, and noise made of them.
  Roll roll{0x9E3779B9U};
  std::vector<u8> four(256 * 256 * 4);
  hashes.resize(256 * 256);
  for (int k = 0; k < 256 * 256; k++) {
    const auto place = [](int i) { return static_cast<float>(i < 128 ? i : i - 256); };
    hashes[static_cast<size_t>(k)] = hashAt(place(k % 256), place(k / 256));
    four[static_cast<size_t>(k) * 4] = static_cast<u8>(hashes[static_cast<size_t>(k)] * 255.99F);
    for (int c = 1; c < 4; c++) four[static_cast<size_t>(k) * 4 + c] = static_cast<u8>(roll() * 255.99F);
  }
  TyraPs3::makeTexture(hashSheet, four.data(), 256, 256, false);

  // As makePatches() in pc_modern_vk.cpp: fbm, 64 cells a side, repeating.
  // Red: that; green: one plain layer of noise. And the slopes of the first
  // for waves.
  constexpr int n = kPatchSide;
  static const int turn[4][2] = {{1, 0}, {2, 1}, {4, 2}, {8, 4}};
  std::vector<float> hash(kPatchCells * kPatchCells * 4), sum(static_cast<size_t>(n) * n);
  roll.s = 0x9E3779B9U;
  for (float& h : hash) h = roll();
  patchesRed.resize(sum.size());
  const auto plain = [](float a, float b) {
    const int i = static_cast<int>(a), j = static_cast<int>(b);
    float f = a - static_cast<float>(i), g = b - static_cast<float>(j);
    f = f * f * (3 - 2 * f), g = g * g * (3 - 2 * g);
    const auto h = [](int p, int q) { return hashes[static_cast<size_t>((q & (kPatchCells - 1)) * 256 + (p & (kPatchCells - 1)))]; };
    return (h(i, j) * (1 - f) + h(i + 1, j) * f) * (1 - g) + (h(i, j + 1) * (1 - f) + h(i + 1, j + 1) * f) * g;
  };
  const auto layer = [&](float a, float b, int k) {
    const int i = static_cast<int>(std::floor(a)), j = static_cast<int>(std::floor(b));
    float f = a - static_cast<float>(i), g = b - static_cast<float>(j);
    f = f * f * (3 - 2 * f), g = g * g * (3 - 2 * g);
    const auto h = [&](int p, int q) { return hash[static_cast<size_t>(((q & (kPatchCells - 1)) * kPatchCells + (p & (kPatchCells - 1))) * 4 + k)]; };
    return (h(i, j) * (1 - f) + h(i + 1, j) * f) * (1 - g) + (h(i, j + 1) * (1 - f) + h(i + 1, j + 1) * f) * g;
  };
  std::vector<u8> sheet(sum.size() * 4), waves(sum.size() * 4);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      const float u = (static_cast<float>(x) + 0.5F) * kPatchCells / n, v = (static_cast<float>(y) + 0.5F) * kPatchCells / n;
      float all = 0, part = 0.5F;
      for (int k = 0; k < 4; k++, part *= 0.5F)
        all += part * layer(static_cast<float>(turn[k][0]) * u + static_cast<float>(turn[k][1]) * v + 0.37F * static_cast<float>(k),
                            static_cast<float>(turn[k][0]) * v - static_cast<float>(turn[k][1]) * u + 0.61F * static_cast<float>(k), k);
      const auto at = static_cast<size_t>(y) * n + x;
      sum[at] = all;
      patchesRed[at] = static_cast<u8>(all * 255 + 0.5F);
      sheet[at * 4 + 1] = static_cast<u8>(plain(u, v) * 255 + 0.5F);
    }
  const auto slope = [&](float a, float b) {  // per cell; six up and down fill the byte
    return static_cast<u8>(std::clamp((a - b) * n / (2.0F * kPatchCells) / 6.0F + 0.5F, 0.0F, 1.0F) * 255 + 0.5F);
  };
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      const auto at = static_cast<size_t>(y) * n + x;
      const auto s = [&](int i, int j) { return sum[static_cast<size_t>(j & (n - 1)) * n + (i & (n - 1))]; };
      sheet[at * 4] = patchesRed[at], sheet[at * 4 + 2] = 0, sheet[at * 4 + 3] = 255;
      waves[at * 4] = slope(s(x + 1, y), s(x - 1, y)), waves[at * 4 + 1] = slope(s(x, y + 1), s(x, y - 1));
      waves[at * 4 + 2] = 0, waves[at * 4 + 3] = 255;
    }
  TyraPs3::makeTexture(patchSheet, sheet.data(), n, n, true);
  TyraPs3::makeTexture(waveSheet, waves.data(), n, n, true);

  // Flagstones, 16 x 16, repeating: the PC's terrain() works them out for each
  // dot. How far a dot is from the gap, how bright its stone is, and which
  // stones are gone.
  {
    constexpr int kSide = 512, kStones = 16;
    std::vector<u8> slab(kSide * kSide * 4, 255);
    const auto of = [](int i, int j, int which) { return hashes[static_cast<size_t>((j & (kStones - 1)) * 256 + (i & (kStones - 1)) + which * 32)]; };
    for (int y = 0; y < kSide; y++)
      for (int x = 0; x < kSide; x++) {
        const float u = (static_cast<float>(x) + 0.5F) * kStones / kSide, w = (static_cast<float>(y) + 0.5F) * kStones / kSide;
        const int ci = static_cast<int>(u), cj = static_cast<int>(w);
        float one = 9, two = 9;
        int mi = 0, mj = 0;
        for (int j = cj - 1; j <= cj + 1; j++)
          for (int i = ci - 1; i <= ci + 1; i++) {
            const float dx = u - static_cast<float>(i) - 0.2F - 0.6F * of(i, j, 0), dy = w - static_cast<float>(j) - 0.2F - 0.6F * of(i, j, 1), far = dx * dx + dy * dy;
            if (far < one) two = one, one = far, mi = i, mj = j;
            else two = std::min(two, far);
          }
        u8* to = &slab[static_cast<size_t>(y * kSide + x) * 4];
        to[0] = static_cast<u8>(std::min(std::sqrt(two) - std::sqrt(one), 1.0F) * 255), to[1] = static_cast<u8>(of(mi, mj, 2) * 255), to[2] = static_cast<u8>(of(mi, mj, 3) * 255);
      }
    TyraPs3::makeTexture(slabSheet, slab.data(), kSide, kSide, true);
  }

  // Sixteen cards of leaves: leafHole() in modern_leaf.glsl. How far inside a
  // leaf each dot is, so that the edge stays sharp from close by.
  constexpr int kLeaf = 1024, kCard = kLeaf / 4;
  std::vector<u8> leaf(static_cast<size_t>(kLeaf) * kLeaf * 4, 255);
  float spin[16], deep[16];
  for (int k = 0; k < 16; k++) spin[k] = roll() * 6.28F, deep[k] = 0.7F + 0.3F * roll();
  for (int y = 0; y < kLeaf; y++)
    for (int x = 0; x < kLeaf; x++) {
      const int k = y / kCard * 4 + x / kCard;
      const float qx = (static_cast<float>(x % kCard) + 0.5F) / kCard * 2 - 1, qy = (static_cast<float>(y % kCard) + 0.5F) / kCard * 2 - 1;
      const float a = std::atan2(qy, qx) + spin[k], edge = 0.52F + 0.40F * std::fabs(std::cos(a * 3.5F)) * deep[k];
      leaf[(static_cast<size_t>(y) * kLeaf + x) * 4 + 3] = static_cast<u8>(std::clamp((edge - std::sqrt(qx * qx + qy * qy)) * 4 + 0.5F, 0.0F, 1.0F) * 255 + 0.5F);
    }
  TyraPs3::makeTexture(leafSheet, leaf.data(), kLeaf, kLeaf, true);
}

bool sheetsFor(int w, int h);
void makeHazeSheet();
// Before the first shape or picture: what the chip draws into and its programs
// must lie in graphics memory, and a large game fills that.
void prepare() {
  static bool done = false;
  if (done) return;
  done = true;
  addonBegin();
#ifdef TYRA_XBOX360  // what its other processors do (x360_jobs.cpp)
  TyraPs3::Spu::does(OmniSpu::kGrow, growJob), TyraPs3::Spu::does(OmniSpu::kPose, poseJob);
#endif
  const u8* v[] = {ps3_m_mesh_vpo, ps3_m_mesh_night_vpo, ps3_m_skin_vpo, ps3_m_skin_night_vpo, ps3_m_fur_vpo, ps3_m_shadow_vpo, ps3_m_shadow_skin_vpo, ps3_m_stand_vpo, ps3_m_shadow_stand_vpo, ps3_m_grass_vpo, ps3_m_night_grass_vpo, ps3_m_sky_vpo, ps3_m_strange_vpo, ps3_m_haze_vpo, ps3_m_sheet_vpo, ps3_m_screen_vpo,
#ifdef TYRA_XBOX360
                   x360_m_stand_many_vpo, x360_m_shadow_stand_many_vpo, x360_m_mesh_many_vpo, x360_m_mesh_night_many_vpo, x360_m_shadow_many_vpo,
#else
                   ps3_m_stands_vpo, ps3_m_shadow_stands_vpo,
#endif
                   ps3_m_banks_mesh_vpo, ps3_m_banks_mesh_night_vpo, ps3_m_banks_skin_vpo, ps3_m_banks_skin_night_vpo, ps3_m_banks_fur_vpo, ps3_m_banks_stand_vpo,
#ifdef TYRA_XBOX360
                   x360_m_banks_stand_many_vpo,
#else
                   ps3_m_banks_stands_vpo,
#endif
                   ps3_m_banks_grass_vpo, ps3_m_banks_night_grass_vpo, ps3_m_banks_haze_vpo, ps3_m_banks_sheet_vpo,
#ifdef TYRA_XBOX360
                   x360_m_banks_mesh_many_vpo, x360_m_banks_mesh_night_many_vpo,
#endif
  };
  for (int k = 0; k < kVertexKinds; k++) vertexSide[k].load(v[k]);
  const u8* f[] = {ps3_m_things_fpo, ps3_m_things_fpo, ps3_m_things_fpo, ps3_m_aside_fpo, ps3_m_shiny_fpo, ps3_m_shiny_fpo, ps3_m_shiny_fpo, ps3_m_detail_fpo, ps3_m_detail_fpo, ps3_m_detail_fpo, ps3_m_special_fpo, ps3_m_special_fpo, ps3_m_special_fpo, ps3_m_shiny_round_fpo, ps3_m_shiny_round_fpo, ps3_m_detail_round_fpo, ps3_m_detail_round_fpo, ps3_m_special_round_fpo, ps3_m_special_round_fpo, ps3_m_coat_fpo, ps3_m_worn_fpo, ps3_m_fur_fpo, ps3_m_fur_fine_fpo, ps3_m_leaves_fpo, ps3_m_special_leaves_fpo, ps3_m_stand_fpo, ps3_m_special_stand_fpo, ps3_m_land_fpo, ps3_m_special_land_fpo, ps3_m_glow_fpo, ps3_m_window_fpo,
                   ps3_m_water_fpo, ps3_m_sea_fpo, ps3_m_stream_fpo, ps3_m_basin_fpo, ps3_m_clear_fpo, ps3_m_mirror_fpo, ps3_m_sky_fpo, ps3_m_sky_day_fpo, ps3_m_sky_night_fpo, ps3_m_veins_fpo, ps3_m_ring_fpo, ps3_m_planet_fpo, ps3_m_whirl_fpo, ps3_m_pillar_fpo, ps3_m_plates_fpo, ps3_m_storm_fpo, ps3_m_grass_fpo, ps3_m_special_grass_fpo, ps3_m_haze_fpo, ps3_m_none_fpo, ps3_m_holes_fpo, ps3_m_holes_fpo, ps3_m_screen_fpo,
                   ps3_m_copy_fpo, ps3_m_corner_fpo, ps3_m_rays_fpo, ps3_m_beams_fpo, ps3_m_soften_fpo, ps3_m_small_fpo, ps3_m_finish_fpo, ps3_m_finish_ink_fpo,
                   ps3_m_blur_fpo, ps3_m_smear_fpo, ps3_m_flare_fpo, ps3_m_heat_fpo, ps3_m_bounce_fpo, ps3_m_eyes_fpo, ps3_m_light_fpo, ps3_m_lamp_shade_fpo, ps3_m_lamp_air_fpo, ps3_m_sharp_fpo, ps3_m_eighth_fpo, ps3_m_sheet_fpo, ps3_m_rain_water_fpo, ps3_m_rain_sea_fpo, ps3_m_rain_land_fpo,
                   ps3_m_banks_sky_fpo, ps3_m_banks_sky_day_fpo, ps3_m_banks_sky_night_fpo, ps3_m_banks_storm_fpo, ps3_m_banks_glow_fpo, ps3_m_banks_window_fpo};
  for (int k = 0; k < kFragmentKinds; k++) fragmentSide[k].load(f[k]);

  sheetsFor(TyraPs3::backBuffer().width, TyraPs3::backBuffer().height);
#ifdef TYRA_XBOX360  // one above the other, four bytes a dot
  constexpr int side = TYRA_PS3_MODERN_SHADOWS;
  shadowSheet.memory = cardMemory(side * side * 3 * 4, &shadowSheet.offset);
  shadowSheet.width = side, shadowSheet.height = side * 3;
  shadowSheet.pitch = side * 4;
#else
  constexpr int side = TYRA_PS3_MODERN_SHADOWS * 2;
  shadowSheet.memory = cardMemory(side * side * 2, &shadowSheet.offset);
  shadowSheet.width = shadowSheet.height = side;
  shadowSheet.pitch = side * 2;
#endif
  shadowSheet.linear = true, shadowSheet.compare = true;
  shadowSheet.format = GCM_TEXTURE_FORMAT_DEPTH16;
  sheetsLeft = kSheets, keepSheets();

  u8 dot[4 * 4] = {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255};
  white = makeTexture(2, 2, dot);
  for (int k = 0; k < 16; k++) dot[k] = k % 4 < 2 ? 128 : 255;
  even = makeTexture(2, 2, dot);
  makeSheets();
  makeHazeSheet();
}

}  // namespace

// ------------------------------------------------- what games ask for (meshes)

// A shape with more joints than the chip has room for (large cloths) is taken
// apart: `v` and `i` keep what hangs on the first ones, the rest is returned.
bool takeApart(std::vector<Vertex>& v, std::vector<uint32_t>& i, std::vector<Vertex>& moreV, std::vector<uint32_t>& moreI, int& from) {
  const auto reach = [&](size_t corner, int& low, int& high) {
    const Vertex& q = v[i[corner]];
    for (int k = 0; k < 4; k++)
      if (q.weights[k]) low = std::min<int>(low, q.joints[k]), high = std::max<int>(high, q.joints[k]);
  };
  int high = -1, low = 256;
  for (size_t k = 0; k < i.size(); k++) reach(k, low, high);
  if (high < kJointsMost) return false;
  std::vector<uint32_t> stays, goes;
  from = 256;
  for (size_t k = 0; k + 2 < i.size(); k += 3) {
    int a = 256, b = -1;
    for (size_t c = 0; c < 3; c++) reach(k + c, a, b);
    if (b >= kJointsMost) from = std::min(from, a);
    (b < kJointsMost ? stays : goes).insert((b < kJointsMost ? stays : goes).end(), {i[k], i[k + 1], i[k + 2]});
  }
  if (from <= 0) return false;  // one triangle on joints that far apart: nothing helps
  std::vector<int> now(v.size(), -1);
  for (const uint32_t k : goes) {
    if (now[k] < 0) {
      now[k] = static_cast<int>(moreV.size()), moreV.push_back(v[k]);
      for (int c = 0; c < 4; c++) moreV.back().joints[c] = static_cast<uint8_t>(std::max(0, moreV.back().joints[c] - from));
    }
    moreI.push_back(static_cast<uint32_t>(now[k]));
  }
  i = std::move(stays);
  return true;
}
int makeMesh(const std::vector<Vertex>& v, const std::vector<uint32_t>& i) {
  prepare();
  if (std::any_of(v.begin(), v.end(), [](const Vertex& q) { return q.weights[0] && *std::max_element(q.joints, q.joints + 4) >= kJointsMost; })) {
    std::vector<Vertex> firstV = v, moreV;
    std::vector<uint32_t> firstI = i, moreI;
    int from = 0;
    if (takeApart(firstV, firstI, moreV, moreI, from)) {
      const int rest = makeMesh(moreV, moreI), first = makeMesh(firstV, firstI);
      meshes[first].rest = rest, meshes[first].restFrom = from;
      return first;
    }
  }
  if (!freeMeshes.empty()) {
    const int m = freeMeshes.back();
    freeMeshes.pop_back();
    meshes[m] = upload(v, i);
    return m;
  }
  meshes.push_back(upload(v, i));
  return static_cast<int>(meshes.size()) - 1;
}
void freeMesh(int mesh) {
  if (mesh < 0) return;
  freeMesh(meshes[mesh].rest);
  dropMesh(meshes[mesh]);
  freeMeshes.push_back(mesh);
}
void setMesh(int mesh, const std::vector<Vertex>& v, const std::vector<uint32_t>& i) {
  dropMesh(meshes[mesh]);
  meshes[mesh] = upload(v, i);
}
bool simplerShape(const std::vector<Vertex>& v, const std::vector<uint32_t>& i, float part, float most, std::vector<Vertex>& outV, std::vector<uint32_t>& outI, bool across) {
  return simplerOf(v, i, part, most, outV, outI, across);
}
int makeSimpler(const std::vector<Vertex>& v, const std::vector<uint32_t>& i, float part, float most) {
  std::vector<Vertex> fewV;
  std::vector<uint32_t> fewI;
  return simplerOf(v, i, part, most, fewV, fewI) ? makeMesh(fewV, fewI) : -1;
}
int makeCard() {
  std::vector<Vertex> v(4);
  for (int k = 0; k < 4; k++) {
    v[k] = {};
    v[k].uv[0] = k == 1 || k == 2 ? 1.0F : 0.0F, v[k].uv[1] = k > 1 ? 1.0F : 0.0F;
    v[k].pos[0] = v[k].uv[0] * 2 - 1, v[k].pos[1] = v[k].uv[1] * 2 - 1;
    v[k].normal[2] = 1;
    std::memset(v[k].color, 255, 4);
  }
  return makeMesh(v, {0, 1, 2, 0, 2, 3});
}

int makeInstances(const std::vector<Instance>& list) {
  if (!freeGroups.empty()) {
    const int g = freeGroups.back();
    freeGroups.pop_back();
    groups[g] = grouped(list);
    return g;
  }
  groups.push_back(grouped(list));
  return static_cast<int>(groups.size()) - 1;
}
void freeInstances(int instances) {
  if (instances < 0) return;
  groups[instances] = {};
  freeGroups.push_back(instances);
}
void setInstances(int instances, const std::vector<Instance>& list) { groups[instances] = grouped(list); }
void moveInstance(int instances, int index, const Instance& value) {
  groups[instances].list[index] = value;
  groups[instances].flocks.clear(), groups[instances].spots.clear();
  groups[instances].radius = -1, groups[instances].edition = newEdition();
}

// ------------------------------------------------------- pictures and surfaces

namespace {
void fillPicture(Picture& p, int w, int h, const unsigned char* rgba) {
  p = {};
  p.taken = true;
  // Powers of two get smaller copies for far away and the chip's fast layout.
  TyraPs3::makeTexture(p.image, rgba, w, h, w > 2);
  for (size_t k = 3, n = static_cast<size_t>(w) * h * 4; k < n && !p.holes; k += 4) p.holes = rgba[k] < 100;
}
}  // namespace

int makeTexture(int w, int h, const unsigned char* rgba) {
  prepare();
  size_t at = 0;
  while (at < pictures.size() && pictures[at].taken) at++;
  if (at == pictures.size()) pictures.push_back({});
  fillPicture(pictures[at], w, h, rgba);
  return static_cast<int>(at);
}
void setTexture(int texture, int w, int h, const unsigned char* rgba) {
  if (texture < 0) return;
  Picture& p = pictures[static_cast<size_t>(texture)];
  letGo(p.image.memory);
  fillPicture(p, w, h, rgba);
}
void freeTexture(int texture) {
  if (texture < 0) return;
  letGo(pictures[static_cast<size_t>(texture)].image.memory);
  pictures[static_cast<size_t>(texture)] = {};
}
// The chip knows DXT1 and DXT5, which are BC1 and BC3. BC7 is years younger:
// its blocks of one line of colours (mode 6, all that Omni's own packer makes)
// are put on DXT's lines, four steps for the colour and eight for how solid.
bool packs() { return true; }
namespace {
bool repacked(const unsigned char* from, unsigned char* to, bool soft) {
  u64 low = 0, high = 0;
  for (int k = 7; k >= 0; k--) low = low << 8 | from[k], high = high << 8 | from[k + 8];
  if ((low & 127) != 64) return false;
  int end[2][4], step[16];
  for (int k = 0; k < 4; k++)
    for (int e = 0; e < 2; e++) end[e][k] = static_cast<int>(low >> (7 + k * 14 + e * 7) & 127) * 2;
  // The two last bits lie on either side of the block's middle.
  for (int k = 0; k < 4; k++) end[0][k] += static_cast<int>(low >> 63), end[1][k] += static_cast<int>(high & 1);
  for (int i = 0; i < 16; i++) step[i] = static_cast<int>(high >> (i ? i * 4 : 1) & (i ? 15 : 7));
  if (soft) {
    int a = end[0][3], b = end[1][3];
    const bool turn = a < b;
    if (turn) std::swap(a, b);
    *to++ = static_cast<unsigned char>(a), *to++ = static_cast<unsigned char>(b);
    u64 bits = 0;
    if (a > b)
      for (int i = 0; i < 16; i++) {
        const int t = ((turn ? 15 - step[i] : step[i]) * 7 + 7) / 15;
        bits |= static_cast<u64>(t == 0 ? 0 : t == 7 ? 1 : t + 1) << (i * 3);
      }
    for (int k = 0; k < 6; k++) *to++ = static_cast<unsigned char>(bits >> (k * 8));
  }
  const auto small = [](const int* c) { return static_cast<u32>((c[0] * 31 + 127) / 255 << 11 | (c[1] * 63 + 127) / 255 << 5 | (c[2] * 31 + 127) / 255); };
  u32 a = small(end[0]), b = small(end[1]), bits = 0;
  const bool turn = a < b;
  if (turn) std::swap(a, b);
  static const u32 place[4] = {0, 2, 3, 1};
  if (a > b)
    for (int i = 0; i < 16; i++) bits |= place[((turn ? 15 - step[i] : step[i]) * 3 + 7) / 15] << (i * 2);
  for (u32 v : {a, b}) *to++ = static_cast<unsigned char>(v), *to++ = static_cast<unsigned char>(v >> 8);
  for (int k = 0; k < 4; k++) *to++ = static_cast<unsigned char>(bits >> (k * 8));
  return true;
}
bool softEnds(const unsigned char* b) {
  // Both ends' solidity: 7 bits each from bit 49 and bit 56.
  return ((b[6] >> 1) & 127) < 125 || (b[7] & 127) < 125;
}
bool fillPacked(Picture& p, int w, int h, int mips, Packed how, const unsigned char* blocks, size_t bytes) {
  if (how == Packed::BC7) {
    bool soft = false;
    for (size_t at = 0; at + 16 <= bytes && !soft; at += 16) soft = softEnds(blocks + at);
    std::vector<unsigned char> old(bytes / 16 * (soft ? 16 : 8));
    for (size_t at = 0; at < bytes / 16; at++)
      if (!repacked(blocks + at * 16, &old[at * (soft ? 16 : 8)], soft)) return false;
    return fillPacked(p, w, h, mips, soft ? Packed::BC3 : Packed::BC1, old.data(), old.size());
  }
  if (w < 1 || h < 1 || w > 4096 || h > 4096) return false;
  const size_t each = how == Packed::BC3 ? 16 : 8;
  size_t need = 0;
  int kept = 0;
  for (int l = 0; l < mips && (l == 0 || (w >> l) || (h >> l)); l++) {
    const size_t more = static_cast<size_t>((std::max(w >> l, 1) + 3) / 4) * static_cast<size_t>((std::max(h >> l, 1) + 3) / 4) * each;
    if (need + more > bytes) break;
    need += more, kept++;
  }
  TyraPs3::TextureImage made;
  if (!kept || !TyraPs3::makePacked(made, blocks, w, h, kept, each == 16)) return false;
  p = {};
  p.taken = true, p.image = made;
  // Holes: some dot of a block nearly clear.
  for (size_t at = 0, n = static_cast<size_t>((w + 3) / 4) * static_cast<size_t>((h + 3) / 4); at < n && !p.holes; at++) {
    const unsigned char* b = blocks + at * each;
    if (each == 16) p.holes = std::min(b[0], b[1]) < 100;
    else if ((b[0] | b[1] << 8) <= (b[2] | b[3] << 8))
      for (int k = 0; k < 16; k++) p.holes = p.holes || (b[4 + k / 4] >> (k % 4 * 2) & 3) == 3;
  }
  return true;
}
}  // namespace
int makePacked(int w, int h, int mips, Packed how, const unsigned char* blocks, size_t bytes) {
  prepare();
  size_t at = 0;
  while (at < pictures.size() && pictures[at].taken) at++;
  if (at == pictures.size()) pictures.push_back({});
  return fillPacked(pictures[at], w, h, mips, how, blocks, bytes) ? static_cast<int>(at) : -1;
}
bool setPacked(int texture, int w, int h, int mips, Packed how, const unsigned char* blocks, size_t bytes) {
  if (texture < 0) return false;
  Picture& p = pictures[static_cast<size_t>(texture)];
  void* before = p.image.memory;
  if (!fillPacked(p, w, h, mips, how, blocks, bytes)) return false;
  letGo(before);
  return true;
}

int makeSurface(const Surface& s) {
  if (!freeSurfaces.empty()) {
    const int at = freeSurfaces.back();
    freeSurfaces.pop_back();
    surfaces[at] = s;
    return at;
  }
  surfaces.push_back(s);
  return static_cast<int>(surfaces.size()) - 1;
}
void freeSurface(int surface) {
  if (surface >= 0) freeSurfaces.push_back(surface);
}

// -------------------------------------------------------------------- the land

namespace {
bool putGround(int x, int z, const float* rgba) {
  const auto at = static_cast<size_t>(z) * groundTexels + x;
  const u8 grass = static_cast<u8>(std::clamp(rgba[1], 0.0F, 1.0F) * 255 + 0.5F);
  const bool other = groundHigh[at] != rgba[0] || groundGrass[at] != grass;
  groundHigh[at] = rgba[0], groundGrass[at] = grass;
  putShorts(static_cast<u32*>(groundSheet.memory) + at * 2, 4, [rgba](size_t k) { return halfOf(rgba[k]); });
  return other;
}
bool newGround(int size) {
  prepare();
  stopGrowing();
  letGo(groundSheet.memory);
  groundSheet = {};
  groundTexels = 1 << bitsOf(size);
  if (groundTexels != size) {
    std::printf("TyraX PS3: the ground picture must be a power of two a side, not %d\n", size);
    groundTexels = 0;
    return false;
  }
  groundSheet.width = groundSheet.height = size;
  groundSheet.format = GCM_TEXTURE_FORMAT_W16_Z16_Y16_X16_FLOAT;
  // Row by row: in the chip's fast order RPCS3 swaps x and z of texels this large.
  groundSheet.linear = true, groundSheet.pitch = static_cast<u32>(size) * 8;
  // At least what the 360 calls the smallest picture.
  groundSheet.memory = cardMemory(std::max<u32>(static_cast<u32>(size) * size * 8, 4096), &groundSheet.offset);
  if (!groundSheet.memory) return false;
  groundHigh.assign(static_cast<size_t>(size) * size, -1000.0F);
  groundGrass.assign(groundHigh.size(), 0);
  grassWave++;
  return true;
}
}  // namespace

void setGround(int size, float worldSize, const std::vector<float>& rgba) {
  groundRolls = false;
  if (!newGround(size)) return;
  groundSize = worldSize, groundShift = worldSize * 0.5F;
  for (int z = 0; z < size; z++)
    for (int x = 0; x < size; x++) putGround(x, z, &rgba[(static_cast<size_t>(z) * size + x) * 4]);
}
void setGroundRolling(int size, float spacing) {
  groundRolls = true;
  if (!newGround(size)) return;
  groundSize = static_cast<float>(size) * spacing, groundShift = 0.5F * spacing;
  const float none[4] = {-1000.0F, 0, 0, 0};
  for (int z = 0; z < size; z++)
    for (int x = 0; x < size; x++) putGround(x, z, none);
}
void updateGround(int x, int z, int w, int h, const std::vector<float>& rgba) {
  const int n = groundTexels;
  if (!n) return;
  int left = w, right = -1, near = h, far = -1;  // what is another height, or grows more or less
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++)
      if (putGround((((x + i) % n) + n) % n, (((z + j) % n) + n) % n, &rgba[(static_cast<size_t>(j) * w + i) * 4]))
        left = std::min(left, i), right = std::max(right, i), near = std::min(near, j), far = std::max(far, j);
  if (right >= 0) landChanged.push_back({x + left, z + near, right - left + 1, far - near + 1});
}

int addSkin(const float* m, int count, const float* dirt) {
  const int first = static_cast<int>(joints.size() / 12);
  // The PC shows dirt joint by joint. Here a body is muddy up to a height: the
  // more of its joints are, the higher.
  if (dirt) {
    float all = 0;
    for (int j = 0; j < count; j++) all += std::clamp(dirt[j * 4], 0.0F, 1.0F);
    muddyJoints[first] = 1.2F * all / static_cast<float>(std::max(count, 1));
  }
  // Room for all of them at once: asking for each number costs more than copying it.
  joints.resize(joints.size() + static_cast<size_t>(std::max(count, 0)) * 12);
  float* to = joints.data() + static_cast<size_t>(first) * 12;
  for (int j = 0; j < count; j++, m += 16, to += 12)
    for (int r = 0; r < 3; r++) to[r * 4] = m[r], to[r * 4 + 1] = m[4 + r], to[r * 4 + 2] = m[8 + r], to[r * 4 + 3] = m[12 + r];
  return first;
}
int Crowd::add(const Bones& bones, const Move& one, const Move& two, Doing* bodies, int many, float dt, float faster) {
  return addCrowd(bones, one, two, bodies, many, dt, faster);
}
#ifdef TYRA_PS3_ADDON
#include "addon_last.hpp"
#endif
void warmUp() { prepare(); }
void add(const Draw& draw) {
  for (int k = 0; k < 4 && draw.skin >= 0; k++) {
    const int mesh = k ? draw.lod[k - 1].mesh : draw.mesh;
    if (mesh < 0 || !meshes[mesh].stiff) continue;
    Mesh& m = meshes[mesh];
    auto* s = static_cast<u32*>(m.skin = cardMemory(m.stiff * 8, &m.skinOffset));
    for (u32 c = 0; s && c < m.stiff; c++) *s++ = 0, *s++ = 0xFF000000U;
    m.stiff = 0;
  }
  draws.push_back(draw);
  if (const auto m = muddyJoints.find(draw.skin); draw.dirty && m != muddyJoints.end()) draws.back().mud = std::max(draw.mud, m->second);
  for (Draw d = draw; d.mesh >= 0 && d.skin >= 0 && meshes[d.mesh].rest >= 0;) d.skin += meshes[d.mesh].restFrom, d.mesh = meshes[d.mesh].rest, draws.push_back(d);
}
const Stats& stats() { return shown; }

int makeHider(const std::vector<float>& points, const std::vector<uint32_t>& triangles) {
  Hider h{{points.begin(), points.end()}, {triangles.begin(), triangles.end()}};
  if (!points.empty()) {
    float lo[3] = {points[0], points[1], points[2]}, hi[3] = {points[0], points[1], points[2]};
    for (size_t k = 0; k < points.size(); k++) lo[k % 3] = std::min(lo[k % 3], points[k]), hi[k % 3] = std::max(hi[k % 3], points[k]);
    h.centre = {(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2};
    const V3 half = sub({hi[0], hi[1], hi[2]}, h.centre);
    h.radius = std::sqrt(dot(half, half));
  }
  if (freeHiders.empty()) return hiders.push_back(std::move(h)), static_cast<int>(hiders.size()) - 1;
  const int id = freeHiders.back();
  freeHiders.pop_back();
  hiders[static_cast<size_t>(id)] = std::move(h);
  return id;
}
void freeHider(int hider) {
  if (hider >= 0) hiders[static_cast<size_t>(hider)] = Hider(), freeHiders.push_back(hider);
}
void hide(int hider, int instances) {
  if (hider >= 0 && instances >= 0) hiding.push_back({hider, instances});
}
// Not needed on PS3: its programs come with the game.
void keepShaders(const std::string&) {}
int brace(const std::string& reason, float most, float forSeconds) { return braceAll(reason, most, forSeconds); }
void release(int token) { pace.release(token); }
void releaseBraces() { pace.releaseAll(); }
std::string bracesLearned() { return pace.remembered(); }
void learnBraces(const std::string& lines) { pace.remember(lines); }
void tunePace(const std::string& settings) {
  pace = Pace{};
  if (const char* own = std::getenv("TYRA_PC_PACE")) pace.set(own);
  pace.set(settings);
}
std::string paceWords() { return wordsOfPace(); }

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra

#include "pc_modern_screen.hpp"
#include "pc_modern_sea.hpp"

namespace Tyra {
namespace Platform {
namespace Modern {
namespace {

// ------------------------------------------------- the hours, sun and shadows

struct Hour {
  float at;
  float light[3], top[3], horizon[3], cloud[3];
  float day, stars;
};
Hour skyAt(float hour, float clouds) {
  static const Hour k[] = {
      {0.0F, {0.16F, 0.21F, 0.34F}, {0.008F, 0.014F, 0.040F}, {0.022F, 0.036F, 0.080F}, {0.050F, 0.060F, 0.095F}, 0, 1},
      {4.8F, {0.16F, 0.21F, 0.34F}, {0.010F, 0.018F, 0.050F}, {0.035F, 0.050F, 0.100F}, {0.060F, 0.070F, 0.110F}, 0, 1},
      {5.7F, {0.02F, 0.02F, 0.03F}, {0.050F, 0.080F, 0.190F}, {0.480F, 0.270F, 0.220F}, {0.480F, 0.300F, 0.300F}, 0.20F, 0.35F},
      {6.6F, {1.62F, 1.10F, 0.68F}, {0.045F, 0.165F, 0.520F}, {0.430F, 0.560F, 0.690F}, {1.150F, 0.780F, 0.600F}, 0.65F, 0},
      {8.5F, {1.78F, 1.50F, 1.12F}, {0.045F, 0.175F, 0.560F}, {0.400F, 0.610F, 0.830F}, {1.250F, 1.160F, 1.020F}, 1, 0},
      {15.5F, {1.85F, 1.64F, 1.32F}, {0.045F, 0.180F, 0.580F}, {0.390F, 0.620F, 0.850F}, {1.250F, 1.180F, 1.060F}, 1, 0},
      {17.4F, {1.66F, 1.06F, 0.60F}, {0.065F, 0.170F, 0.470F}, {0.820F, 0.590F, 0.420F}, {1.250F, 0.850F, 0.600F}, 0.75F, 0},
      {18.3F, {0.02F, 0.02F, 0.03F}, {0.050F, 0.070F, 0.200F}, {0.560F, 0.260F, 0.230F}, {0.520F, 0.290F, 0.310F}, 0.22F, 0.25F},
      {19.3F, {0.16F, 0.21F, 0.34F}, {0.010F, 0.018F, 0.055F}, {0.040F, 0.055F, 0.110F}, {0.065F, 0.075F, 0.115F}, 0, 0.9F},
      {24.0F, {0.16F, 0.21F, 0.34F}, {0.008F, 0.014F, 0.040F}, {0.022F, 0.036F, 0.080F}, {0.050F, 0.060F, 0.095F}, 0, 1}};
  hour = std::fmod(std::fmod(hour, 24.0F) + 24.0F, 24.0F);
  int i = 0;
  while (hour > k[i + 1].at) i++;
  const Hour &a = k[i], &b = k[i + 1];
  const float t = (hour - a.at) / (b.at - a.at);
  Hour o;
  const auto* pa = reinterpret_cast<const float*>(&a);
  const auto* pb = reinterpret_cast<const float*>(&b);
  auto* po = reinterpret_cast<float*>(&o);
  for (size_t n = 0; n < sizeof(Hour) / 4; n++) po[n] = pa[n] + (pb[n] - pa[n]) * t;
  clouds = std::clamp(clouds, 0.0F, 1.0F);
  const auto grey = [](const float* c) { return 0.25F * c[0] + 0.55F * c[1] + 0.20F * c[2]; };
  const float low = 0.75F * (grey(o.top) + grey(o.horizon)) / 2;
  const float cool[3] = {0.92F, 1.0F, 1.10F};
  for (int c = 0; c < 3; c++) {
    o.light[c] *= 1 - 0.86F * clouds;
    o.top[c] += (low * 0.85F * cool[c] - o.top[c]) * 0.9F * clouds;
    o.horizon[c] += (low * 1.15F * cool[c] - o.horizon[c]) * 0.9F * clouds;
    o.cloud[c] += (low * 1.25F * cool[c] - o.cloud[c]) * 0.9F * clouds;
  }
  o.stars *= 1 - clouds;
  return o;
}
constexpr float kSunrise = 5.7F, kSunset = 18.3F;

// What one shadow map covers: a ball round a slice of the view, moved in whole
// dots so its edges do not crawl. x, y: -1..1; z: 0 towards the sun .. 1.
struct Cascade {
  M4 matrix;
  float cx, cy, radius, from, length;  // where in the sun's own directions
};
Cascade shadowOf(V3 eye, V3 forward, V3 sun, float nearAt, float farAt, float tanY, float aspect) {
  const float mid = (nearAt + farAt) * 0.5F, half = (farAt - nearAt) * 0.5F, ry = farAt * tanY, rx = ry * aspect;
  Cascade s;
  s.radius = std::ceil(std::sqrt(half * half + rx * rx + ry * ry));
  const V3 centre{eye.x + forward.x * mid, eye.y + forward.y * mid, eye.z + forward.z * mid};
  const M4 turn = lookAt({0, 0, 0}, {-sun.x, -sun.y, -sun.z}, {0, 0, 1});
  const float texel = 2.0F * s.radius / TYRA_PS3_MODERN_SHADOWS;
  s.cx = turn.m[0] * centre.x + turn.m[4] * centre.y + turn.m[8] * centre.z;
  s.cy = turn.m[1] * centre.x + turn.m[5] * centre.y + turn.m[9] * centre.z;
  const float cz = turn.m[2] * centre.x + turn.m[6] * centre.y + turn.m[10] * centre.z;
  s.cx = std::floor(s.cx / texel) * texel, s.cy = std::floor(s.cy / texel) * texel;
  const float back = s.radius + 150.0F, front = s.radius + 60.0F;
  s.from = cz + back, s.length = back + front;
  M4 ortho;
  ortho.m[0] = ortho.m[5] = 1.0F / s.radius;
  ortho.m[12] = -s.cx / s.radius, ortho.m[13] = -s.cy / s.radius;
  ortho.m[10] = -1.0F / s.length, ortho.m[14] = s.from / s.length;
  ortho.m[15] = 1;
  s.matrix = mul(ortho, turn);
  return s;
}

struct Sides {
  // The fifth is a mirror's surface; it leaves nothing out of other views.
  float p[5][4] = {{}, {}, {}, {}, {0, 0, 0, 1e9F}};
};
Sides sidesOf(const M4& vp) {
  Sides s;
  for (int k = 0; k < 4; k++) {
    const float sign = k % 2 ? -1.0F : 1.0F;
    for (int c = 0; c < 4; c++) s.p[k][c] = vp.m[c * 4 + 3] + sign * vp.m[c * 4 + k / 2];
    const float len = std::sqrt(s.p[k][0] * s.p[k][0] + s.p[k][1] * s.p[k][1] + s.p[k][2] * s.p[k][2]);
    for (float& f : s.p[k]) f /= len;
  }
  return s;
}
bool within(const Sides& s, V3 c, float radius) {
  for (const auto& p : s.p)
    if (p[0] * c.x + p[1] * c.y + p[2] * c.z + p[3] < -radius) return false;
  return true;
}
#ifdef TYRA_XBOX360
// The same for many places with one size each (Group::Spot), all sides at once
// and without a number leaving the vector unit. `reach` is for a thing of size 1.
class Beyond {
  typedef float Four __attribute__((vector_size(16)));
  typedef int Picks __attribute__((vector_size(16)));
  Four x, y, z, w, last, reach, rest;
  template <int k>
  static Four all(Four v) { return __builtin_shuffle(v, Picks{k, k, k, k}); }

 public:
  Beyond(const Sides& s, float reach_, float rest_) {
    const auto* p = s.p;
    x = Four{p[0][0], p[1][0], p[2][0], p[3][0]}, y = Four{p[0][1], p[1][1], p[2][1], p[3][1]};
    z = Four{p[0][2], p[1][2], p[2][2], p[3][2]}, w = Four{p[0][3], p[1][3], p[2][3], p[3][3]};
    last = Four{p[4][0], p[4][1], p[4][2], p[4][3]};
    reach = Four{reach_, reach_, reach_, reach_}, rest = Four{rest_, rest_, rest_, rest_};
  }
  bool operator()(const Group::Spot& spot) const {
    const Four at = *reinterpret_cast<const Four*>(&spot);
    const Four ax = all<0>(at), ay = all<1>(at), az = all<2>(at), size = all<3>(at);
    const Four near = size * reach + rest;  // how far outside it may lie
    const Four four = x * ax + y * ay + z * az + w + near;
    const Four fifth = all<0>(last) * ax + all<1>(last) * ay + all<2>(last) * az + all<3>(last) + near;
    const Four none = Four{0, 0, 0, 0};
    return !__builtin_altivec_vcmpgefp_p(2, __builtin_altivec_vminfp(four, fifth), none);  // 2: all of them
  }
};
#else
class Beyond {
  const Sides& sides;
  float reach, rest;

 public:
  Beyond(const Sides& s, float reach_, float rest_) : sides(s), reach(reach_), rest(rest_) {}
  bool operator()(const Group::Spot& s) const { return !within(sides, {s[0], s[1], s[2]}, reach * s[3] + rest); }
};
#endif
V3 placed(const Instance& at, V3 c) {
  const float* r = at.rows;
  return {r[0] * c.x + r[1] * c.y + r[2] * c.z + r[3], r[4] * c.x + r[5] * c.y + r[6] * c.z + r[7], r[8] * c.x + r[9] * c.y + r[10] * c.z + r[11]};
}

struct Eye {
  Sides sides;
  V3 at;
  float detail;
  bool cull;
  const HidePicture* hidden = nullptr;
  float fade = 0;  // Scene::fade; 0: shapes change at once
  float small = 0;  // what looks smaller than this isn't there: radius by distance
};
struct Kept {
  const Instance* at;
  float far;
  int way = 0;  // Ps3Orders::Ways
};
#include "ps3_modern_hide.hpp"
float goneAt(const Draw& d, const Mesh& whole) { return d.gone > 0 ? d.gone : d.skin >= 0 ? 0 : 1400 * whole.radius; }
// False: not one of a group can be seen, or is as big as `least`.
bool anySeen(const Draw& d, const Mesh& whole, float least, const Eye& eye) {
  const Group& group = groups[d.instances];
  if (group.list.empty()) return false;
  if (!eye.cull) return true;
  if (whole.radius * group.biggest < least) return false;
  if (group.radius < 0) return true;
  const float r = group.radius + (std::sqrt(dot(whole.centre, whole.centre)) + whole.radius) * group.biggest + 0.5F, gone = goneAt(d, whole);
  if (!within(eye.sides, group.centre, r)) return false;
  const V3 to = sub(group.centre, eye.at);
  const float near = std::sqrt(dot(to, to)) - r;
  if (eye.small > 0 && near > 0 && whole.radius * group.biggest * (d.skin >= 0 ? 1.6F : 1.0F) < eye.small * near) return false;
  return gone <= 0 || near <= gone * group.biggest * eye.detail;
}
// What one view shows of one draw, by how simple a shape: choose() of
// pc_modern_vk.cpp. Only the picture itself changes slowly from one to the next.
void choose(const Draw& d, const Mesh& whole, int cascade, const Eye& eye, std::vector<Kept> (&kept)[4], Stats& counted) {
  for (auto& k : kept) k.clear();
  const Group& group = groups[d.instances];
  constexpr float kDot[3] = {0.0F, 0.03F, 0.11F};
  const float least = cascade < 0 ? 0 : kDot[cascade], gone = goneAt(d, whole);
  if (!anySeen(d, whole, least, eye)) return;
  const bool skinned = d.skin >= 0;
  const V3 box = eye.hidden ? boxOf(d, whole) : V3{0, 0, 0};
  if (eye.hidden && eye.cull && group.radius >= 0 && behind(*eye.hidden, group, whole, box)) {
    counted.hidden += static_cast<int>(group.list.size()), counted.skipped += static_cast<int>(group.list.size());
    return;
  }
  // Bodies have by far the most triangles. With 720 lines, half of what a PC
  // has, one looks the same with a simpler shape at half the distance.
  const float nearer = skinned ? 0.5F : 1.0F;
  const float reach = (std::sqrt(dot(whole.centre, whole.centre)) + whole.radius) * (skinned ? 1.6F : 1.0F), hides = std::sqrt(dot(whole.centre, whole.centre)) + std::sqrt(dot(box, box));
  const float aside = std::sqrt(dot(whole.centre, whole.centre));
  const auto passed = [&](const Flock& f) {
    if (whole.radius * f.biggest * (skinned ? 1.6F : 1.0F) < least) return true;
    const float r = f.radius + reach * f.biggest + 0.5F;
    if (!within(eye.sides, f.centre, r)) return true;
    const V3 to = sub(f.centre, eye.at);
    const float near = std::sqrt(dot(to, to)) - r, big = whole.radius * f.biggest * (skinned ? 1.6F : 1.0F);
    if (gone > 0 && near / eye.detail > gone * f.biggest) return true;
    if (eye.small > 0 && near > 0 && big < eye.small * near) return true;
    if (!eye.hidden) return false;
    const float room = hides * f.biggest + 0.5F, half[3] = {f.half.x + room, f.half.y + room, f.half.z + room};
    constexpr float still[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    if (!eye.hidden->hides(&f.centre.x, half, still)) return false;
    counted.hidden += static_cast<int>(kFlock);
    return true;
  };
  const Beyond beyond(eye.sides, reach, 0.5F);
  for (size_t n = 0; n < group.list.size(); n++) {
    if (n % kFlock == 0 && eye.cull && !group.flocks.empty() && passed(group.flocks[n / kFlock])) {
      if (cascade < 0) counted.skipped += static_cast<int>(std::min(kFlock, group.list.size() - n));
      n += kFlock - 1;
      continue;
    }
    if (eye.cull && !group.spots.empty()) {  // most are out of sight, which takes no more to know
      const auto& s = group.spots[n];
      if (beyond(s)) {
        if (cascade < 0) counted.skipped++;
        continue;
      }
      const float big = whole.radius * s[3] * (skinned ? 1.6F : 1.0F);
      if (big < least) continue;
      // Too far or too small: so it is with the nearest its middle can be.
      const V3 to = sub({s[0], s[1], s[2]}, eye.at);
      const float near = std::sqrt(dot(to, to)) - aside * s[3] - 0.01F;
      if ((gone > 0 && near - big > gone * s[3] * eye.detail) || (eye.small > 0 && near > 0 && big < eye.small * near)) continue;
    }
    const Instance& at = group.list[n];
    if (!eye.cull) {
      kept[0].push_back({&at, 0});
      continue;
    }
    const V3 c = placed(at, whole.centre);
    const float size = group.spots.empty() ? sizeOf(at) : group.spots[n][3], radius = whole.radius * size * (skinned ? 1.6F : 1.0F);
    if (!within(eye.sides, c, radius + 0.5F)) {
      if (cascade < 0) counted.skipped++;
      continue;
    }
    if (radius < least) continue;
    const V3 to = sub(c, eye.at);
    const float far = std::max(std::sqrt(dot(to, to)) - radius, 0.0F) / eye.detail;
    if (gone > 0 && far > gone * size) continue;
    if (eye.small > 0 && radius * radius < eye.small * eye.small * dot(to, to)) continue;
    if (eye.hidden && behind(*eye.hidden, at, size, whole, box, d.wind)) {
      counted.hidden++, counted.skipped++;
      continue;
    }
    int level = 0;
    for (int k = 0; k < 3; k++)
      if (d.lod[k].mesh >= 0 && far > d.lod[k].from * size * nearer) level = k + 1;
    // Nobody sees a shadow's fine detail beyond the first few metres; a body's
    // shadow in the last map is a few dots wide.
    for (int less = cascade < 1 ? 0 : skinned ? cascade : 1; less > 0 && level < 3 && d.lod[level].mesh >= 0; less--) level++;
    if (eye.fade <= 0) {
      kept[level].push_back({&at, far});
      continue;
    }
    float shown = 1, next = 0;
    if (gone > 0) shown = (1 - far / (gone * size)) / eye.fade;
    if (shown >= 1 && level < 3 && d.lod[level].mesh >= 0) next = 1 - (1 - far / (d.lod[level].from * size * nearer)) / eye.fade;
    const Ps3Orders::Ways w = Ps3Orders::waysOf(next, shown);
    if (w.mine >= 0) kept[level].push_back({&at, far, w.mine});
    if (w.next >= 0) kept[level + 1].push_back({&at, far, w.next});
  }
  if (cascade < 0)
    for (auto& k : kept)
      if (k.size() > 1) std::sort(k.begin(), k.end(), [](const Kept& a, const Kept& b) { return a.far < b.far; });
}

// --------------------------------------------------------- telling the programs

struct Told {
  float view[16], near[12], eye[4], drift[4], sun[4], sunColor[4], top[4], horizon[4], wind[4], kind[4], player[4], year[4], banks[12];
};
Told told;
const VertexSide* vertexNow = nullptr;
const FragmentSide* fragmentNow = nullptr;

void useVertex(VertexKind which) {
  const VertexSide& v = vertexSide[which];
  if (vertexNow == &v) return;
  vertexNow = &v;
  v.use();
  v.set(v.view, told.view, 4), v.set(v.near, told.near, 3), v.set(v.eye, told.eye), v.set(v.drift, told.drift);
  v.set(v.sun, told.sun), v.set(v.sunColor, told.sunColor), v.set(v.top, told.top), v.set(v.horizon, told.horizon);
  v.set(v.wind, told.wind), v.set(v.kind, told.kind), v.set(v.player, told.player), v.set(v.year, told.year), v.set(v.banks, told.banks), v.set(v.bankSize, told.banks + 4), v.set(v.bankMuch, told.banks + 8);
}
void useFragment(FragmentKind which) {
  if (fragmentNow == &fragmentSide[which] && !fragmentNow->waits) return;
  fragmentNow = &fragmentSide[which];
  fragmentNow->use();
}

// `each`: the chip moves on after so many corners, or (see drawGrass) starts again.
void bind(int attribute, u32 offset, u32 stride, u32 size, u32 type, u32 each = 0) {
  rsxBindVertexArrayAttrib(gpu(), attribute, static_cast<u16>(each), TyraPs3::placeOf(offset), stride, size, type, TyraPs3::locationOf(offset));
}
constexpr u32 kShorts = 1, kFloats = GCM_VERTEX_DATA_TYPE_F32, kBytes = 4, kWhole = 5, kThree = 6;  // 6: three signed parts of one number
constexpr int kAll[] = {GCM_VERTEX_ATTRIB_POS, GCM_VERTEX_ATTRIB_NORMAL, GCM_VERTEX_ATTRIB_COLOR0, GCM_VERTEX_ATTRIB_TEX0, GCM_VERTEX_ATTRIB_TEX1, GCM_VERTEX_ATTRIB_TEX2};

constexpr int kBoxAt = 250;  // C250 and C251 in ps3_modern_vertex.cgh
constexpr int kRowAttribute = GCM_VERTEX_ATTRIB_TEX1;  // and the three after it: drawStands()

const Mesh* meshNow = nullptr;
constexpr float kAsTheyAre[8] = {0, 0, 0, 1, 1, 0, 0, 0};
/** How the corners' numbers are to be read. It stays from program to program. */
void tellBox(const float* box) {
#ifndef TYRA_XBOX360
  VertexSide::set(kBoxAt, box, 2);
#endif
}
void bindMesh(const Mesh& m, bool skinned, bool shadow) {
  if (meshNow == &m) return;
  meshNow = &m;
  tellBox(m.box);
  const u32 wide = m.small ? sizeof(SmallVertex) : sizeof(CardVertex);
  bind(GCM_VERTEX_ATTRIB_POS, m.vertexOffset, wide, m.small ? 4 : 3, m.small ? kWhole : kFloats);
  bind(GCM_VERTEX_ATTRIB_TEX0, m.vertexOffset + (m.small ? 12 : 16), wide, 2, m.small ? kWhole : kFloats);
  if (shadow) TyraPs3::unbind(GCM_VERTEX_ATTRIB_NORMAL), TyraPs3::unbind(GCM_VERTEX_ATTRIB_COLOR0);
  else {
    bind(GCM_VERTEX_ATTRIB_NORMAL, m.vertexOffset + (m.small ? 8 : 12), wide, 1, kThree);
    bind(GCM_VERTEX_ATTRIB_COLOR0, m.vertexOffset + (m.small ? 16 : 24), wide, 4, kBytes);
  }
  if (skinned) {
    bind(GCM_VERTEX_ATTRIB_TEX1, m.skinOffset, 8, 4, kBytes);
    bind(GCM_VERTEX_ATTRIB_TEX2, m.skinOffset + 4, 8, 4, kBytes);
  } else {
    TyraPs3::unbind(GCM_VERTEX_ATTRIB_TEX1), TyraPs3::unbind(GCM_VERTEX_ATTRIB_TEX2);
  }
}
void drawMesh(const Mesh& m) {
  counted.triangles += m.count / 3, ordersSent++;
  if (m.orders) return rsxSetCallCommand(gpu(), m.ordersAt);
  rsxDrawIndexArray(gpu(), GCM_TYPE_TRIANGLES, TyraPs3::placeOf(m.indexOffset), m.count, m.wide ? GCM_INDEX_TYPE_32B : GCM_INDEX_TYPE_16B, TyraPs3::locationOf(m.indexOffset));
}
/** A tree's place and tint for drawStands(). */
struct StandRow {
  float rows[12], tint[4];
};
/** Far trees' flat stand-ins, many of a kind in one go: the chip starts the four
 * corners again for each tree and reads its StandRow once for all four. The rows
 * lie `wide` bytes apart. standsDone() after the last of them. */
void drawStands(const Mesh& m, u32 rows, u32 wide, int many, bool shadow) {
  constexpr u32 corners = 4;
  if (meshNow) {
    meshNow = nullptr;
    constexpr u32 step = sizeof(CardVertex);  // makeStandIn()'s are never small
    tellBox(m.box);
    bind(GCM_VERTEX_ATTRIB_POS, m.vertexOffset, step, 3, kFloats, corners);
    bind(GCM_VERTEX_ATTRIB_TEX0, m.vertexOffset + 16, step, 2, kFloats, corners);
    if (!shadow) {
      bind(GCM_VERTEX_ATTRIB_NORMAL, m.vertexOffset + 12, step, 1, kThree, corners);
      bind(GCM_VERTEX_ATTRIB_COLOR0, m.vertexOffset + 24, step, 4, kBytes, corners);
    }
    rsxSetFrequencyDividerOperation(gpu(), 1 << GCM_VERTEX_ATTRIB_POS | 1 << GCM_VERTEX_ATTRIB_TEX0 | 1 << GCM_VERTEX_ATTRIB_NORMAL | 1 << GCM_VERTEX_ATTRIB_COLOR0);
  }
  // stream() gives main memory out, and its offsets don't say so as those of room() do.
  for (u32 k = 0; k < (shadow ? 3 : 4); k++)
    rsxBindVertexArrayAttrib(gpu(), kRowAttribute + static_cast<int>(k), static_cast<u16>(corners), rows + k * 16, wide, 4, kFloats, GCM_LOCATION_CELL);
  rsxDrawVertexArray(gpu(), GCM_TYPE_QUADS, 0, static_cast<u32>(many) * corners);
  counted.triangles += static_cast<u32>(many) * 2, ordersSent++;
}
void standsDone() {
  for (int k = 0; k < 4; k++) TyraPs3::unbind(kRowAttribute + k);
  rsxSetFrequencyDividerOperation(gpu(), 0);
  meshNow = nullptr;
}
#include "ps3_modern_finish.hpp"

#include "ps3_modern_orders.hpp"
// The orders for each way to leave out dots, where the chip can be sent to.
u32 waysAt = 0;
int wayNow = 0;
bool haveWays() {
  static const bool have = [] {
    u32 at = 0;
    void* to = cardMemory(sizeof(Ps3Orders::WayOrder[Ps3Orders::kWays]), &at, true);
    if (!to || TyraPs3::locationOf(at) == GCM_LOCATION_RSX) return letGo(to), false;
    Ps3Orders::wayOrders(*static_cast<Ps3Orders::WayOrder(*)[Ps3Orders::kWays]>(to));
    return waysAt = TyraPs3::placeOf(at), true;
  }();
  return have;
}
void giveWay(int way) {
  if (way != wayNow) rsxSetCallCommand(gpu(), waysAt + static_cast<u32>(way) * sizeof(Ps3Orders::WayOrder)), wayNow = way;
}
void leaveOut(bool on) {
  gcmContextData* g = gpu();
  if (g->current + 2 > g->end) rsxSetNopCommand(g, 2);
  g->current[0] = Ps3Orders::kPatternOn, g->current[1] = on, g->current += 2;
  if (on) wayNow = -1, giveWay(0);
}
/** The kept ones as rows for drawStands(), where the chip finds them; 0: too few to bother, or no room. */
u32 standRows(const std::vector<Kept>& kept, const float* tint) {
#ifdef TYRA_XBOX360  // drawAtOnce() does it there
  return 0;
#endif
  u32 offset = 0;
  auto* to = kept.size() > 1 ? static_cast<StandRow*>(TyraPs3::stream(static_cast<u32>(kept.size() * sizeof(StandRow)), &offset)) : nullptr;
  if (!to) return 0;
  for (const Kept& k : kept) {
    std::memcpy(to->rows, k.at->rows, sizeof(to->rows));
    for (int c = 0; c < 3; c++) to->tint[c] = tint ? k.at->tint[c] * tint[c] : 1;
    (to++)->tint[3] = 1;
  }
  return offset;
}
int viewNow = 0;  // 0: the picture itself, 1 to 3: the sun's shadows, from 4 on: mirrors; -1: another

// The lamps that matter most to one thing.
struct Lamp {
  float at[4], color[4];  // w of at: 1 / reach squared
};
std::vector<Lamp> lampsNow;
constexpr int kLampsEach = 8;
bool lampsReach(size_t draw) { return !lampsNow.empty() && (lampDusk > 0 || inTheDark[draw]); }
/** `full`: the program itself makes them weaker outside the dark. */
struct LampsOf {
  const Lamp* lamp[kLampsEach] = {};
  float nearer = 1;
  bool operator==(const LampsOf& o) const { return !std::memcmp(lamp, o.lamp, sizeof(lamp)) && nearer == o.nearer; }
};
LampsOf lampsFor(V3 c, float radius, bool full) {
  LampsOf found;
  float far[kLampsEach];
  int many = 0;
  found.nearer = full ? 1.0F : 1 / std::max(lampDusk * lampDusk, 0.0001F);  // they reach less far while it is still light
  for (const Lamp& l : lampsNow) {
    const V3 to = sub({l.at[0], l.at[1], l.at[2]}, c);
    const float d = std::max(std::sqrt(dot(to, to)) - radius, 0.0F);
    if (d * d * l.at[3] * found.nearer > 1) continue;
    int k = many < kLampsEach ? many++ : kLampsEach;
    for (; k > 0 && far[k - 1] > d; k--)
      if (k < kLampsEach) far[k] = far[k - 1], found.lamp[k] = found.lamp[k - 1];
    if (k < kLampsEach) far[k] = d, found.lamp[k] = &l;
  }
  return found;
}
void giveLamps(const VertexSide& v, const LampsOf& those) {
  if (v.lamp < 0) return;
  float at[kLampsEach * 4], color[kLampsEach * 4] = {};
  for (int k = 0; k < kLampsEach; k++) {
    const float none[4] = {0, -1000, 0, 1};
    const Lamp* l = those.lamp[k];
    std::memcpy(at + k * 4, l ? l->at : none, 16);
    if (!l) continue;
    at[k * 4 + 3] *= those.nearer;
    std::memcpy(color + k * 4, l->color, 16);
  }
  v.set(v.lamp, at, kLampsEach), v.set(v.lampColor, color, kLampsEach);
}
void giveLamps(const VertexSide& v, V3 c, float radius, bool full) {
  if (v.lamp >= 0) giveLamps(v, lampsFor(c, radius, full));
}

const Surface& bare(bool plain) {
  static const Surface painted = surfaceType("painted"), pictured;
  return plain ? painted : pictured;
}
const TyraPs3::TextureImage& pictureOf(int texture) { return pictures[static_cast<size_t>(texture >= 0 ? texture : white)].image; }
/** Does rain, snow, mud or drought show on it? */
bool weathered(const Scene& sc, const Draw& d, bool skinned) {
  const bool land = d.material == Material::Terrain || d.material == Material::Land;
  return !skinned && (sc.wet > 0 || (sc.snow > 0 && !land) || (land && (sc.mud > 0 || sc.parched > 0)));
}
/** Does the draw need the programs that know all of that, and the dark? */
bool weatherOn(const Scene& sc, const Draw& d, size_t n) {
  const bool skinned = d.skin >= 0 && meshes[d.mesh].skin, land = d.material == Material::Terrain || d.material == Material::Land;
  const float moss = d.surface >= 0 ? surfaces[d.surface].moss : bare(d.texture < 0).moss;
  return inTheDark[n] || weathered(sc, d, skinned) || (moss > 0 && groundSheet.memory && !skinned && !land);
}

#if defined(TYRA_PS3_ADDON) || defined(TYRA_360_ADDON)
#include "addon_draws.hpp"
#else
#include "ps3_modern_addon.hpp"
#endif
#ifndef TYRA_ADDON_CHOOSES  // an add-on may know already what each view shows
void addonScene(const Scene&, const M4&) {}
void addonView(int, const Eye&) {}
constexpr bool addonKept(int, size_t, std::vector<Kept> (&)[4]) { return false; }
constexpr bool addonMirrors() { return false; }
#endif
#ifndef TYRA_ADDON_TOLD  // once an add-on has been told of every view, mirrors included
void addonTold() {}
#endif

#ifdef TYRA_XBOX360
#include "x360_modern_many.hpp"
#else
constexpr bool atOnce(const Draw&, const Mesh&) { return false; }
constexpr VertexKind kMeshMany = kMesh, kMeshNightMany = kMeshNight, kShadowMany = kShadow;
void drawAtOnce(const VertexSide&, const Mesh&, const std::vector<Kept>&, const float*, bool, bool) {}
#endif

bool inMirror = false;  // a mirror's picture, or one of what lies round
bool inRound = false;   // one of the pictures of all that lies round (Scene::around)
bool roundCounts();
u32 roundAsked = 0;  // the last picture with something in it that shows what lies round
bool besideRound(const Draw& d);  // near enough to show them
void drawThings(const Scene& sc, const Eye& eye, bool water) {
  gcmContextData* g = gpu();
  static std::vector<Kept> kept[4];
  int boundPicture = -2, boundFrom = -1;
  float said[kLit][8];
  std::memset(said, 0xFF, sizeof(said));
  const bool slowly = eye.fade > 0;
  if (slowly) leaveOut(true);
  // What is seen through comes after the water, the furthest first.
  static std::vector<std::pair<float, size_t>> order;
  order.clear();
  for (size_t n = 0; n < draws.size(); n++) {
    const Draw& d = draws[n];
    float away = -1;
    if (water && sheer(d.material) && d.mesh >= 0 && d.instances >= 0) {
      for (const Instance& at : groups[d.instances].list) {
        const V3 to = sub(placed(at, meshes[d.mesh].centre), eye.at);
        const float near = std::max(std::sqrt(dot(to, to)) - meshes[d.mesh].radius * sizeOf(at), 0.0F);
        away = away < 0 ? near : std::min(away, near);
      }
      away = 1e8F - away;
    }
    order.push_back({away, n});
  }
  if (water) std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
  for (const auto& [place, n] : order) {
    const Draw& d = draws[n];
    if ((d.material == Material::Water || sheer(d.material)) != water || d.material == Material::Fur || d.material == Material::Haze || d.mesh < 0 || d.instances < 0 || (inRound && !d.around)) continue;
    const Mesh& whole = meshes[d.mesh];
    if (!whole.count) continue;
    const int view = inRound ? -1 : viewNow;
    const bool night = lampsReach(n), ready = addonHas(n, view);
    int many[4];
    if (!ready && !(viewNow >= 0 && !inRound && addonKept(viewNow, n, kept))) choose(d, whole, -1, eye, kept, counted);
    for (int k = 0; k < 4; k++) many[k] = ready ? addonMany(n, view, k) : static_cast<int>(kept[k].size());
    if (!many[0] && !many[1] && !many[2] && !many[3]) continue;
    const bool skinned = d.skin >= 0 && whole.skin, together = atOnce(d, whole);
    const Surface own = d.surface >= 0 ? surfaces[d.surface] : [&] {
      Surface s = bare(d.texture < 0);
      s.color = d.texture;
      return s;
    }();
    const bool detail = own.normal >= 0 || own.rough >= 0 || own.glow >= 0, land = d.material == Material::Terrain || d.material == Material::Land;
    const bool weather = weathered(sc, d, skinned), special = weatherOn(sc, d, n) || inTub(d.surface);
    // As on the PC: mud in hundredths, and how wet.
    const float worn = skinned && (d.mud > 0.005F || d.wet > 0.005F) ? std::floor(std::clamp(d.mud, 0.0F, 1.0F) * 100) + std::clamp(d.wet, 0.0F, 1.0F) * 0.99F : 0;
    const bool shines = worn > 0 || special || detail || own.roughness < 0.97F || own.metal > 0;
    FragmentKind which = d.material == Material::Leaves  ? (inTheDark[n] || weather ? kSpecialLeaves : kLeaves)
                               : d.material == Material::Water ? (own.basin != Surface::Basin::None ? kBasin : kWater)
                               : d.material == Material::Stream ? kStream
                               : d.material == Material::Clear ? kClear
                               : d.material == Material::Glow  ? (own.room > 0 && told.sun[3] > 0.25F ? kWindow : kGlow)
                               : land ? (special ? kSpecialLand : kLand)
                               : skinned    ? (worn > 0 ? kWorn : special ? kSpecialPeople : detail ? kDetailPeople : shines && !own.fine ? kShinyPeople : own.fine ? kCoat : kPeople)
                               : d.aside && sc.clearView > 0 && !special && !inMirror ? kAside
                               : d.wind > 0 ? (special ? kSpecialWood : detail ? kDetailWood : shines ? kShinyWood : kWood)
                                            : (special ? kSpecial : detail ? kDetail : shines ? kShiny : kThings);
    const bool round = !inMirror && which >= kShiny && which <= kSpecialPeople && (own.metal > 0 || own.roughness < 0.6F) && besideRound(d);
    if (round || (!inMirror && (which == kWindow || which == kClear))) roundAsked = pictureNumber;
    if (round && roundCounts())
      which = which == kShiny ? kShinyRound : which == kShinyPeople ? kShinyPeopleRound : which == kDetail ? kDetailRound : which == kDetailPeople ? kDetailPeopleRound : which == kSpecial ? kSpecialRound : which == kSpecialPeople ? kSpecialPeopleRound : which;
    const VertexKind side = skinned ? (night ? kSkinNight : kSkin) : together ? (night ? kMeshNightMany : kMeshMany) : night ? kMeshNight : kMesh;
    useVertex(side);
    const VertexSide& v = vertexSide[side];
    const float kind[4] = {d.wind, told.kind[1], told.kind[2], told.kind[3]};
    v.set(v.kind, kind);
    if (skinned) giveSkin(v, d.skin);
    // What the surface is made of is part of the program too.
    if (which <= kWorn || land || which == kClear || which == kWindow) {
      const float surface[8] = {land ? 1 / groundSize : which == kWindow ? std::clamp(own.room, 0.0F, 1.0F) : own.brush, land ? groundShift : own.through,
                                land ? (d.material == Material::Land ? 1.0F : 0.0F) : own.sheen, land ? std::max(sc.sea.high, 0.0F) : worn > 0 ? worn : groundSheet.memory ? own.moss : 0.0F,
                                std::clamp(own.roughness, 0.05F, 1.0F), own.metal, own.glowing, own.bumps};
      if (std::memcmp(said[which], surface, sizeof(surface))) {
        std::memcpy(said[which], surface, sizeof(surface));
        fragmentSide[which].set(land ? "uWorld" : "uSurface", surface);
        if ((shines || which == kClear) && !land && which != kAside) fragmentSide[which].set("uShine", surface + 4);
        fragmentNow = nullptr;
      }
    }
    if (which == kBasin) {
      using Basin = Surface::Basin;
      const float pool[8] = {own.waves, own.flow, own.clear, lampDusk, own.basin == Basin::River ? 1.0F : 0.0F, own.basin == Basin::Bubbling ? 1.0F : 0.0F, own.basin == Basin::Glowing ? 1.0F : 0.0F, 0};
      if (std::memcmp(said[which], pool, sizeof(pool))) {
        std::memcpy(said[which], pool, sizeof(pool));
        fragmentSide[which].set("uPool", pool), fragmentSide[which].set("uPoolKind", pool + 4);
        fragmentNow = nullptr;
      }
    }
    useFragment(which);
    if (land && boundFrom != kLand && boundFrom != kSpecialLand) {
      TyraPs3::bindTexture(0, turfSheet, false, false), TyraPs3::bindTexture(3, rockSheet, false, false), TyraPs3::bindTexture(4, earthSheet, false, false), TyraPs3::bindTexture(7, slabSheet, false, false);
      boundPicture = -2;
    } else if ((which == kLeaves || which == kSpecialLeaves) && boundFrom != kLeaves && boundFrom != kSpecialLeaves) {
      TyraPs3::bindTexture(0, leafSheet, false, false);
      boundPicture = -2;
    } else if (which == kWater || which == kBasin) {
      TyraPs3::bindTexture(3, waveSheet, false, false), TyraPs3::bindTexture(0, ringSheet[ringNow].memory ? ringSheet[ringNow] : waveSheet, true, true);
      boundPicture = -2;
    } else if (!land && d.material != Material::Leaves && boundPicture != own.color) {
      TyraPs3::bindTexture(0, pictureOf(own.color), false, false);
      boundPicture = own.color;
    }
    if (which >= kDetail && which <= kWorn) {
      TyraPs3::bindTexture(3, pictureOf(own.normal >= 0 ? own.normal : even), false, false), TyraPs3::bindTexture(4, pictureOf(own.rough), false, false);
      TyraPs3::bindTexture(7, pictureOf(own.glow), false, false);
    }
    boundFrom = which;
    if (which == kWater || which == kStream || which == kBasin || which == kClear) {
      rsxSetBlendEnable(g, GCM_TRUE);
      rsxSetBlendFunc(g, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_ZERO, GCM_ONE_MINUS_SRC_ALPHA);  // no outlines on what is seen through it
      rsxSetBlendEquation(g, GCM_FUNC_ADD, GCM_FUNC_ADD);
      rsxSetDepthWriteEnable(g, GCM_FALSE);
    }
    for (int level = 0; level < 4; level++) {
      if (!many[level]) continue;
      const Mesh& m = level ? meshes[d.lod[level - 1].mesh] : whole;
      if (!m.count) continue;
      const u32 rows = m.stand && !ready ? standRows(kept[level], own.tint) : 0;
      if (m.stand) {
        const VertexKind flat = together || rows || (ready && addonStands()) ? kStandMany : kStandV;
        useVertex(flat);
        vertexSide[flat].set(vertexSide[flat].kind, kind);
        useFragment(which == kSpecialLeaves ? kSpecialStand : kStand);
        TyraPs3::bindTexture(0, pictureOf(own.color), true, false), TyraPs3::bindTexture(3, pictureOf(own.normal), true, false);
        boundFrom = kStand, boundPicture = -2;
      }
      bindMesh(m, skinned, false);
      counted.drawn += many[level];
      if (m.stand && ready && addonStands()) {
        addonDrawStands(m, n, view, level);
        standsDone();
        if (slowly) giveWay(0);
        continue;
      }
      if (rows) {
        // Those that leave out the same dots go together.
        const std::vector<Kept>& all = kept[level];
        for (size_t from = 0, to; from < all.size(); from = to) {
          for (to = from + 1; to < all.size() && (!slowly || all[to].way == all[from].way);) to++;
          if (slowly) giveWay(all[from].way);
          drawStands(m, rows + static_cast<u32>(from * sizeof(StandRow)), sizeof(StandRow), static_cast<int>(to - from), false);
        }
        standsDone();
        if (slowly) giveWay(0);
        continue;
      }
      if (ready) {
        counted.triangles += static_cast<u32>(many[level]) * (m.count / 3), ordersSent += many[level];
        addonDraw(n, view, level);
        continue;
      }
      if (together) {
        drawAtOnce(v, m, kept[level], own.tint, night && !m.stand, special);
        continue;
      }
      for (const Kept& k : kept[level]) {
        v.set(v.row, k.at->rows, 3);
        const float tint[4] = {k.at->tint[0] * own.tint[0], k.at->tint[1] * own.tint[1], k.at->tint[2] * own.tint[2], 1};
        v.set(v.tint, tint);
        if (night && !m.stand) giveLamps(v, placed(*k.at, m.centre), m.radius * sizeOf(*k.at), special);
        if (slowly) giveWay(k.way);
        drawMesh(m);
      }
      if (slowly) giveWay(0);
    }
  }
  if (slowly) leaveOut(false);
}

/** Boats stay dry (Scene::hulls): a lid nobody sees over the opening of each,
 * before the water is drawn, so that what lies behind it is hidden. The PC asks
 * the same of every dot of water. */
void drawLids(const Scene& sc, V3 eye) {
  gcmContextData* g = gpu();
  bool begun = false;
  for (const Hull& h : sc.hulls) {
    const float* r = h.at.rows;
    const V3 to{eye.x - r[3], eye.y - r[7], eye.z - r[11]};
    const float high = r[1] * to.x + r[5] * to.y + r[9] * to.z;  // the eye, seen from the boat
    if (dot(to, to) > 120.0F * 120.0F || high < *std::max_element(h.rim, h.rim + 8)) continue;
    u32 offset = 0;
    auto* v = static_cast<float*>(TyraPs3::stream(16 * 12, &offset));
    if (!v) return;
    for (int k = 0; k < 16; k++) {
      const float x = k % 2 ? h.wide[k / 2] : -h.wide[k / 2], y = h.rim[k / 2], z = h.stern + (h.bow - h.stern) * static_cast<float>(k / 2) / 7;
      for (int i = 0; i < 3; i++) *v++ = r[i * 4] * x + r[i * 4 + 1] * y + r[i * 4 + 2] * z + r[i * 4 + 3];
    }
    if (!begun) {
      begun = true;
      const float still[4] = {}, own[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
      for (int a : kAll) TyraPs3::unbind(a);
      useVertex(kShadow), useFragment(kNone);
      vertexSide[kShadow].set(vertexSide[kShadow].kind, still), vertexSide[kShadow].set(vertexSide[kShadow].row, own, 3);
      rsxSetColorMask(g, 0);
      rsxSetDepthWriteEnable(g, GCM_TRUE);
      meshNow = nullptr;
    }
    rsxBindVertexArrayAttrib(g, GCM_VERTEX_ATTRIB_POS, 0, offset, 12, 3, kFloats, GCM_LOCATION_CELL);
    rsxInvalidateVertexCache(g);
    rsxDrawVertexArray(g, GCM_TYPE_TRIANGLE_STRIP, 0, 16);
  }
  if (begun) rsxSetColorMask(g, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
}

void drawShadow(const Scene& sc, int cascade, const Cascade& s, V3 eye) {
  gcmContextData* g = gpu();
  constexpr int side = TYRA_PS3_MODERN_SHADOWS;
#ifdef TYRA_XBOX360
  TyraPs3::beginShadow(side);
#else
  const int x = cascade == 1 ? side : 0, y = cascade == 2 ? side : 0;
  const float scale[4] = {side * 0.5F, side * -0.5F, 1, 0}, offset[4] = {x + side * 0.5F, y + side * 0.5F, 0, 0};
  rsxSetViewport(g, x, y, side, side, 0.0F, 1.0F, scale, offset);
  rsxSetScissor(g, x, y, side, side);
  rsxSetClearDepthStencil(g, 0xffffff00);
  rsxClearSurface(g, GCM_CLEAR_Z);
#endif
  rowsOf(s.matrix, told.view, 4);
  vertexNow = nullptr, meshNow = nullptr;
  const Eye from{sidesOf(s.matrix), eye, sc.detail, sc.cull};
  static std::vector<Kept> kept[4];
  int bound = -2;
  for (size_t n = 0; n < draws.size(); n++) {
    const Draw& d = draws[n];
    if (d.mesh < 0 || d.instances < 0 || !castsShadow(d)) continue;
    const Mesh& whole = meshes[d.mesh];
    if (!whole.count) continue;
    const bool ready = addonHas(n, cascade + 1);
    if (!ready && !addonKept(cascade + 1, n, kept)) choose(d, whole, cascade, from, kept, counted);
    const bool skinned = d.skin >= 0 && whole.skin;
    const bool together = atOnce(d, whole);
    const VertexKind kind = skinned ? kShadowSkin : together ? kShadowMany : kShadow;
    const VertexSide& v = vertexSide[kind];
    bool begun = false;
    for (int level = 0; level < 4; level++) {
      const int many = ready ? addonMany(n, cascade + 1, level) : static_cast<int>(kept[level].size());
      if (!many) continue;
      const Mesh& m = level ? meshes[d.lod[level - 1].mesh] : whole;
      if (!m.count) continue;
      if (!begun) {
        begun = true;
        useVertex(kind);
        const float how[4] = {d.wind, 0, 0, 0};
        v.set(v.kind, how);
        if (skinned) giveSkin(v, d.skin);
        const int color = d.surface >= 0 ? surfaces[d.surface].color : d.texture;
        const bool leaves = d.material == Material::Leaves, holes = !leaves && color >= 0 && pictures[color].holes;
        useFragment(leaves ? kLeafHoles : holes ? kHoles : kNone);
        const int want = leaves ? -1 : color;
        if ((leaves || holes) && bound != want) TyraPs3::bindTexture(0, leaves ? leafSheet : pictureOf(color), false, false), bound = want;
      }
      const u32 rows = m.stand && !ready ? standRows(kept[level], nullptr) : 0;
      const bool stands = rows || (m.stand && ready && addonStands());
      if (m.stand) {
        useVertex(together || stands ? kShadowStandMany : kShadowStand);
        const int color = d.surface >= 0 ? surfaces[d.surface].color : -1;
        useFragment(kHoles);
        TyraPs3::bindTexture(0, pictureOf(color), true, false), bound = color;
      }
      bindMesh(m, skinned, true);
      if (stands) {
        if (ready) addonDrawStands(m, n, cascade + 1, level);
        else drawStands(m, rows, sizeof(StandRow), many, true);
        standsDone();
        continue;
      }
      if (ready) {
        counted.triangles += static_cast<u32>(many) * (m.count / 3), ordersSent += many;
        addonDraw(n, cascade + 1, level);
        continue;
      }
      if (together) {
        drawAtOnce(v, m, kept[level], nullptr, false, false);
        continue;
      }
      for (const Kept& k : kept[level]) v.set(v.row, k.at->rows, 3), drawMesh(m);
    }
  }
#ifdef TYRA_XBOX360
  TyraPs3::endShadow(side, cascade, shadowSheet);
#endif
}

#include "ps3_modern_banks.hpp"
#include "ps3_modern_fur.hpp"
#include "ps3_modern_haze.hpp"
#include "ps3_modern_rain.hpp"
#include "ps3_modern_rings.hpp"
#include "ps3_modern_sea.hpp"
#include "ps3_modern_sky.hpp"
#include "ps3_modern_strange.hpp"

// What the PC's choice of mirrors asks for.
bool inside(const Sides& s, const Mesh& m, const Instance& at) { return within(s, placed(at, m.centre), m.radius * sizeOf(at) + 0.5F); }
bool behind(const HidePicture&, const Instance&, const Mesh&, float) { return false; }
constexpr int kMirrorPictures = 3;
}  // namespace
}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
#include "pc_modern_mirror.hpp"
namespace Tyra {
namespace Platform {
namespace Modern {
namespace {
#include "ps3_modern_mirror.hpp"
#include "ps3_modern_around.hpp"

// Only depth from here on, into this picture.
void drawInto(const TyraPs3::TextureImage& sheet) {
  gcmContextData* g = gpu();
#ifndef TYRA_XBOX360
  gcmSurface sf;
  std::memset(&sf, 0, sizeof(sf));
  sf.colorFormat = GCM_SURFACE_A8R8G8B8;
  sf.colorTarget = GCM_SURFACE_TARGET_NONE;
  for (int i = 0; i < 4; i++) sf.colorLocation[i] = GCM_LOCATION_RSX, sf.colorPitch[i] = 64;
  sf.depthFormat = GCM_SURFACE_ZETA_Z16;
  sf.depthLocation = GCM_LOCATION_RSX;
  sf.depthOffset = sheet.offset;
  sf.depthPitch = sheet.pitch;
  sf.type = GCM_SURFACE_TYPE_LINEAR;
  sf.antiAlias = GCM_SURFACE_CENTER_1;
  sf.width = static_cast<u16>(sheet.width), sf.height = static_cast<u16>(sheet.height);
  rsxSetSurface(g, &sf);
  rsxSetAntialiasingControl(g, GCM_FALSE, GCM_FALSE, GCM_FALSE, 0xFFFF);
  for (int i = 0; i < 8; i++) rsxSetViewportClip(g, i, sf.width, sf.height);
#endif
  rsxSetColorMask(g, 0);
  rsxSetPolygonOffsetFillEnable(g, GCM_TRUE);
  rsxSetPolygonOffset(g, 2.0F, 1.5F);
}
#include "ps3_modern_lamps.hpp"

void drawGrass(const Scene& sc, const Eye& eye) {
  const int side = static_cast<int>(std::sqrt(static_cast<float>(std::max(sc.grassBlades, 0)))) / kGrassAcross * kGrassAcross;
  const auto part = [](float v) { return std::clamp(v, 0.0F, 1.0F); };
  const float cel = part(sc.celLand < 0 ? sc.cel : sc.celLand);
  const GrassLook look{step01(0.55F, 1.0F, cel), part(sc.spring), part(sc.autumn), part(sc.bare), part(sc.snow), part(sc.mud), part(sc.parched)};
  static int wave = -1, sideWas = -1;
  static float radiusWas = -1;
  static float lastX = 0, lastZ = 0;
  // Set down somewhere else, all of it is wanted at once.
  const bool anew = wave != grassWave || side != sideWas || radiusWas != sc.grassRadius || std::hypot(sc.player[0] - lastX, sc.player[2] - lastZ) > sc.grassRadius * 0.5F;
  lastX = sc.player[0], lastZ = sc.player[2];
  // Seasons and weather change slowly: the patches follow in steps, a few with
  // each picture (tendRing).
  const auto moved = [&](float GrassLook::*v) { return std::fabs(look.*v - grassLook.*v) > 0.04F || (look.*v != grassLook.*v && (look.*v == 0 || look.*v == 1)); };
  if (anew || moved(&GrassLook::flat) || moved(&GrassLook::spring) || moved(&GrassLook::autumn) || moved(&GrassLook::bare) || moved(&GrassLook::snow) || moved(&GrassLook::mud) || moved(&GrassLook::dust)) grassLook = look;
  if (anew) {
    wave = grassWave, sideWas = side, radiusWas = sc.grassRadius;
    for (GrassRing& r : grassRings) {
      for (GrassPatch& p : r.patches) dropPatch(p);
      r.patches.clear();
    }
    if (side >= kGrassAcross)
      for (int k = 0; k < 2; k++) {
        GrassRing& r = grassRings[k];
        r.radius = sc.grassRadius * (k ? 2.2F : 0.55F), r.inner = k ? sc.grassRadius * 0.55F : 0;
        r.step = 2 * r.radius / static_cast<float>(side), r.cells = side / kGrassAcross;
      }
  }
  if (side < kGrassAcross || !groundTexels) return landChanged.clear();
  // One list of corners fits all patches: they differ only in how many blades.
  static u32 fineAt = 0, plainAt = 0, cornersAt = 0;
  if (!fineAt) {
    constexpr int kMost = 65536 / 7, kOrder[15] = {0, 1, 2, 2, 1, 3, 2, 3, 4, 4, 3, 5, 4, 5, 6};
    void* fine = cardMemory(kMost * 15 * 2, &fineAt);
    void* plain = cardMemory(65535 * 2, &plainAt);
    auto* corner = static_cast<float*>(cardMemory(10 * 16, &cornersAt));
    if (!fine || !plain || !corner) return;
    // Every corner of a blade, then the three of a plain one: how far up it is,
    // which side and how far out, how far up on a flower, whether it is its head.
    for (int c : {0, 1, 2, 3, 4, 5, 6, 0, 1, 6}) {
      const float up = static_cast<float>(c / 2) / 3.0F;
      *corner++ = up, *corner++ = c == 6 ? 0 : (c % 2 == 0 ? -1.0F : 1.0F) * (1 - up * 0.6F);
      *corner++ = c == 2 || c == 3 ? 0.80F : c == 4 || c == 5 ? 0.92F : up, *corner++ = c >= 4 ? 1 : 0;
    }
    putShorts(fine, kMost * 15, [&](size_t k) { return k / 15 * 7 + kOrder[k % 15]; });
    putShorts(plain, 65535, [](size_t k) { return k; });
  }
  useFragment(shut.empty() ? kGrassF : kSpecialGrass);
  meshNow = nullptr;
  // The chip reads a blade again for each of its corners, and the list of
  // corners again for each blade.
  rsxSetFrequencyDividerOperation(gpu(), 1 << GCM_VERTEX_ATTRIB_TEX1);
  for (GrassRing& r : grassRings) {
    if (!landChanged.empty()) tellPatches(r);
    tendRing(r, sc.player, sc.detail, anew ? 1 << 20 : 3, anew);
    // By night the patches that lamps reach have a program of their own.
    for (const VertexKind kind : {kGrassV, kGrassNight}) {
      const bool night = kind == kGrassNight;
      if (night && (lampsNow.empty() || lampDusk <= 0)) continue;
      useVertex(kind);
      const VertexSide& v = vertexSide[kind];
      const float blade[4] = {OmniSpu::widestBlade(r.inner > 0, r.radius), grassLook.flat, 0, 0};
      v.set(v.blade, blade);
      const float player[4] = {sc.player[0], sc.player[1], sc.player[2], 1 / r.radius};
      v.set(v.player, player);
      const float half = r.step * static_cast<float>(r.cells) / 2;
      for (const GrassPatch& p : r.patches) {
        if (!p.blades || p.growing) continue;
        const float x = static_cast<float>(p.x) * half * 2 + half, z = static_cast<float>(p.z) * half * 2 + half;
        const float up = (p.high - p.low) / 2;
        const V3 middle{x, (p.high + p.low) / 2, z};
        const float round = std::sqrt(half * half * 2 + up * up) + 1;
        if (eye.cull && !within(eye.sides, middle, round)) continue;
        const LampsOf lamps = lampDusk > 0 ? lampsFor(middle, round, false) : LampsOf{};
        if (night != (lamps.lamp[0] != nullptr)) continue;
        if (night) giveLamps(v, lamps);
        const float at[4] = {x, p.y, z, r.inner};
        v.set(v.at, at);
        const u32 each = p.full ? 7 : 3, wide = sizeof(GrassBlade);
        bind(GCM_VERTEX_ATTRIB_POS, p.offset, wide, 4, kShorts, each);
        bind(GCM_VERTEX_ATTRIB_TEX0, p.offset + 8, wide, 4, kShorts, each);
        bind(GCM_VERTEX_ATTRIB_COLOR0, p.offset + 16, wide, 4, kBytes, each);
        bind(GCM_VERTEX_ATTRIB_TEX2, p.offset + 20, wide, 4, kBytes, each);
        bind(GCM_VERTEX_ATTRIB_NORMAL, p.offset + 24, wide, 4, kBytes, each);
        bind(GCM_VERTEX_ATTRIB_TEX1, cornersAt + (p.full ? 0 : 7 * 16), 16, 4, kFloats, each);
        const u32 corners = static_cast<u32>(p.blades) * (p.full ? 15 : 3);
        rsxDrawIndexArray(gpu(), GCM_TYPE_TRIANGLES, TyraPs3::placeOf(p.full ? fineAt : plainAt), corners, GCM_INDEX_TYPE_16B, TyraPs3::locationOf(p.full ? fineAt : plainAt));
        counted.blades += static_cast<size_t>(p.blades), counted.triangles += corners / 3;
      }
    }
  }
  landChanged.clear();
  for (int a : kAll) TyraPs3::unbind(a);
  rsxSetFrequencyDividerOperation(gpu(), 0);
}

void drawFlat(float width, float height) {
  if (screenList.empty()) return;
  gcmContextData* g = gpu();
  struct Corner {
    float at[4];
    u8 color[4];
  };
  u32 offset = 0;
  auto* to = static_cast<Corner*>(TyraPs3::stream(static_cast<u32>(screenList.size() * sizeof(Corner)), &offset));
  if (to) {
    for (const ScreenVertex& s : screenList) {
      // A hair off the whole dots: where two triangles meet right on a line of
      // them, the chip draws that line for both.
      *to = {{(s.x + 0.06F) / width * 2 - 1, 1 - (s.y + 0.06F) / height * 2, s.u, s.v}, {}};
      std::memcpy(to++->color, s.color, 4);
    }
    for (int a : kAll) TyraPs3::unbind(a);
    useVertex(kScreenV);
    useFragment(kScreenF);
    rsxSetDepthTestEnable(g, GCM_FALSE);
    rsxSetDepthWriteEnable(g, GCM_FALSE);
    rsxSetBlendEnable(g, GCM_TRUE);
    rsxSetBlendFunc(g, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_ZERO, GCM_ONE);
    rsxSetBlendEquation(g, GCM_FUNC_ADD, GCM_FUNC_ADD);
    rsxBindVertexArrayAttrib(g, GCM_VERTEX_ATTRIB_POS, 0, offset, sizeof(Corner), 4, kFloats, GCM_LOCATION_CELL);
    rsxBindVertexArrayAttrib(g, GCM_VERTEX_ATTRIB_COLOR0, 0, offset + 16, sizeof(Corner), 4, kBytes, GCM_LOCATION_CELL);
    rsxInvalidateVertexCache(g);
    for (const ScreenBatch& b : screenBatches) {
      const int texture = b.page == -1 ? white : b.page < -1 ? -2 - b.page : fontPages[static_cast<size_t>(b.page)].texture;
      TyraPs3::bindTexture(0, pictureOf(texture), true, true, b.page < -1 && screenList[b.first].u > 3.5F);
      rsxDrawVertexArray(g, GCM_TYPE_TRIANGLES, b.first, b.count);
    }
  }
}

}  // namespace
}  // namespace Modern

// What the PC layer offers beside the drawing and a console has no use for.
namespace Pc {
GLFWwindow* window() { return nullptr; }
void keepEscape() {}
void padKeys(bool) {}
const Card& card() {
  static const Card c{Card::Kind::Own, "RSX", "", 0.25F};
  return c;
}
void frameRate(float, Screen) {}
float frameRate() { return 60; }
float waited() { return static_cast<float>(TyraPs3::waitedLast() * 1000); }
void grabFrame(unsigned char* rgba) { TyraPs3::grabFrame(rgba); }
void doing(const char* what) {
  float card = 0, most = 0;
  graphicsMemory(&card, &most);
  std::printf("TyraX PS3: %.1f s, %s (memory: %.1f MB of the program's, %.0f MB left; %.1f MB of pictures and shapes)\n",
              static_cast<double>(sysGetSystemTime()) / 1e6, what, static_cast<double>(mallinfo().uordblks + TyraPs3::largeBytes()) / 1048576,
              static_cast<double>(tyraPs3FreeRamBytes()) / 1048576, static_cast<double>(card));
}
void graphicsMemory(float* used, float* most) {
  float main = 0;
  TyraPs3::roomUsed(used, &main);
  *used += main, *most = 256 + 88;
}
}  // namespace Pc

namespace Modern {

void render(const Scene& sc) {
  prepare();
  if (!groundTexels) setGround(1, 1.0F, {0, 0, 0, 0});
  gcmContextData* g = gpu();
  pictureNumber++;
  stage("looking after memory");
  sweep(), moveHome(counted.frameMs);
  stage("starting a picture");
  counted = Stats{}, stageTriangles = 0;
  // The 3D is drawn into the upper left part of the picture when it is to be
  // smaller (Sharp Enough); finish() spreads it out.
  TyraPs3::Surface to = TyraPs3::backBuffer();
  counted.cardMs = static_cast<float>(TyraPs3::cardTime() * 1000);
  static u64 lastAt = 0;
  const u64 at = sysGetSystemTime();
  if (lastAt) counted.frameMs = static_cast<float>(at - lastAt) / 1000.0F;
  counted.processorMs = std::max(0.0F, counted.frameMs - static_cast<float>(TyraPs3::waitedLast() * 1000));
  lastAt = at;
  counted.scale = sizeFor(sc), counted.edges = TyraPs3::smoothEdges() ? 2 : 1;
  // Even sizes: some of what comes after works at the half.
  to.width = std::max(static_cast<int>(static_cast<float>(to.width) * counted.scale + 0.5F) & ~1, 64);
  to.height = std::max(static_cast<int>(static_cast<float>(to.height) * counted.scale + 0.5F) & ~1, 64);
  counted.width = to.width, counted.height = to.height;
  const auto set4 = [](float* o, float x, float y, float z, float w) { o[0] = x, o[1] = y, o[2] = z, o[3] = w; };
  const auto part01 = [](float v) { return std::clamp(v, 0.0F, 1.0F); };

  // --- light and sky, as render() in pc_modern_vk.cpp
  const V3 eye{sc.eye[0], sc.eye[1], sc.eye[2]}, forward = unit(sub({sc.look[0], sc.look[1], sc.look[2]}, eye));
  Hour now = skyAt(sc.hour, sc.clouds);
  {  // a bold day (Scene::vivid); under clouds the sky has no blue to deepen
    constexpr float kTop[3] = {0.50F, 0.70F, 0.98F}, kLow[3] = {0.52F, 0.70F, 0.92F}, kPuffs[3] = {0.86F, 0.90F, 0.97F};
    const float blue = part01(sc.vivid) * now.day * (1 - 0.7F * part01(sc.clouds));
    for (int c = 0; c < 3; c++) now.top[c] *= 1 + (kTop[c] - 1) * blue, now.horizon[c] *= 1 + (kLow[c] - 1) * blue, now.cloud[c] *= 1 + (kPuffs[c] - 1) * blue, now.light[c] *= 1 + 0.18F * blue;
  }
  rainPrograms(sc);
  bankPrograms(sc);
  strangeSky(sc, now);
  const float h24 = std::fmod(std::fmod(sc.hour, 24.0F) + 24.0F, 24.0F);
  const bool isDay = h24 >= kSunrise && h24 <= kSunset;
  const float part = isDay ? (h24 - kSunrise) / (kSunset - kSunrise) : std::fmod(h24 - kSunset + 24.0F, 24.0F) / (24.0F - kSunset + kSunrise);
  const float turn = 3.14159265F * part;
  V3 disc = unit({std::cos(turn), std::sin(turn) * 0.85F, 0.45F});
  if (!isDay && !sc.moons.empty()) {
    const Moon& m = sc.moons[0];
    const float road = turn - 3.14159265F * m.behind / (24.0F - kSunset + kSunrise);
    disc = unit({std::cos(road), std::sin(road) * 0.85F, m.lean});
    const float full = part01(m.full), up = part01(disc.y / 0.12F + 0.5F), as[3] = {1.0F, 1.03F, 1.07F};
    for (int c = 0; c < 3; c++) now.light[c] *= m.light * full * full * up * m.color[c] / as[c];
  }
  stormSky(sc, now);
  const float starry = part01(sc.starlight) * now.stars, bright = 1 + 4.5F * starry + 5 * part01(sc.paleNight);
  for (int c = 0; c < 3; c++) now.top[c] *= 1 + 1.2F * starry, now.horizon[c] *= 1 + 1.5F * starry;
  const V3 sun = unit({disc.x, std::max(disc.y, 0.16F), disc.z});
  const float clouds = part01(sc.clouds), time = sc.time;

  // --- the view
  const float aspect = TyraPs3::screenAspect(), tanY = std::tan(sc.fovY * 0.5F), nearAt = 0.1F, farAt = 3000.0F;
  M4 proj;
  proj.m[0] = 1.0F / (tanY * aspect), proj.m[5] = 1.0F / tanY;
  proj.m[10] = -(farAt + nearAt) / (farAt - nearAt), proj.m[14] = -2 * farAt * nearAt / (farAt - nearAt), proj.m[11] = -1.0F;
  const M4 viewProj = mul(proj, lookAt(eye, {sc.look[0], sc.look[1], sc.look[2]}, {0, 1, 0}));

  constexpr float ends[4] = {0.1F, 14.0F, 55.0F, 220.0F};
  static Cascade cascades[3];
  static u32 drawnAt[3] = {};
  bool redraw[3];
  for (int k = 0; k < 3; k++) {
    // The two far ones take turns; each keeps its last picture meanwhile.
    redraw[k] = k == 0 || !drawnAt[k] || pictureNumber % 2 == static_cast<u32>(k - 1);
    if (redraw[k]) cascades[k] = shadowOf(eye, forward, sun, k ? ends[k] * 0.8F : nearAt, ends[k + 1], tanY, aspect), drawnAt[k] = pictureNumber;
  }

  set4(told.eye, eye.x, eye.y, eye.z, sc.water);
  set4(told.sun, sun.x, sun.y, sun.z, now.day);
  set4(told.sunColor, now.light[0], now.light[1], now.light[2], 1.0F / shadowSheet.width);
  set4(told.top, now.top[0], now.top[1], now.top[2], now.day);
  set4(told.horizon, now.horizon[0], now.horizon[1], now.horizon[2], 0);
  const float lean = 1 / std::max(sun.y, 0.25F), slow = std::fmod(time, 64000.0F) / 64.0F;
  set4(told.drift, sun.x * lean, sun.z * lean, slow, slow);
  if (sc.wind[0] == 0 && sc.wind[1] == 0) set4(told.wind, 0.87F, 0, 0.49F, time);
  else set4(told.wind, sc.wind[0], 0, sc.wind[1], time);
  set4(told.kind, 0, part01(sc.mist), sc.water, clouds);
  rowsOf(cascades[0].matrix, told.near, 3);
  set4(told.year, part01(sc.spring), part01(sc.autumn), part01(sc.bare), part01(sc.snow));

  // --- the same for every fragment program, written into each
  float low[4], high[4], flat[4];
  for (int c = 0; c < 3; c++) {
    constexpr float kDayGround[3] = {0.36F, 0.33F, 0.27F}, kNightGround[3] = {0.018F, 0.022F, 0.034F}, kDaySky[3] = {0.40F, 0.42F, 0.42F},
                    kNightSky[3] = {0.030F, 0.045F, 0.085F}, kShade[3] = {0.52F, 0.60F, 0.86F}, kGreen[3] = {0.94F, 1.10F, 0.76F},
                    kStrawy[3] = {1.16F, 1.06F, 0.72F}, kWhite[3] = {1.45F, 1.55F, 1.85F};
    const float own = mixed(1, mixed(mixed(kGreen[c], kStrawy[c], part01(sc.autumn)), kWhite[c], part01(sc.snow)), part01(sc.meadow));
    low[c] = mixed(kNightGround[c] * bright, kDayGround[c] * own, now.day);
    high[c] = now.top[c] * 0.62F + mixed(kNightSky[c] * bright, kDaySky[c], now.day) * strange.shade[c];
    flat[c] = mixed(kNightSky[c] * bright, kShade[c], now.day) * strange.shade[c];
  }
  low[3] = ends[3], high[3] = 0;
  const Cascade &a = cascades[0], &b = cascades[1], &d = cascades[2];
  float tiles[4] = {ends[1], ends[2], (1 - clouds) * now.day, 0.0006F}, deep[4], second[4], third[4];
  const auto other = [&](const Cascade& o, float x, float y, float* out) {
    const float s = a.radius / o.radius;
#ifdef TYRA_XBOX360  // y: which of the three, from above
    set4(out, s * 0.5F, s / -6, 0.5F + (a.cx - o.cx) / o.radius * 0.5F, (y + 0.5F) / 3 - (a.cy - o.cy) / o.radius / 6);
#else
    set4(out, s * 0.25F, s * -0.25F, x + 0.25F + (a.cx - o.cx) / o.radius * 0.25F, y + 0.25F - (a.cy - o.cy) / o.radius * 0.25F);
#endif
  };
#ifdef TYRA_XBOX360
  other(b, 0, 1, second), other(d, 0, 2, third);
#else
  other(b, 0.5F, 0, second), other(d, 0, 0.5F, third);
#endif
  set4(deep, a.length / b.length, (b.from - a.from) / b.length - 0.0012F, a.length / d.length, (d.from - a.from) / d.length - 0.0018F);
  const float year[4] = {part01(sc.spring), part01(sc.autumn), part01(sc.bare), part01(sc.snow)};
  const float cels[4] = {part01(sc.cel), part01(sc.celPeople < 0 ? sc.cel : sc.celPeople), part01(sc.celLand < 0 ? sc.cel : sc.celLand), part01(sc.celSky < 0 ? sc.cel : sc.celSky)};
  for (int k = 0; k < kLit; k++) {
    const FragmentSide& f = fragmentSide[k];
    const int whose = k == kThings || k == kShiny || k == kDetail || k == kSpecial || k == kShinyRound || k == kDetailRound || k == kSpecialRound || k == kGlow || k == kWindow || k == kClear || k == kMirror ? 0 : k == kPeople || k == kShinyPeople || k == kDetailPeople || k == kSpecialPeople || k == kShinyPeopleRound || k == kDetailPeopleRound || k == kSpecialPeopleRound || k == kWorn || k == kCoat || k == kFurF || k == kFurFine ? 1 : k >= kSky && k <= kStorm ? 3 : 2;
    told.horizon[3] = cels[whose], flat[3] = step01(0.55F, 1.0F, cels[whose]);
    f.set("uSun", told.sun), f.set("uSunColor", told.sunColor), f.set("uLow", low), f.set("uHigh", high), f.set("uFlat", flat);
    f.set("uHorizon", told.horizon);
    const float top[4] = {now.top[0], now.top[1], now.top[2], time};
    f.set("uTop", top), f.set("uEye", told.eye);
    f.set("uTiles", tiles), f.set("uSecond", second), f.set("uThird", third), f.set("uDeep", deep), f.set("uYear", year);
  }
  told.horizon[3] = 0;
  const float free_[4] = {sc.player[0] - eye.x, sc.player[1] + 1 - eye.y, sc.player[2] - eye.z, std::max(sc.clearView, 0.0F)};
  const float world[4] = {1 / groundSize, groundShift, 0, 0.16F * 6 * std::clamp(sc.waves, 0.0F, 3.0F)}, around[4] = {sc.player[0], sc.player[2], groundSize * 0.46F, 0};
  for (int k : {kWater, kSea}) fragmentSide[k].set("uWorld", world), fragmentSide[k].set("uAround", around);
  const float line[4] = {sc.sea.x, sc.sea.z, sc.sea.high > 0 ? sc.sea.out[0] : 0, sc.sea.high > 0 ? sc.sea.out[1] : 0}, tall[4] = {std::max(sc.sea.high, 0.0F), 0, 0, 0};
  for (int k : {kLand, kSpecialLand, kSea}) fragmentSide[k].set("uSea", line);
  fragmentSide[kSea].set("uSeaMore", tall);
  const float cloud[4] = {now.cloud[0], now.cloud[1], now.cloud[2], clouds}, face[4] = {disc.x, disc.y, disc.z, isDay ? 0.0F : 1.0F};
  const float stars[4] = {now.stars, starry, part01(sc.mist * 2), 0}, whole[4] = {1, 1, 1, 1}, quarter[4] = {0.25F, 0.25F, 1, 1};
  skyKind = skyFor(sc, isDay, starry);
  const FragmentSide& above = fragmentSide[skyKind];
  above.set("uCloud", cloud), above.set("uDisc", face), above.set("uStars", stars);
  strange.disc = disc;
  tellStorm(sc, now, sun);
  if (strange.any)
    for (int k = kVeins; k <= kStorm; k++) fragmentSide[k].set("uCloud", cloud), fragmentSide[k].set("uDisc", face);
  if (skyKind != kSky) tellPainted(above, sc, isDay, turn, now.cloud, clouds);
  fragmentSide[kHoles].set("uScale", whole), fragmentSide[kLeafHoles].set("uScale", quarter);

  // --- where daylight doesn't come, and the weather
  const float dusk = std::max(0.0F, 1.0F - now.day / 0.7F);
  lampDusk = dusk;
  stage("finding what stands in the dark");
  markDark(sc, eye);
  stage("starting a picture");
  static bool toldBefore = true;  // the first time, and once more when it ends
  const bool tell = rainTurned || banksTurned || !shut.empty() || sc.wet > 0 || sc.snow > 0 || sc.mud > 0 || sc.parched > 0;
  if (tell || toldBefore) {
    toldBefore = tell;
    float ball[8][4] = {}, how[8] = {1, 1, 1, 1, 1, 1, 1, 1}, roof[4][4] = {}, more[4][4] = {};
    for (float(&b)[4] : ball) b[3] = 1;
    for (size_t k = 0; k < shut.size(); k++) set4(ball[k], shut[k].at.x, shut[k].at.y, shut[k].at.z, 1 / (shut[k].reach * shut[k].reach)), how[k] = 1 - shut[k].how;
    std::vector<std::pair<float, size_t>> near;
    for (size_t k = 0; k + 5 < sc.roofs.size(); k += 6) near.push_back({std::fabs(sc.roofs[k] - sc.player[0]) + std::fabs(sc.roofs[k + 1] - sc.player[2]), k});
    std::sort(near.begin(), near.end());
    for (size_t k = 0; k < 4 && k < near.size(); k++) {
      const float* r = &sc.roofs[near[k].second];
      set4(roof[k], r[0], r[1], r[2], r[3]), set4(more[k], std::cos(r[4]), std::sin(r[4]), r[5], 1);
    }
    const float weather[4] = {part01(sc.snow), part01(sc.wet), dusk, 0}, none[4] = {0, 0, dusk, 0};
    for (int k : {kSpecial, kSpecialPeople, kSpecialWood, kSpecialRound, kSpecialPeopleRound, kWorn, kSpecialLand, kSpecialLeaves, kSpecialStand, kSpecialGrass, kBasin}) {
      const FragmentSide& f = fragmentSide[k];
      static const char* const kDarks[8] = {"uDark[0]", "uDark[1]", "uDark[2]", "uDark[3]", "uDark[4]", "uDark[5]", "uDark[6]", "uDark[7]"};
      static const char* const kRoofs[4] = {"uRoof[0]", "uRoof[1]", "uRoof[2]", "uRoof[3]"}, *const kMore[4] = {"uRoofMore[0]", "uRoofMore[1]", "uRoofMore[2]", "uRoofMore[3]"};
      for (int i = 0; i < 8; i++) f.set(kDarks[i], ball[i]);
      f.set("uDarkHow[0]", how), f.set("uDarkHow[1]", how + 4), f.set("uWeather", k == kSpecialPeople || k == kSpecialPeopleRound || k == kWorn ? none : weather);
      for (int i = 0; i < 4; i++) f.set(kRoofs[i], roof[i]), f.set(kMore[i], more[i]);
    }
  }
  if (tell) {
    // The land's program asks how open a place is even when it doesn't rain.
    const float soil[4] = {part01(sc.mud), part01(sc.parched), 0, 0}, wet[4] = {part01(sc.snow), std::max(part01(sc.wet), 0.001F), dusk, 0};
    fragmentSide[kSpecialLand].set("uSoil", soil), fragmentSide[kSpecialLand].set("uWeather", wet);
  }
  for (int k : {kSpecial, kSpecialPeople, kSpecialWood, kSpecialRound, kSpecialPeopleRound}) {
    const float ground[4] = {1 / groundSize, groundShift, 0, 0};
    fragmentSide[k].set("uWorld", ground);
  }

  // --- lamps, once the light goes, and in the dark
  lampsNow.clear();
  if (dusk > 0 || !shut.empty())
    for (size_t k = 0; k * 4 + 3 < sc.lamps.size(); k++) {
      const float* l = &sc.lamps[k * 4];
      const V3 away = sub({l[0], l[1], l[2]}, eye);
      if (dot(away, away) > 250.0F * 250.0F) continue;
      const float reach = std::max(l[3], 0.01F), candle[3] = {2.6F, 1.45F, 0.6F};
      const float* c = k * 3 + 2 < sc.lampColors.size() ? &sc.lampColors[k * 3] : candle;
      lampsNow.push_back({{l[0], l[1], l[2], 1 / (reach * reach)}, {c[0], c[1], c[2], 0}});
    }
  // Land reaches past more lamps than it can have (lampsFor), so those before
  // the player's feet come first.
  std::sort(lampsNow.begin(), lampsNow.end(), [&](const Lamp& a, const Lamp& b) {
    const V3 p = sub({a.at[0], a.at[1], a.at[2]}, eye), q = sub({b.at[0], b.at[1], b.at[2]}, eye);
    return dot(p, p) < dot(q, q);
  });
  counted.lamps = static_cast<int>(lampsNow.size());

  Eye seen{sidesOf(viewProj), eye, sc.detail, sc.cull};
  // Half as long as on a PC: meanwhile two shapes are drawn instead of one.
  if (sc.fade > 0 && haveWays()) seen.fade = std::max(sc.fade * 0.5F, 1e-3F);
  if (sc.hide && sc.cull && !hiding.empty()) {
    stage("finding what is hidden");
    startHiders(seen, viewProj);
  }
  const Eye suns[3] = {{sidesOf(cascades[0].matrix), eye, sc.detail, sc.cull}, {sidesOf(cascades[1].matrix), eye, sc.detail, sc.cull}, {sidesOf(cascades[2].matrix), eye, sc.detail, sc.cull}};
  const auto now3 = [&](int k) { return shadowSheet.memory && redraw[k] ? &suns[k] : nullptr; };
  const Eye* const eyes[4] = {&seen, now3(0), now3(1), now3(2)};
  stage("gathering things alike");
  addonScene(sc, viewProj);
  addonStart(sc, eyes);
#ifndef TYRA_XBOX360
  stage("finding mirrors");
  findReflections(sc, seen, viewProj, to, tanY);
#endif
  addonTold();

  stage("waiting for the joints");
  // --- the sun's shadows
  rsxSetAlphaTestEnable(g, GCM_FALSE);
  rsxSetBlendEnable(g, GCM_FALSE);
  rsxSetCullFaceEnable(g, GCM_FALSE);
  rsxSetStencilTestEnable(g, GCM_FALSE);
  rsxSetDepthTestEnable(g, GCM_TRUE);
  rsxSetDepthWriteEnable(g, GCM_TRUE);
  rsxSetDepthFunc(g, GCM_LEQUAL);
  rsxInvalidateTextureCache(g, GCM_INVALIDATE_TEXTURE);
  vertexNow = nullptr, fragmentNow = nullptr, meshNow = nullptr;
  TyraPs3::Spu::wait(crowdBatch());  // the joints of all crowds are there from here on
  if (shadowSheet.memory) {
  stage("drawing shadows");
    drawInto(shadowSheet);
    for (int k = 0; k < 3; k++)
      if (redraw[k]) drawShadow(sc, k, cascades[k], eye);
  }
  stage("drawing the shadows of lamps");
  lampPass.draw(sc, seen);
  rsxSetPolygonOffsetFillEnable(g, GCM_FALSE);
  // --- the picture
  rsxInvalidateTextureCache(g, GCM_INVALIDATE_TEXTURE);
  rsxSetColorMask(g, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
  TyraPs3::bindTexture(1, shadowSheet, true, true);
  TyraPs3::bindTexture(2, patchSheet, false, false);
  TyraPs3::bindTexture(5, groundSheet, !groundRolls, !groundRolls);
  TyraPs3::bindTexture(6, hashSheet, false, false, true);
  const V3 right = unit(cross(forward, {0, 1, 0})), up = cross(right, forward);
  stage("drawing what lies round");
  const float all[4] = {0, 0, 1, 0};
  for (int k : {kLeaves, kSpecialLeaves}) fragmentSide[k].set("uClear", all);  // mirrors keep every leaf
  drawRound(sc, face, tiles);
  stage("drawing mirrors");
#ifdef TYRA_XBOX360  // known already, and it tells how much of the water shows
  if (sc.hide && sc.cull && !hiding.empty() && hidersDrawn()) seen.hidden = &hidden;
  findReflections(sc, seen, viewProj, to, tanY);
#endif
  drawReflections(sc, viewProj, forward, right, up, tanY * aspect, tanY, tiles);
  for (int k : {kLeaves, kSpecialLeaves, kAside}) fragmentSide[k].set("uClear", free_);
  TyraPs3::setSurface(to);
  rowsOf(viewProj, told.view, 4);
  vertexNow = nullptr, fragmentNow = nullptr, meshNow = nullptr;
  stage("drawing things");
  if (sc.hide && sc.cull && !hiding.empty() && hidersDrawn()) seen.hidden = &hidden;
  drawThings(sc, seen, false);
  drawFur(sc, seen);
  stage("drawing grass");
  drawGrass(sc, seen);

  drawMirrors(seen);
  drawSky(forward, right, up, tanY * aspect, tanY);
  stage("drawing water");
  drawLids(sc, eye);
  passRings(sc);
  drawSea(sc, forward, tanY, aspect);
  drawThings(sc, seen, true);
  drawHaze(sc, seen, low, high);
  float open = 1;  // less light from elsewhere where no daylight comes
  for (const Shut& s : shut)
    if (const V3 away = sub(s.at, eye); dot(away, away) < s.reach * s.reach) open = std::min(open, 1 - s.how);
  const auto others = [&](const float* c) { return (0.30F * c[0] + 0.59F * c[1] + 0.11F * c[2]) * open; };
  Finish f{eye, forward, right, up, disc, sun, tanY * aspect, tanY, nearAt, farAt, {now.light[0], now.light[1], now.light[2]}, isDay,
           {others(low), others(high), others(told.sunColor) * 0.35F}, lampsShown(eye, forward, seen), &viewProj, told.near, tiles, second, third, deep};
  if (!finish(sc, f, to)) TyraPs3::setSurface(TyraPs3::backBuffer());
  drawFlat(static_cast<float>(TyraPs3::backBuffer().width), static_cast<float>(TyraPs3::backBuffer().height));

  // The engine's own drawing goes on from here, with one picture and two lists.
  for (int at : kAll) TyraPs3::unbind(at);
  for (int unit : {1, 2, 3, 4, 5, 6, 7, 8, 9}) rsxTextureControl(g, unit, GCM_FALSE, 0, 0, GCM_TEXTURE_MAX_ANISO_1);
  rsxSetBlendEnable(g, GCM_FALSE);
  rsxSetDepthTestEnable(g, GCM_TRUE);
  rsxSetDepthWriteEnable(g, GCM_TRUE);
#ifdef TYRA_360_ADDON
  addonDone();  // nobody looks through the lists any more
#endif
  screenList.clear(), screenBatches.clear(), draws.clear(), hiding.clear(), joints.clear(), muddyJoints.clear(), jointOrdersAt.clear(), crowdParts.clear();
  stage(nullptr);
  TyraPs3::doingNow = "done drawing";
  tellStages();
  shown = counted;
  if (pictureNumber == 1) {
    float card = 0, main = 0;
    TyraPs3::roomUsed(&card, &main);
    std::printf("TyraX PS3: %.1f MB of graphics memory and %.1f MB of main memory in the modern look\n", card, main);
  }
}

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
