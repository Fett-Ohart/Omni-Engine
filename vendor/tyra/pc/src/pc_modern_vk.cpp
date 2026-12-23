/*
# TyraX PC target - the modern draw path on Vulkan (pc_modern.hpp).
# Licensed under Apache License 2.0
#
# render(): three sun shadow maps, then what mirrors and water show, then the scene into a 4x anti-aliased HDR
# image, then bloom and tone mapping into the frame the engine shows. When the
# 3D is drawn smaller than the window, FSR 1 scales it up on the way. Depth is
# reversed (1 near, 0 far) so a view of kilometres does not flicker.
*/

#include "pc_internal.hpp"
#include "pc_modern.hpp"
#include "pc_modern_pace.hpp"

#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <thread>
#include <utility>

#include "modern_full_vert.h"
#include "modern_glow_frag.h"
#include "modern_grass_frag.h"
#include "modern_grass_vert.h"
#include "modern_hair_first_frag.h"
#include "modern_hair_frag.h"
#include "modern_hair_seen_frag.h"
#include "modern_mesh_frag.h"
#include "modern_mesh_vert.h"
#include "modern_screen_frag.h"
#include "modern_screen_vert.h"
#include "modern_first_frag.h"
#include "modern_shadow_frag.h"
#include "modern_sharpen_frag.h"
#include "modern_air_frag.h"
#include "modern_between_frag.h"
#include "modern_bounce_frag.h"
#include "modern_steady_frag.h"
#include "modern_ways_frag.h"
#include "modern_ways_vert.h"
#include "modern_corner_frag.h"
#include "modern_fewer_frag.h"
#include "modern_sky_frag.h"
#include "modern_soften_frag.h"
#include "modern_tone_frag.h"
#include "modern_upscale_frag.h"
#include "pc_vk_internal.hpp"
#include "pc_modern_crew.hpp"
#include "pc_modern_gust.hpp"
#include "pc_modern_hide.hpp"
#include "pc_modern_holes.hpp"
#include "pc_modern_lamps.hpp"
#include "pc_modern_ripples.hpp"
#include "pc_modern_simpler.hpp"
#include "pc_paint.hpp"
#include "pc_modern_screen.hpp"
#include "pc_modern_shaders.hpp"
#include "pc_style.hpp"

namespace Tyra {
namespace Platform {
namespace Modern {
namespace {

using namespace Pc::Vk;

constexpr VkFormat kHdr = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr VkFormat kDepth = VK_FORMAT_D32_SFLOAT;
constexpr VkFormat kPicture = VK_FORMAT_R8G8B8A8_UNORM;
constexpr uint32_t kShadowSize = 2048;
constexpr int kCascades = 3;
constexpr int kBloomMips = 6;
constexpr int kMirrorPictures = 3;  // as in modern_common.glsl, like the binding of the first
constexpr uint32_t kFirstMirror = 7;  // in the scene's set

void check(VkResult r, const char* what) {
  if (r == VK_SUCCESS) return;
  std::fprintf(stderr, "PC (modern): %s (%d)\n", what, r);
  std::fflush(nullptr);
  std::_Exit(1);
}

// ----------------------------------------------------------------- maths

struct M4 {
  float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};
M4 mul(const M4& a, const M4& b) {
  M4 r;
  for (int c = 0; c < 4; c++)
    for (int i = 0; i < 4; i++) {
      float t = 0;
      for (int k = 0; k < 4; k++) t += a.m[k * 4 + i] * b.m[c * 4 + k];
      r.m[c * 4 + i] = t;
    }
  return r;
}
struct V3 {
  float x, y, z;
};
V3 sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(V3 a, V3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
V3 unit(V3 a) {
  const float l = std::sqrt(std::max(dot(a, a), 1e-12F));
  return {a.x / l, a.y / l, a.z / l};
}
M4 lookAt(V3 eye, V3 at, V3 up) {
  const V3 f = unit(sub(at, eye)), s = unit(cross(f, up)), u = cross(s, f);
  M4 r;
  const float v[16] = {s.x, u.x, -f.x, 0, s.y, u.y, -f.y, 0,
                       s.z, u.z, -f.z, 0, -dot(s, eye), -dot(u, eye), dot(f, eye), 1};
  std::memcpy(r.m, v, 64);
  return r;
}
M4 inverse(const M4& a) {  // Gauss-Jordan
  double w[4][8];
  for (int r = 0; r < 4; r++)
    for (int c = 0; c < 4; c++) {
      w[r][c] = a.m[c * 4 + r];
      w[r][c + 4] = r == c;
    }
  for (int i = 0; i < 4; i++) {
    int p = i;
    for (int r = i + 1; r < 4; r++)
      if (std::fabs(w[r][i]) > std::fabs(w[p][i])) p = r;
    std::swap(w[i], w[p]);
    const double d = w[i][i];
    for (double& x : w[i]) x /= d;
    for (int r = 0; r < 4; r++) {
      if (r == i) continue;
      const double k = w[r][i];
      for (int c = 0; c < 8; c++) w[r][c] -= k * w[i][c];
    }
  }
  M4 o;
  for (int r = 0; r < 4; r++)
    for (int c = 0; c < 4; c++) o.m[c * 4 + r] = static_cast<float>(w[r][c + 4]);
  return o;
}

// ------------------------------------------------------------- resources

struct Img {
  VkImage image = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
};
struct Buf {
  VkBuffer buffer = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  void* map = nullptr;
};
// A piece of one of the big blocks the meshes live in. Graphics cards allow
// only a few thousand separate allocations, and each one is slow.
struct Span {
  int block = -1;
  VkDeviceSize at = 0, size = 0;
};
struct Mesh {
  Span v, i;
  uint32_t count = 0;
  V3 centre{0, 0, 0};  // a ball round the mesh, for leaving out what is unseen
  float radius = 0;
  V3 half{0, 0, 0};    // and a box, which fits closer
  bool flat = false;   // all of it faces one way, so it can be a mirror
  V3 facing{0, 1, 0};
  std::vector<std::pair<V3, V3>> parts;  // of a level sheet, such as water: boxes round pieces of it, middle and half
  int balls = -1;      // for a body with joints: see Balls
};
// What hangs on each joint, as balls: where they are in a pose, the body is.
struct Ball {
  int joint;
  V3 centre;
  float radius;
};
using Balls = std::vector<Ball>;
struct Tex {
  Img img;
  VkDescriptorSet paint = VK_NULL_HANDLE;  // drawn with nothing but itself
  Span where;  // in picBlocks: a card allows only some thousand pieces of memory
  bool holes = true;  // may have see-through dots: src/pc_modern_holes.hpp
};
// The instances each view can see are picked again every frame and packed into
// one buffer per frame slot.
struct Stream {
  Buf buf;
  size_t room = 0;
};

struct SceneBlock {
  M4 viewProj, invViewProj, shadow[3];
  float eye[4], sunDir[4], sunColor[4], skyTop[4], skyHorizon[4], cascade[4],
      player[4], world[4], cloud[4], disc[4], lampAt[4],
      dark[16][4], darkHow[16], darkMore[4], cel[4], season[4],
      roof[8][4], roofMore[8][4], clip[4], mirrorSize[3][4], mirrorMore[4],
      moon[2][4], moonColor[2][4], moonLight[4], night[4], wind[4], sea[4], seaMore[4], around[4], paint[4], waterAt[4],
      hulls[4], hull[32][4];  // eight to a boat: M::Hull
  float other[4], veins[4], odd[4], ring[4], deep[4], glow[4], charge[4], leaves[3][4], mid[4], sand[4];  // Scene::other
  float natural[4], airy[4], storm[4], gap[4], flash[4], under[4];
};
struct Push {
  int skin, cascade, material;
  float wind;
  float look[4];  // roughness, metal, sheen, light through
  float more[4];  // bumps, brush, moss, glowing
  float tint[4];  // w: 1 = has a normal picture
  float air[4] = {};  // hair: Draw::air and airWaves
};
struct Went {  // modern_ways.vert
  int skin, was;
  float shift[2], rows[12];
  M4 view;
};
struct Paint {
  Surface s;
  VkDescriptorSet set = VK_NULL_HANDLE;
};

std::vector<Mesh> meshes;
std::vector<int> freeMeshes, freeGroups;
std::vector<Balls> bodies;
std::vector<int> freeBodies;
std::vector<Mesh> stands;  // for each draw of this picture, its mesh in its pose
std::vector<Tex> texs;
std::vector<Paint> paints;
std::vector<int> freeTexs, freePaints;
std::vector<VkDescriptorSet> freeSets;  // of paintLayout, for the next paintSet()
int blackTex = -1;
// Copies of a mesh, and a ball round all of them, so a wood behind you costs
// one question and not one a tree.
struct Group {
  std::vector<Instance> list;
  V3 centre{0, 0, 0};
  float radius = -1, biggest = 1;  // radius < 0: ask each one
  V3 half{0, 0, 0};
};
std::vector<Group> groups;
Stream streams[kFrameSlots];
size_t streamUsed = 0;
std::vector<Draw> draws;
struct Hider {
  std::vector<float> points;
  std::vector<uint32_t> triangles;
  float centre[3] = {}, radius = 0;
};
std::vector<Hider> hiders;
std::vector<int> freeHiders;
std::vector<std::pair<int, int>> hiding;  // this frame's, and where they stand
HidePicture hidden;
std::vector<float> joints;
Img groundImg;
float groundSize = 512.0F, groundShift = 0.0F;
int groundTexels = 1;
uint64_t pictureNo = 0;

bool ready = false;
bool sceneSetsReady = false;
VkDescriptorPool pool;
Img hashes, patches;  // see makeHashes() and makePatches()
VkDescriptorSetLayout sceneLayout, texLayout, paintLayout;
VkPipelineLayout layout, toneLayout;
VkSampler texSampler, shadowSampler, groundSampler, rollSampler, toneSampler, pointSampler;
VkDescriptorSet sceneSet[kFrameSlots], toneSet;
Buf sceneBuf[kFrameSlots];
// As long as this picture needs: joints, lamps, and which lamp reaches where.
struct Growing {
  Buf buf;
  VkDeviceSize room = 0;
};
Growing jointBuf[kFrameSlots], lampBuf[kFrameSlots], lampMap[kFrameSlots], rippleBuf[kFrameSlots];
Img shadowMap;
constexpr uint32_t kAroundAt = 13;     // and what lies round the player
constexpr uint32_t kLampShadeAt = 12;  // where shaders find the shadows of lamps
VkImageView shadowLayer[kCascades];
// The sun's shadows where a doorway leads to, near and far: the others lie
// round the player. Made with the first doorway one sees.
constexpr int kDoorShades = 2;
Img doorShade;
VkImageView doorShadeLayer[kDoorShades];
// At a quarter of the size: light from lit things nearby, the glow round
// bright ones, and what the air catches on the way.
Img bounced, glowed, airy, drifting;
VkDescriptorSet driftSet;  // what drifts over the sky: modern_sky.frag
VkDescriptorSetLayout finishLayout;
VkPipelineLayout wayLayout, airLayout;
// What the last passes want to know, and the smallest copy of the last picture,
// from which the processor sees how bright it was.
struct FinishBlock {
  M4 before;
  float how[4], more[4], lens[4], hot[8][4];
};
Buf finishBuf[kFrameSlots], tinyBuf[kFrameSlots];
VkDescriptorSet finishSet[kFrameSlots];
int tinyW[kFrameSlots] = {}, tinyH[kFrameSlots] = {}, tinyRoom[kFrameSlots] = {};
Img msColor, msDepth, flatDepth, corner, soft, hdr;  // hdr: the resolved picture, with mips for glow
Img small, big;  // tone-mapped at the drawn size, then scaled up (FSR 1)
Img kept[2];     // or put together over time: the last one and this one
VkDescriptorSet keptSet[2], pastSet[2];  // to sharpen it; it and the depth
int keptNow = 0;
bool keptThere = false;  // the last picture left one
M4 lastStraight{};       // what the last picture saw
// Bodies that move by themselves: where each spot of them was before.
Img ways;
struct Mover {
  size_t draw;
  int mesh;
  size_t at;  // in this picture's stream
};
std::vector<Mover> movers;
struct {
  float wind[2], blown[2], time;
} airNow;  // of the picture being made, for hair nobody gave a wind of its own
struct Stood {
  int skin;
  Instance at;
};
std::map<std::pair<int, int>, Stood> stood;  // by mesh, and the how manieth of it
std::vector<float> stoodJoints;
VkDescriptorSet smallSet, bigSet;
// For the shade in corners: its sources, and what the last pass reads.
VkDescriptorSetLayout pairLayout;
VkDescriptorSet depthSet, fewerSet, cornerSet, pairSet;
Img fewer;  // the depth of one dot in sixteen: modern_fewer.frag
VkPipeline pFewer, pCorner, pSoften;
VkQueryPool clock_;
// The start, then the end of each of Stats::steps.
constexpr uint32_t kMarks = Stats::kSteps + 3;  // the sky's work is in two places, and so is that of things
bool clockUsed[kFrameSlots] = {};
float clockStep = 0;  // nanoseconds a tick, 0 = the card has no clock
Stats counted, shown;
Pace pace;
Stream screenBuf[kFrameSlots];
std::map<int, VkDescriptorSet> screenSets;  // by texture
std::vector<VkDescriptorSet> pictureSets[kFrameSlots];  // for pictures on the screen, in the order they come
VkImageView hdrTop;
// What mirrors and water show: one eye's constants and one picture for each.
Img mirrorPic[kMirrorPictures], mirrorDepth;
VkImageView mirrorTop[kMirrorPictures];
int mirrorW = 0, mirrorH = 0, mirrorMips = 1, mirrorPics = 0;
// The last of these is for a side of what lies round the player.
Buf mirrorBuf[kFrameSlots][kMirrorPictures + 1];
VkDescriptorSet mirrorSet[kFrameSlots][kMirrorPictures + 1];
Img aroundPic, aroundDepth, aroundCube, noCube;  // one side while it is drawn, and all six
VkImageView aroundTop;
int aroundSide = 0, aroundMips = 1;
constexpr int kMaterials = static_cast<int>(Material::Fur) + 1;
constexpr int kFurSeen = kMaterials;  // in pMesh: hair once pFurFirst has left its depth
VkPipeline pMesh[kMaterials + 1], pMeshSeen[kMaterials];  // one for each material
VkPipeline pDrift, pSkyFrom;  // clouds apart, and the sky that takes them from there
VkPipeline pGrassSeen, pSkySeen;  // the scene's, for a mirror's picture
VkPipeline pFurFirst;
bool hairTwice() {
  static const bool once = std::getenv("TYRA_PC_HAIR_ONCE") != nullptr;  // to compare
  return !once;
}
VkPipeline pFirst, pFirstHoled, pFirstSeen;  // the depth alone, see Scene::depthFirst
VkPipeline pDoor;  // a doorway in the scene
int width = 0, height = 0, hdrMips = 1;
VkPipeline pBounce, pGlow, pAir, pSteady, pWays, pShadow, pGrass, pSky, pTone, pToneSmall, pUpscale,
    pSharpen, pScreen;
int whiteTex = -1;
VkDescriptorSet landPaint;
VkDescriptorSet paintSet(const Surface& p);
int msaa = 4;
bool edgesTold = false;  // TYRA_PC_MSAA says it, and Scene::edges doesn't count
VkSampleCountFlags samplesThere = VK_SAMPLE_COUNT_1_BIT;
bool standardCorners = false;  // the samples of a dot lie where Vulkan says they usually do

Img makeImg(uint32_t w, uint32_t h, uint32_t mips, uint32_t layers,
            VkSampleCountFlagBits samples, VkFormat format,
            VkImageUsageFlags usage, VkImageAspectFlags aspect, bool cube = false) {
  Img im;
  VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  if (cube) ii.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
  ii.imageType = VK_IMAGE_TYPE_2D;
  ii.format = format;
  ii.extent = {w, h, 1};
  ii.mipLevels = mips;
  ii.arrayLayers = layers;
  ii.samples = samples;
  ii.usage = usage;
  check(vkCreateImage(device(), &ii, nullptr, &im.image), "image");
  VkMemoryRequirements req;
  vkGetImageMemoryRequirements(device(), im.image, &req);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = req.size;
  ai.memoryTypeIndex =
      memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  check(vkAllocateMemory(device(), &ai, nullptr, &im.memory), "image memory");
  vkBindImageMemory(device(), im.image, im.memory, 0);
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = im.image;
  vi.viewType =
      cube ? VK_IMAGE_VIEW_TYPE_CUBE : layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
  vi.format = format;
  vi.subresourceRange = {aspect, 0, mips, 0, layers};
  check(vkCreateImageView(device(), &vi, nullptr, &im.view), "image view");
  return im;
}
void drop(Img& im) {
  if (im.view) vkDestroyImageView(device(), im.view, nullptr);
  if (im.image) vkDestroyImage(device(), im.image, nullptr);
  if (im.memory) vkFreeMemory(device(), im.memory, nullptr);
  im = Img{};
}

// One view for each layer of a shadow map, to draw into.
void shadowLayers(const Img& map, VkImageView* to, int many) {
  for (int i = 0; i < many; i++) {
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = map.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = kDepth;
    vi.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, static_cast<uint32_t>(i), 1};
    check(vkCreateImageView(device(), &vi, nullptr, &to[i]), "view");
  }
}

void barrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
             VkImageLayout from, VkImageLayout to, uint32_t mip = 0,
             uint32_t mips = VK_REMAINING_MIP_LEVELS) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
  b.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
  b.oldLayout = from;
  b.newLayout = to;
  b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = image;
  b.subresourceRange = {aspect, mip, mips, 0, VK_REMAINING_ARRAY_LAYERS};
  VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  d.imageMemoryBarrierCount = 1;
  d.pImageMemoryBarriers = &b;
  vkCmdPipelineBarrier2(cmd, &d);
}

Buf hostBuf(VkDeviceSize size, VkBufferUsageFlags usage) {
  Buf b;
  makeHostBuffer(size, usage, &b.buffer, &b.memory, &b.map);
  return b;
}

// --- meshes on the card
// Blocks of the card's own memory, handed out in pieces; and the way there:
// new data waits in ordinary memory until render() records the copies, so
// nothing stops for it. Pieces let go of are used again only after every
// picture that may still show them is finished.
constexpr VkDeviceSize kBlock = 32u << 20;
struct Block {
  VkBuffer buffer = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  std::map<VkDeviceSize, VkDeviceSize> room;  // where -> how much
};
struct Waiting {
  Buf buf;
  VkDeviceSize used = 0, size = 0;
  uint64_t until = 0;  // the last picture that reads it
};
struct Copy {
  VkBuffer from, to;
  VkBufferCopy what;
};
struct GroundCopy {
  VkBuffer from;
  VkBufferImageCopy what;
};
std::vector<Block> blocks;
std::vector<Waiting> waiting;
std::vector<Copy> copies;
std::vector<GroundCopy> groundCopies;
std::vector<std::pair<uint64_t, Span>> leaving;
VkDeviceSize onTheWay = 0;

// Pictures live in shared blocks as well, and travel the same way.
constexpr VkDeviceSize kPicStep = 64u << 10, kPicBlock = 64u << 20;
struct PicBlock {
  VkDeviceMemory memory = VK_NULL_HANDLE;
  uint32_t type = 0;
  std::map<VkDeviceSize, VkDeviceSize> room;
};
struct PicCopy {
  VkBuffer from;
  VkDeviceSize at;
  VkImage to;
  int w, h, mips;
  int block = 0;  // bytes of 4 x 4 dots, if packed: then every mip is there
};
struct Going {  // let go of, but a picture on its way may still show it
  uint64_t until;
  Tex tex;
  VkDescriptorSet set = VK_NULL_HANDLE;
};
std::vector<PicBlock> picBlocks;
std::vector<PicCopy> picCopies;
std::vector<Going> going;

Span takeSpan(VkDeviceSize size) {
  size = (std::max<VkDeviceSize>(size, 4) + 63) / 64 * 64;
  for (size_t b = 0; b < blocks.size(); b++)
    for (auto it = blocks[b].room.begin(); it != blocks[b].room.end(); ++it) {
      if (it->second < size) continue;
      const Span s{static_cast<int>(b), it->first, size};
      const VkDeviceSize left = it->second - size;
      blocks[b].room.erase(it);
      if (left) blocks[b].room[s.at + size] = left;
      return s;
    }
  Block n;
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size = std::max(kBlock, size);
  bi.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
             VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  check(vkCreateBuffer(device(), &bi, nullptr, &n.buffer), "buffer");
  VkMemoryRequirements req;
  vkGetBufferMemoryRequirements(device(), n.buffer, &req);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = req.size;
  ai.memoryTypeIndex =
      memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  check(vkAllocateMemory(device(), &ai, nullptr, &n.memory), "buffer memory");
  vkBindBufferMemory(device(), n.buffer, n.memory, 0);
  n.room[0] = bi.size;
  blocks.push_back(std::move(n));
  return takeSpan(size);
}

void giveBack(std::map<VkDeviceSize, VkDeviceSize>& room, const Span& s) {
  auto it = room.emplace(s.at, s.size).first;
  if (const auto next = std::next(it); next != room.end() && it->first + it->second == next->first)
    it->second += next->second, room.erase(next);
  if (it != room.begin())
    if (const auto before = std::prev(it); before->first + before->second == it->first)
      before->second += it->second, room.erase(it);
}

void giveBack(const Span& s) { giveBack(blocks[static_cast<size_t>(s.block)].room, s); }

void leave(const Span& s) {
  if (s.block >= 0) leaving.push_back({pictureNo + kFrameSlots, s});
}

// Room in ordinary memory for data on its way to the card.
Crew& crew();
std::pair<VkBuffer, VkDeviceSize> onWay(const void* data, VkDeviceSize size) {
  Waiting* w = nullptr;
  for (Waiting& q : waiting)
    if (q.size - q.used >= size && (q.until == pictureNo || q.used == 0)) w = &q;
  if (!w) {
    waiting.push_back({});
    w = &waiting.back();
    w->size = std::max<VkDeviceSize>(size, 4u << 20);
    w->buf = hostBuf(w->size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
  }
  const VkDeviceSize at = w->used;
  char* const to = static_cast<char*>(w->buf.map) + at;
  // A big picture is 64 MB: too long for one alone while somebody plays.
  constexpr size_t kPart = 1u << 20;
  if (size < 8 * kPart) std::memcpy(to, data, size);
  else crew().work((size + kPart - 1) / kPart, 1, [&](size_t k) { std::memcpy(to + k * kPart, static_cast<const char*>(data) + k * kPart, std::min<size_t>(kPart, size - k * kPart)); });
  w->used = (at + size + 15) / 16 * 16;
  w->used = std::min(w->used, w->size);
  w->until = pictureNo;
  onTheWay += size;
  return {w->buf.buffer, at};
}

void blitMips(VkCommandBuffer cmd, VkImage image, int w, int h, int mips);
void blitMips(VkCommandBuffer cmd, VkImage image, int x0, int y0, int x1, int y1, int mips);
VkDeviceSize packedBytes(int w, int h, int block) {
  return static_cast<VkDeviceSize>((w + 3) / 4) * static_cast<VkDeviceSize>((h + 3) / 4) * static_cast<VkDeviceSize>(block);
}

void sendAll(VkCommandBuffer cmd) {
  for (const PicCopy& p : picCopies) {
    barrier(cmd, p.to, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    if (p.block) {
      std::vector<VkBufferImageCopy> all;
      VkDeviceSize at = p.at;
      for (int m = 0; m < p.mips; m++) {
        const int w = std::max(p.w >> m, 1), h = std::max(p.h >> m, 1);
        VkBufferImageCopy c{};
        c.bufferOffset = at;
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, static_cast<uint32_t>(m), 0, 1};
        c.imageExtent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
        all.push_back(c);
        at += packedBytes(w, h, p.block);
      }
      vkCmdCopyBufferToImage(cmd, p.from, p.to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(all.size()), all.data());
      barrier(cmd, p.to, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      continue;
    }
    VkBufferImageCopy c{};
    c.bufferOffset = p.at;
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {static_cast<uint32_t>(p.w), static_cast<uint32_t>(p.h), 1};
    vkCmdCopyBufferToImage(cmd, p.from, p.to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    blitMips(cmd, p.to, p.w, p.h, p.mips);
  }
  picCopies.clear();
  if (!groundCopies.empty()) {
    barrier(cmd, groundImg.image, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    for (const GroundCopy& g : groundCopies)
      vkCmdCopyBufferToImage(cmd, g.from, groundImg.image,
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &g.what);
    barrier(cmd, groundImg.image, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    groundCopies.clear();
  }
  onTheWay = 0;
  if (copies.empty()) return;
  for (const Copy& c : copies) vkCmdCopyBuffer(cmd, c.from, c.to, 1, &c.what);
  copies.clear();
  VkMemoryBarrier2 m{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
  m.srcStageMask = m.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  m.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
  m.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT;
  VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
  d.memoryBarrierCount = 1;
  d.pMemoryBarriers = &m;
  vkCmdPipelineBarrier2(cmd, &d);
}

// While a world is being loaded nobody is looking yet: send it in parts, so
// the waiting room stays small.
void sendNow() {
  runNow([](VkCommandBuffer cmd) { sendAll(cmd); });
  for (Waiting& w : waiting)
    if (w.until == pictureNo) w.used = 0;
}
void sendIfMuch() {
  if (onTheWay >= (48u << 20)) sendNow();
}

void nextPicture() {
  pictureNo++;
  for (size_t k = 0; k < waiting.size();) {
    Waiting& w = waiting[k];
    if (w.used && w.until + kFrameSlots < pictureNo) w.used = 0;
    // Keep a few for the cells to come, not the crowd of the first load.
    if (!w.used && waiting.size() > 4) {
      vkDestroyBuffer(device(), w.buf.buffer, nullptr);
      vkFreeMemory(device(), w.buf.memory, nullptr);
      waiting.erase(waiting.begin() + static_cast<long>(k));
    } else {
      k++;
    }
  }
  std::erase_if(leaving, [](const auto& l) {
    if (l.first >= pictureNo) return false;
    giveBack(l.second);
    return true;
  });
  std::erase_if(going, [](Going& g) {
    if (g.until >= pictureNo) return false;
    if (g.set) freeSets.push_back(g.set);
    if (g.tex.paint) freeSets.push_back(g.tex.paint);
    if (g.tex.img.view) vkDestroyImageView(device(), g.tex.img.view, nullptr);
    if (g.tex.img.image) vkDestroyImage(device(), g.tex.img.image, nullptr);
    if (g.tex.where.block >= 0) {
      PicBlock& b = picBlocks[static_cast<size_t>(g.tex.where.block)];
      giveBack(b.room, g.tex.where);
      // Empty: the memory goes back, except for two spare ones. Asking the
      // card for a block takes long enough to be seen.
      const auto empty = [](const PicBlock& q) { return q.memory && q.room.size() == 1 && q.room.begin()->second >= kPicBlock; };
      if (empty(b) && std::count_if(picBlocks.begin(), picBlocks.end(), empty) > 2) {
        vkFreeMemory(device(), b.memory, nullptr);
        b = PicBlock{};
      }
    }
    return true;
  });
}

// Room for a picture that needs this much.
Span picSpan(const VkMemoryRequirements& req) {
  const uint32_t type = memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  const VkDeviceSize step = std::max(kPicStep, req.alignment), size = (req.size + step - 1) / step * step;
  for (size_t b = 0; b < picBlocks.size(); b++) {
    if (!picBlocks[b].memory || picBlocks[b].type != type) continue;
    auto& room = picBlocks[b].room;
    for (auto it = room.begin(); it != room.end(); ++it) {
      const VkDeviceSize from = it->first, at = (from + step - 1) / step * step, end = from + it->second;
      if (at + size > end) continue;
      room.erase(it);
      if (at > from) room[from] = at - from;
      if (at + size < end) room[at + size] = end - at - size;
      return {static_cast<int>(b), at, size};
    }
  }
  PicBlock n;
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = std::max(kPicBlock, size);
  ai.memoryTypeIndex = n.type = type;
  check(vkAllocateMemory(device(), &ai, nullptr, &n.memory), "picture memory");
  if (ai.allocationSize > size) n.room[size] = ai.allocationSize - size;
  size_t b = 0;
  while (b < picBlocks.size() && picBlocks[b].memory) b++;
  if (b == picBlocks.size()) picBlocks.push_back({});
  picBlocks[b] = std::move(n);
  return {static_cast<int>(b), 0, size};
}

Span toCard(const void* data, VkDeviceSize size) {
  const Span s = takeSpan(size);
  if (!size) return s;
  const auto [from, at] = onWay(data, size);
  copies.push_back({from, blocks[static_cast<size_t>(s.block)].buffer, {at, s.at, size}});
  sendIfMuch();
  return s;
}

void blitMips(VkCommandBuffer cmd, VkImage image, int w, int h, int mips) { blitMips(cmd, image, 0, 0, w, h, mips); }
// The same for a part of it, from a corner that is whole at every size.
void blitMips(VkCommandBuffer cmd, VkImage image, int x0, int y0, int x1, int y1, int mips) {
  // Every level is in TRANSFER_DST, level 0 filled; leaves all SHADER_READ.
  for (int i = 1; i < mips; i++) {
    barrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, i - 1, 1);
    VkImageBlit b{};
    b.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, static_cast<uint32_t>(i - 1), 0, 1};
    b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, static_cast<uint32_t>(i), 0, 1};
    b.srcOffsets[0] = {x0 >> (i - 1), y0 >> (i - 1), 0}, b.dstOffsets[0] = {x0 >> i, y0 >> i, 0};
    b.srcOffsets[1] = {std::max(x1 >> (i - 1), 1), std::max(y1 >> (i - 1), 1), 1};
    b.dstOffsets[1] = {std::max(x1 >> i, 1), std::max(y1 >> i, 1), 1};
    vkCmdBlitImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, VK_FILTER_LINEAR);
    barrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, i - 1, 1);
  }
  barrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT,
          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, mips - 1, 1);
}

Img uploadImage(int w, int h, int mips, VkFormat format, const void* data,
                VkDeviceSize size) {
  Img im = makeImg(w, h, mips, 1, VK_SAMPLE_COUNT_1_BIT, format,
                   VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                       VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                   VK_IMAGE_ASPECT_COLOR_BIT);
  Buf up = hostBuf(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
  std::memcpy(up.map, data, size);
  runNow([&](VkCommandBuffer cmd) {
    barrier(cmd, im.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
    vkCmdCopyBufferToImage(cmd, up.buffer, im.image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    blitMips(cmd, im.image, w, h, mips);
  });
  vkDestroyBuffer(device(), up.buffer, nullptr);
  vkFreeMemory(device(), up.memory, nullptr);
  return im;
}

// hash() in modern_common.glsl for whole places from -128 to 127, repeating.
Img makeHashes() {
  constexpr int kSide = 256;
  std::vector<float> at(kSide * kSide);
  for (int k = 0; k < kSide * kSide; k++) at[static_cast<size_t>(k)] = hashAt(k % kSide, k / kSide);
  return uploadImage(kSide, kSide, 1, VK_FORMAT_R32_SFLOAT, at.data(), at.size() * sizeof(float));
}

// fbm() in modern_common.glsl made up beforehand: kPatchCells of its cells a
// side, repeating. Each finer layer is turned and scaled so that whole cells
// stay whole and the picture's edges meet.
constexpr int kPatchSide = 2048;
std::vector<unsigned char> paintPatches() {
  constexpr int kSide = kPatchSide, kPatchCells = 64;
  static const int turn[4][2] = {{1, 0}, {2, 1}, {4, 2}, {8, 4}};
  std::vector<float> hash(kPatchCells * kPatchCells * 4);
  uint32_t roll = 0x9E3779B9;
  for (float& h : hash) roll ^= roll << 13, roll ^= roll >> 17, roll ^= roll << 5, h = static_cast<float>(roll >> 8) / 16777216.0F;
  std::vector<unsigned char> at(kSide * kSide);
  const auto rows = [&](int from, int to) {
    for (int y = from; y < to; y++)
      for (int x = 0; x < kSide; x++) {
        const float u = (static_cast<float>(x) + 0.5F) * kPatchCells / kSide, v = (static_cast<float>(y) + 0.5F) * kPatchCells / kSide;
        float sum = 0, part = 0.5F;
        for (int k = 0; k < 4; k++, part *= 0.5F) {
          const float a = static_cast<float>(turn[k][0]) * u + static_cast<float>(turn[k][1]) * v + 0.37F * static_cast<float>(k);
          const float b = static_cast<float>(turn[k][0]) * v - static_cast<float>(turn[k][1]) * u + 0.61F * static_cast<float>(k);
          const int i = static_cast<int>(std::floor(a)), j = static_cast<int>(std::floor(b));
          float f = a - static_cast<float>(i), g = b - static_cast<float>(j);
          f = f * f * (3 - 2 * f), g = g * g * (3 - 2 * g);
          const auto h = [&](int p, int q) { return hash[static_cast<size_t>(((q & (kPatchCells - 1)) * kPatchCells + (p & (kPatchCells - 1))) * 4 + k)]; };
          sum += part * ((h(i, j) * (1 - f) + h(i + 1, j) * f) * (1 - g) + (h(i, j + 1) * (1 - f) + h(i + 1, j + 1) * f) * g);
        }
        at[static_cast<size_t>(y * kSide + x)] = static_cast<unsigned char>(sum * 255 + 0.5F);
      }
  };
  std::vector<std::thread> hands;
  for (int k = 0; k < 4; k++) hands.emplace_back(rows, kSide / 4 * k, kSide / 4 * (k + 1));
  for (std::thread& t : hands) t.join();
  return at;
}

VkDescriptorPool makePool() {
  const VkDescriptorPoolSize sizes[3] = {
      {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16384},
      {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 32},
      {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 64}};
  VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pi.maxSets = 4096;
  pi.poolSizeCount = 3;
  pi.pPoolSizes = sizes;
  VkDescriptorPool p;
  check(vkCreateDescriptorPool(device(), &pi, nullptr, &p), "pool");
  return p;
}
VkDescriptorSet newSet(VkDescriptorSetLayout l) {
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool = pool;
  ai.descriptorSetCount = 1;
  ai.pSetLayouts = &l;
  VkDescriptorSet s;
  if (vkAllocateDescriptorSets(device(), &ai, &s) == VK_SUCCESS) return s;
  // Full: go on in a new one. The old one lives as long as its sets do.
  pool = makePool();
  ai.descriptorPool = pool;
  check(vkAllocateDescriptorSets(device(), &ai, &s), "descriptor set");
  return s;
}
void bindImage(VkDescriptorSet set, uint32_t binding, VkSampler sampler,
               VkImageView view, VkImageLayout l) {
  const VkDescriptorImageInfo ii{sampler, view, l};
  VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  w.dstSet = set;
  w.dstBinding = binding;
  w.descriptorCount = 1;
  w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  w.pImageInfo = &ii;
  vkUpdateDescriptorSets(device(), 1, &w, 0, nullptr);
}
void bindBuffer(VkDescriptorSet set, uint32_t binding, VkBuffer b,
                VkDeviceSize size, VkDescriptorType type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER) {
  const VkDescriptorBufferInfo bi{b, 0, size};
  VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  w.dstSet = set;
  w.dstBinding = binding;
  w.descriptorCount = 1;
  w.descriptorType = type;
  w.pBufferInfo = &bi;
  vkUpdateDescriptorSets(device(), 1, &w, 0, nullptr);
}
// Puts `size` bytes where binding `at` of this slot's scene reads them. Only
// between pictures: the card is done with the slot's last one.
void give(Growing& g, VkDescriptorSet set, uint32_t at, const void* data, VkDeviceSize size) {
  if (size > g.room || !g.buf.buffer) {
    if (g.buf.buffer) {
      vkDestroyBuffer(device(), g.buf.buffer, nullptr);
      vkFreeMemory(device(), g.buf.memory, nullptr);
    }
    g.room = std::max<VkDeviceSize>(size * 3 / 2, 16384);
    g.buf = hostBuf(g.room, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    bindBuffer(set, at, g.buf.buffer, g.room, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
  }
  if (size) std::memcpy(g.buf.map, data, size);
}

template <size_t N>
VkShaderModule shader(const uint32_t (&code)[N]) {
  VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  mi.codeSize = sizeof(code);
  mi.pCode = code;
  VkShaderModule m;
  check(vkCreateShaderModule(device(), &mi, nullptr, &m), "shader");
  return m;
}

void view(VkCommandBuffer cmd, int w, int h, bool flip);
#include "pc_modern_between.hpp"

struct Recipe {
  VkShaderModule vert, frag;
  bool meshInput = false;
  bool depthWrite = true;
  bool blend = false;
  VkCullModeFlags cull = VK_CULL_MODE_NONE;
  enum { SceneTarget, ShadowTarget, FrameTarget, PictureTarget } into = SceneTarget;
  bool screenInput = false;
  bool mirrored = false;  // for a mirror's picture: no anti-aliasing, and which side is the front is set while drawing
  int material = -1;      // the one it is for
  int left = 0;           // kLeft in modern_common.glsl: what its shader needn't ask for
  bool bright = false;    // a picture of light, not of finished colours
  bool close = false;     // drawn however near the eye is
  bool ways = false;      // where things went, for what is seen of them
  bool unseen = false;    // only the depth is kept
  bool same = false;      // only where just this depth is there already
  VkPipelineLayout layout = VK_NULL_HANDLE;
  int samples = 1;        // of a dot's edges; begin() fills it in
  bool smooth() const { return into == SceneTarget && !mirrored && !ways; }
};

VkPipeline build(const Recipe& r) {
  VkPipelineShaderStageCreateInfo st[2] = {
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
      {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
  st[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
  st[0].module = r.vert;
  st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  st[1].module = r.frag;
  st[0].pName = st[1].pName = "main";
  // kMirrored, kMaterial and kLeft in modern_common.glsl.
  const int32_t values[3] = {r.mirrored, r.material, r.left};
  const VkSpecializationMapEntry entries[3] = {{0, 0, sizeof(int32_t)}, {1, sizeof(int32_t), sizeof(int32_t)}, {2, 2 * sizeof(int32_t), sizeof(int32_t)}};
  const VkSpecializationInfo special{3, entries, sizeof(values), values};
  st[0].pSpecializationInfo = st[1].pSpecializationInfo = &special;
  const VkVertexInputBindingDescription vb[2] = {
      {0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX},
      {1, sizeof(Instance), VK_VERTEX_INPUT_RATE_INSTANCE}};
  const VkVertexInputAttributeDescription va[10] = {
      {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, pos)},
      {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
      {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)},
      {3, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, color)},
      {4, 0, VK_FORMAT_R8G8B8A8_UINT, offsetof(Vertex, joints)},
      {5, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, weights)},
      {6, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
      {7, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 16},
      {8, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 32},
      {9, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 48}};
  VkPipelineVertexInputStateCreateInfo vi{
      VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  if (r.meshInput) {
    vi.vertexBindingDescriptionCount = 2;
    vi.pVertexBindingDescriptions = vb;
    vi.vertexAttributeDescriptionCount = 10;
    vi.pVertexAttributeDescriptions = va;
  }
  const VkVertexInputBindingDescription tb{0, sizeof(ScreenVertex), VK_VERTEX_INPUT_RATE_VERTEX};
  const VkVertexInputAttributeDescription ta[3] = {{0, 0, VK_FORMAT_R32G32_SFLOAT, 0},
                                                   {1, 0, VK_FORMAT_R32G32_SFLOAT, 8},
                                                   {2, 0, VK_FORMAT_R8G8B8A8_UNORM, 16}};
  if (r.screenInput) {
    vi.vertexBindingDescriptionCount = 1, vi.vertexAttributeDescriptionCount = 3;
    vi.pVertexBindingDescriptions = &tb;
    vi.pVertexAttributeDescriptions = ta;
  }
  VkPipelineInputAssemblyStateCreateInfo ia{
      VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo vs{
      VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  vs.viewportCount = vs.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo rs{
      VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  rs.cullMode = r.cull;
  rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
  if (r.close) {
    VkPhysicalDeviceFeatures can;
    vkGetPhysicalDeviceFeatures(physicalDevice(), &can);
    rs.depthClampEnable = can.depthClamp;
  }
  if (r.ways)  // the depth is that of one corner of each dot
    rs.depthBiasEnable = VK_TRUE, rs.depthBiasConstantFactor = 8.0F, rs.depthBiasSlopeFactor = 3.0F;
  rs.lineWidth = 1.0F;
  if (r.into == Recipe::ShadowTarget) {
    rs.depthBiasEnable = VK_TRUE;
    rs.depthBiasConstantFactor = 1.5F;
    rs.depthBiasSlopeFactor = 2.0F;
  }
  VkPipelineMultisampleStateCreateInfo ms{
      VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  ms.rasterizationSamples = static_cast<VkSampleCountFlagBits>(r.samples);
  VkPipelineDepthStencilStateCreateInfo ds{
      VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  ds.depthTestEnable =
      r.into == Recipe::SceneTarget || r.into == Recipe::ShadowTarget;
  ds.depthWriteEnable = r.depthWrite && ds.depthTestEnable;
  ds.depthCompareOp = r.into == Recipe::ShadowTarget
                          ? VK_COMPARE_OP_LESS_OR_EQUAL
                          : r.same ? VK_COMPARE_OP_EQUAL : VK_COMPARE_OP_GREATER_OR_EQUAL;
  VkPipelineColorBlendAttachmentState ba{};
  ba.colorWriteMask = r.unseen ? 0 : 0xF;
  ba.blendEnable = r.blend;
  // The scene's shader hands over colour times alpha, so it can also only add.
  ba.srcColorBlendFactor = r.into == Recipe::SceneTarget ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_SRC_ALPHA;
  ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
  // In the scene, alpha says what gets an outline: nothing seen through deep
  // water or thick smoke.
  ba.srcAlphaBlendFactor = r.into == Recipe::SceneTarget ? VK_BLEND_FACTOR_ZERO : VK_BLEND_FACTOR_ONE;
  ba.dstAlphaBlendFactor = r.into == Recipe::SceneTarget ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA : VK_BLEND_FACTOR_ONE;
  VkPipelineColorBlendStateCreateInfo cb{
      VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  // Smoke and sparks leave a trace there, for modern_steady.frag: their past
  // says nothing about their present.
  if (r.blend && r.material == static_cast<int>(Material::Haze)) ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_CONSTANT_ALPHA, cb.blendConstants[3] = 0.18F;
  cb.attachmentCount = r.into == Recipe::ShadowTarget ? 0 : 1;
  cb.pAttachments = &ba;
  const VkDynamicState dyn[3] = {VK_DYNAMIC_STATE_VIEWPORT,
                                 VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_FRONT_FACE};
  VkPipelineDynamicStateCreateInfo dy{
      VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dy.dynamicStateCount = r.mirrored ? 3 : 2;
  dy.pDynamicStates = dyn;
  const VkFormat frameColor = frameColorFormat();
  VkPipelineRenderingCreateInfo ri{
      VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  ri.colorAttachmentCount = cb.attachmentCount;
  ri.pColorAttachmentFormats =
      r.into == Recipe::FrameTarget     ? &frameColor
      : r.into == Recipe::PictureTarget ? (r.bright ? &kHdr : &kPicture)
                                        : &kHdr;
  ri.depthAttachmentFormat = r.into == Recipe::FrameTarget ? frameDepthFormat()
                             : r.into == Recipe::PictureTarget
                                 ? VK_FORMAT_UNDEFINED
                                 : kDepth;
  if (r.into == Recipe::FrameTarget)
    ri.stencilAttachmentFormat = frameDepthFormat();
  VkGraphicsPipelineCreateInfo gi{
      VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  gi.pNext = &ri;
  gi.stageCount = r.frag ? 2 : 1;
  gi.pStages = st;
  gi.pVertexInputState = &vi;
  gi.pInputAssemblyState = &ia;
  gi.pViewportState = &vs;
  gi.pRasterizationState = &rs;
  gi.pMultisampleState = &ms;
  gi.pDepthStencilState = &ds;
  gi.pColorBlendState = &cb;
  gi.pDynamicState = &dy;
  gi.layout = r.layout;
  VkPipeline p;
  check(vkCreateGraphicsPipelines(device(), shaderCache.cache, 1, &gi, nullptr, &p),
        "pipeline");
  return p;
}

VkSampler makeSampler(VkFilter filter, VkSamplerAddressMode mode, float aniso,
                      bool compare, bool mips) {
  VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  si.magFilter = si.minFilter = filter;
  si.mipmapMode =
      mips ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
  si.addressModeU = si.addressModeV = si.addressModeW = mode;
  si.maxLod = mips ? VK_LOD_CLAMP_NONE : 0.0F;
  si.anisotropyEnable = aniso > 1.0F;
  si.maxAnisotropy = aniso;
  si.compareEnable = compare;
  si.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
  VkSampler s;
  check(vkCreateSampler(device(), &si, nullptr, &s), "sampler");
  return s;
}

constexpr uint32_t kHashAt = kFirstMirror + kMirrorPictures, kPatchesAt = kHashAt + 1, kSceneBindings = kAroundAt + 1;
static_assert(kLampShadeAt == kPatchesAt + 1 && kAroundAt == kLampShadeAt + 1);
// The shaders being built on the other cores, from begin() until settle().
std::vector<std::future<void>> making;
// And what is painted there meanwhile: patches, turf, rock, earth.
std::future<std::vector<unsigned char>> patchDots, landDots[3];
VkSampler rolling, nearest;
void finishBegin();

void settle() {
  if (making.empty()) return;
  for (auto& m : making) m.get();
  making.clear();
  shaderCache.keep();
  finishBegin();
}
// How many samples a dot's edges get when so many are asked for: what this
// card can do, and no more than that.
int samplesFor(int asked) {
  for (int n = 8; n > 1; n /= 2)
    if (n <= asked && samplesThere & static_cast<VkSampleCountFlags>(n)) return n;
  return 1;
}
// The shaders for things ask at every dot whether it rains, what season it is
// and so on, though the answer is the same all over a picture and mostly no.
// So there are shorter ones for when it is no, built on the other cores the
// first time they are wanted; until then the whole ones do.
Recipe recipes[kMaterials + 1];
struct Trimmed {
  VkPipeline used = VK_NULL_HANDLE;
  bool waits = false;  // for its turn to be built
  Recipe recipe{};
  std::future<VkPipeline> next{};
};
// Weather and seasons fade out and never quite arrive at 0: too little to be
// seen is none, or the whole shaders would stay on for it.
float some(float v) { return v < 0.004F ? 0.0F : std::min(v, 1.0F); }
std::map<int, Trimmed> trims;  // by what is left out, material and which eye
int leftNow = 0;               // the scene's part of kLeft
int flatNow[3] = {};           // and how cel shaded things, people and land are
// Everything whose edges are smoothed, and the same again for another number
// of samples: built on the other cores while the game goes on with the old.
struct Smoothed {
  VkPipeline* used;
  Recipe recipe;
  std::future<VkPipeline> next{};
};
std::vector<Smoothed> smoothed;
int nextSamples = 0;  // 0 = nothing is being built
bool trimming();
void begin(bool quietly);
void prepare() {
  if (!ready) begin(false);
  settle();
}
// Lets everybody else go first, from one of the threads that begin() starts.
void stepBack(bool quietly) {
#ifdef __linux__
  if (quietly) setpriority(PRIO_PROCESS, static_cast<id_t>(syscall(SYS_gettid)), 10);  // this thread alone
#else
  (void)quietly;
#endif
}
// quietly: something moves on the screen meanwhile, and goes first.
void begin(bool quietly) {
  if (ready) return;
  ready = true;
  VkPhysicalDeviceProperties props;
  VkPhysicalDeviceFeatures features;
  vkGetPhysicalDeviceProperties(physicalDevice(), &props);
  vkGetPhysicalDeviceFeatures(physicalDevice(), &features);
  samplesThere = props.limits.framebufferColorSampleCounts & props.limits.framebufferDepthSampleCounts;
  if (const char* v = std::getenv("TYRA_PC_MSAA")) msaa = std::atoi(v), edgesTold = true;
  msaa = samplesFor(msaa);
  standardCorners = props.limits.standardSampleLocations;

  pool = makePool();
  VkDescriptorSetLayoutBinding b[kSceneBindings]{};
  for (uint32_t i = 0; i < kSceneBindings; i++) {
    b[i].binding = i;
    b[i].descriptorCount = 1;
    b[i].descriptorType = i == 0  ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                          : i >= 3 && i < kFirstMirror ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
                                   : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    b[i].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
  }
  VkDescriptorSetLayoutCreateInfo li{
      VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  li.bindingCount = kSceneBindings;
  li.pBindings = b;
  check(vkCreateDescriptorSetLayout(device(), &li, nullptr, &sceneLayout), "layout");
  b[1].binding = 0;
  li.bindingCount = 1;
  li.pBindings = &b[1];
  check(vkCreateDescriptorSetLayout(device(), &li, nullptr, &texLayout), "layout");
  VkDescriptorSetLayoutBinding two[2] = {b[1], b[1]};
  two[1].binding = 1;
  li.bindingCount = 2;
  li.pBindings = two;
  check(vkCreateDescriptorSetLayout(device(), &li, nullptr, &pairLayout), "layout");
  // How to finish; bounced light, ways, air, glow.
  VkDescriptorSetLayoutBinding five[5];
  for (uint32_t i = 0; i < 5; i++) five[i] = b[1], five[i].binding = i;
  five[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
  li.bindingCount = 5;
  li.pBindings = five;
  check(vkCreateDescriptorSetLayout(device(), &li, nullptr, &finishLayout), "layout");
  VkDescriptorSetLayoutBinding four[4];
  for (uint32_t i = 0; i < 4; i++) four[i] = b[1], four[i].binding = i;
  li.bindingCount = 4;
  li.pBindings = four;
  check(vkCreateDescriptorSetLayout(device(), &li, nullptr, &paintLayout), "layout");
  const VkDescriptorSetLayout sets[2] = {sceneLayout, paintLayout};
  const VkPushConstantRange pc{
      VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push)};
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl.setLayoutCount = 2;
  pl.pSetLayouts = sets;
  pl.pushConstantRangeCount = 1;
  pl.pPushConstantRanges = &pc;
  check(vkCreatePipelineLayout(device(), &pl, nullptr, &layout), "layout");

  const float aniso =
      features.samplerAnisotropy
          ? std::min(8.0F, props.limits.maxSamplerAnisotropy)
          : 1.0F;
  texSampler = makeSampler(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT,
                           aniso, false, true);
  shadowSampler = makeSampler(
      VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, 1, true, false);
  groundSampler = makeSampler(
      VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, 1, false, false);
  rollSampler = makeSampler(
      VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT, 1, false, false);
  toneSampler = makeSampler(
      VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, 1, false, true);

  pointSampler = makeSampler(
      VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, 1, false, false);
  shadowMap = makeImg(kShadowSize, kShadowSize, 1, kCascades,
                      VK_SAMPLE_COUNT_1_BIT, kDepth,
                      VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                          VK_IMAGE_USAGE_SAMPLED_BIT,
                      VK_IMAGE_ASPECT_DEPTH_BIT);
  shadowLayers(shadowMap, shadowLayer, kCascades);
  hashes = makeHashes();
  const auto aside = [quietly](std::vector<unsigned char> (*paint)()) { return std::async(std::launch::async, [paint, quietly] { return stepBack(quietly), paint(); }); };
  patchDots = aside(paintPatches), landDots[0] = aside(Painted::turf), landDots[1] = aside(Painted::rock), landDots[2] = aside(Painted::earth);
  rolling = makeSampler(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT, 1, false, true);
  nearest = makeSampler(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_REPEAT, 1, false, false);
  for (int i = 0; i < kFrameSlots; i++) {
    sceneBuf[i] = hostBuf(sizeof(SceneBlock), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    sceneSet[i] = newSet(sceneLayout);
    bindBuffer(sceneSet[i], 0, sceneBuf[i].buffer, sizeof(SceneBlock));
    bindImage(sceneSet[i], 1, shadowSampler, shadowMap.view,
              VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    bindImage(sceneSet[i], kHashAt, nearest, hashes.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    give(jointBuf[i], sceneSet[i], 3, nullptr, 0), give(lampBuf[i], sceneSet[i], 4, nullptr, 0), give(lampMap[i], sceneSet[i], 5, nullptr, 0), give(rippleBuf[i], sceneSet[i], 6, nullptr, 0);
  }
  toneSet = newSet(texLayout);
  driftSet = newSet(paintLayout);
  smallSet = newSet(texLayout);
  bigSet = newSet(texLayout);
  depthSet = newSet(texLayout);
  cornerSet = newSet(texLayout);
  fewerSet = newSet(texLayout);
  pairSet = newSet(pairLayout);
  for (int k = 0; k < 2; k++) keptSet[k] = newSet(texLayout), pastSet[k] = newSet(pairLayout);
  for (int i = 0; i < kFrameSlots; i++) {
    finishSet[i] = newSet(finishLayout);
    finishBuf[i] = hostBuf(sizeof(FinishBlock), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    bindBuffer(finishSet[i], 0, finishBuf[i].buffer, sizeof(FinishBlock));
  }
  uint32_t families = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice(), &families, nullptr);
  std::vector<VkQueueFamilyProperties> fp(families);
  vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice(), &families, fp.data());
  if (props.limits.timestampComputeAndGraphics || (families && fp[0].timestampValidBits)) {
    clockStep = props.limits.timestampPeriod;
    VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
    qi.queryCount = kMarks * kFrameSlots;
    check(vkCreateQueryPool(device(), &qi, nullptr, &clock_), "clock");
  }
  makeBetween();

  const VkShaderModule meshV = shader(modern_mesh_vert),
                       meshF = shader(modern_mesh_frag),
                       hairF = shader(modern_hair_frag),
                       shadowF = shader(modern_shadow_frag),
                       grassV = shader(modern_grass_vert),
                       grassF = shader(modern_grass_frag),
                       fullV = shader(modern_full_vert),
                       skyF = shader(modern_sky_frag),
                       toneF = shader(modern_tone_frag);
  Tyra::Platform::Pc::doing("building the shaders: ground, houses, people");
  shaderCache.open(props);
  // On every core at once: this is most of the start.
  const auto make = [&](VkPipeline& to, Recipe r) {
    r.layout = layout;
    if (r.smooth()) r.samples = msaa, smoothed.push_back({&to, r});
    making.push_back(std::async(std::launch::async, [&to, r, quietly] {
      stepBack(quietly);
      to = build(r);
    }));
  };
  Recipe door{meshV, meshF, true};
  door.close = true, door.material = static_cast<int>(Material::Mirror);
  make(pDoor, door);
  const auto seen = [](Recipe r) { return r.mirrored = true, r; };
  for (int i = 0; i < kMaterials; i++) {
    const bool clear = i == static_cast<int>(Material::Water) || i == static_cast<int>(Material::Haze) || sheer(static_cast<Material>(i));
    Recipe r{meshV, i == static_cast<int>(Material::Fur) ? hairF : meshF, true, !clear, clear};
    r.material = i;
    make(pMesh[i], r), make(pMeshSeen[i], seen(r));
    recipes[i] = r, recipes[i].layout = layout;
  }
  // Hair in two goes: which layer is to be seen in each sample, then that one
  // coloured: 1.7 to 3.2 ms less for wolves close by (RX 6800, 4K).
  if (hairTwice()) {
    Recipe coat = recipes[static_cast<int>(Material::Fur)];
    coat.frag = shader(modern_hair_first_frag), coat.unseen = true;
    make(pFurFirst, coat);
    coat.frag = shader(modern_hair_seen_frag), coat.unseen = false, coat.depthWrite = false, coat.same = true;
    make(pMesh[kFurSeen], coat);
    recipes[kFurSeen] = coat;
  }
  Tyra::Platform::Pc::doing("building the shaders: shadows, grass, sky");
  make(pShadow, {meshV, shadowF, true, true, false, VK_CULL_MODE_NONE,
       Recipe::ShadowTarget});
  Recipe first{meshV, VK_NULL_HANDLE, true};
  first.unseen = true;
  make(pFirst, first);
  first.frag = shader(modern_first_frag);
  make(pFirstHoled, first), make(pFirstSeen, seen(first));
  make(pGrass, {grassV, grassF});
  Recipe above{fullV, skyF, false, false};
  above.material = 0;
  make(pSky, above), make(pSkySeen, seen(above));
  above.material = 2, make(pSkyFrom, above);
  above.material = 1, above.into = Recipe::PictureTarget, above.bright = true, make(pDrift, above);
  make(pGrassSeen, seen({grassV, grassF}));
  Tyra::Platform::Pc::doing("building the shaders: colour, sharpening, text");
  // The tone pass reads its image from set 0 of its own little layout.
  VkPipelineLayout keep = layout;
  // Set 1 holds the shade in corners and the depth.
  const VkDescriptorSetLayout toneSets[3] = {texLayout, pairLayout, finishLayout};
  pl.setLayoutCount = 3;
  pl.pSetLayouts = toneSets;
  const VkPushConstantRange small32{
      VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 112};
  pl.pPushConstantRanges = &small32;
  check(vkCreatePipelineLayout(device(), &pl, nullptr, &toneLayout), "layout");
  const VkPushConstantRange moves{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Went)};
  pl.setLayoutCount = 1, pl.pSetLayouts = &sceneLayout, pl.pPushConstantRanges = &moves;
  check(vkCreatePipelineLayout(device(), &pl, nullptr, &wayLayout), "layout");
  const VkDescriptorSetLayout airSets[3] = {texLayout, sceneLayout, texLayout};
  pl.setLayoutCount = 3, pl.pSetLayouts = airSets, pl.pPushConstantRanges = &small32;
  check(vkCreatePipelineLayout(device(), &pl, nullptr, &airLayout), "layout");
  layout = wayLayout;
  Recipe went{shader(modern_ways_vert), shader(modern_ways_frag), true, false};
  went.ways = true;
  make(pWays, went);
  layout = toneLayout;
  make(pTone, {fullV, toneF, false, false, false, VK_CULL_MODE_NONE,
       Recipe::FrameTarget});
  make(pToneSmall, {fullV, toneF, false, false, false, VK_CULL_MODE_NONE,
       Recipe::PictureTarget});
  layout = airLayout;
  make(pCorner, {fullV, shader(modern_corner_frag), false, false, false,
       VK_CULL_MODE_NONE, Recipe::PictureTarget, false, false, -1, true});
  make(pFewer, {fullV, shader(modern_fewer_frag), false, false, false,
       VK_CULL_MODE_NONE, Recipe::PictureTarget, false, false, -1, true});
  make(pAir, {fullV, shader(modern_air_frag), false, false, false,
       VK_CULL_MODE_NONE, Recipe::PictureTarget, false, false, -1, true});
  layout = toneLayout;
  make(pBounce, {fullV, shader(modern_bounce_frag), false, false, false,
       VK_CULL_MODE_NONE, Recipe::PictureTarget, false, false, -1, true});
  make(pGlow, {fullV, shader(modern_glow_frag), false, false, false,
       VK_CULL_MODE_NONE, Recipe::PictureTarget, false, false, -1, true});
  make(pSoften, {fullV, shader(modern_soften_frag), false, false, false,
       VK_CULL_MODE_NONE, Recipe::PictureTarget});
  make(pUpscale, {fullV, shader(modern_upscale_frag), false, false, false,
       VK_CULL_MODE_NONE, Recipe::PictureTarget});
  make(pSteady, {fullV, shader(modern_steady_frag), false, false, false,
       VK_CULL_MODE_NONE, Recipe::PictureTarget, false, false, -1, true});
  layout = betweenPipe;
  make(pBetween, {fullV, shader(modern_between_frag), false, false, false,
       VK_CULL_MODE_NONE, Recipe::PictureTarget});
  layout = toneLayout;
  make(pSharpen, {fullV, shader(modern_sharpen_frag), false, false, false,
       VK_CULL_MODE_NONE, Recipe::FrameTarget});
  make(pScreen, {shader(modern_screen_vert), shader(modern_screen_frag), false,
       false, true, VK_CULL_MODE_NONE, Recipe::FrameTarget, true});
  layout = keep;
}

// Scene::edges. True once everything uses the new number.
bool changeEdges(int asked) {
  if (nextSamples == 0) {
    if (edgesTold || asked <= 0 || trimming()) return false;
    const int to = samplesFor(asked);
    if (to == msaa) return false;
    nextSamples = to;
    for (Smoothed& s : smoothed) {
      s.recipe.samples = to;
      s.next = std::async(std::launch::async, [r = s.recipe] { return stepBack(true), build(r); });
    }
    return false;
  }
  for (const Smoothed& s : smoothed)
    if (s.next.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
  vkDeviceWaitIdle(device());
  for (Smoothed& s : smoothed) vkDestroyPipeline(device(), std::exchange(*s.used, s.next.get()), nullptr);
  msaa = std::exchange(nextSamples, 0);
  shaderCache.keep();
  return true;
}

bool trimming() {
  return std::any_of(trims.begin(), trims.end(), [](const auto& t) { return t.second.waits || t.second.next.valid(); });
}
// Once a picture: those that are done are used from now on.
void trimsDone() {
  // New weather wants many at once. A few at a time leave the game its cores.
  static const int most = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) / 4, 1, 4);
  bool done = false;
  int busy = 0;
  for (auto& [key, t] : trims) {
    if (!t.next.valid()) continue;
    if (t.next.wait_for(std::chrono::seconds(0)) == std::future_status::ready) t.used = t.next.get(), done = true;
    else busy++;
  }
  for (auto& [key, t] : trims)
    if (t.waits && busy < most) t.waits = false, busy++, t.next = std::async(std::launch::async, [r = t.recipe] { return stepBack(true), build(r); });
  if (done && !trimming()) shaderCache.keep();
}
// Whose cel shading it takes: as celNow in modern_mesh.glsl.
int flatness(const Draw& d) {
  const bool built = (d.material == Material::Plain && d.wind == 0) || d.material == Material::Glow || d.material == Material::Mirror;
  return flatNow[d.skin >= 0 ? 1 : built ? 0 : 2];
}
VkPipeline meshPipe(int material, bool seen, int left) {
  const VkPipeline whole = seen ? pMeshSeen[material] : pMesh[material];
  static const bool never = std::getenv("TYRA_PC_WHOLE_SHADERS") != nullptr;
  if (!left || never) return whole;
  const int key = left * 64 + material * 2 + (seen ? 1 : 0);
  const auto known = trims.find(key);
  if (known != trims.end()) return known->second.used ? known->second.used : whole;
  if (nextSamples) return whole;  // everything is being built anew already
  Recipe r = recipes[material];
  r.left = left, r.mirrored = seen;
  r.samples = r.smooth() ? msaa : 1;
  Trimmed& t = trims[key];
  t.recipe = r, t.waits = true;
  if (r.smooth()) smoothed.push_back({&t.used, r});
  return whole;
}

// What needs the card and nothing of it before the first picture.
void finishBegin() {
  const std::vector<unsigned char> dots = patchDots.get();
  patches = uploadImage(kPatchSide, kPatchSide, 12, VK_FORMAT_R8_UNORM, dots.data(), dots.size());
  for (int i = 0; i < kFrameSlots; i++) bindImage(sceneSet[i], kPatchesAt, rolling, patches.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  const unsigned char white[4] = {255, 255, 255, 255};
  whiteTex = makeTexture(1, 1, white);
  noCube = makeImg(1, 1, 1, 6, VK_SAMPLE_COUNT_1_BIT, kHdr, VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT, true);
  runNow([&](VkCommandBuffer cmd) { barrier(cmd, noCube.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); });
  for (int i = 0; i < kFrameSlots; i++)
    for (int k = 0; k <= kMirrorPictures; k++) {
      mirrorBuf[i][k] = hostBuf(sizeof(SceneBlock), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
      mirrorSet[i][k] = newSet(sceneLayout);
      bindBuffer(mirrorSet[i][k], 0, mirrorBuf[i][k].buffer, sizeof(SceneBlock));
      bindImage(mirrorSet[i][k], kHashAt, nearest, hashes.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      bindImage(mirrorSet[i][k], kPatchesAt, rolling, patches.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      bindImage(mirrorSet[i][k], kAroundAt, toneSampler, noCube.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      if (k == 0) bindImage(sceneSet[i], kAroundAt, toneSampler, noCube.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      for (uint32_t q = 0; q < kMirrorPictures; q++) {  // no mirrors in mirrors
        const auto set = k == 0 ? sceneSet[i] : VK_NULL_HANDLE;
        for (VkDescriptorSet s : {mirrorSet[i][k], set})
          if (s) bindImage(s, kFirstMirror + q, toneSampler, texs[static_cast<size_t>(whiteTex)].img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      }
    }
  // What the land is painted with: turf, rock and earth in one set.
  const auto painted = [](int k) { return makeTexture(Painted::kSide, Painted::kSide, landDots[k].get().data()); };
  Surface land;
  land.color = painted(0), land.normal = painted(1), land.rough = painted(2);
  landPaint = paintSet(land);
  const unsigned char black[4] = {0, 0, 0, 255};
  blackTex = makeTexture(1, 1, black);
}

// Clouds have no fine lines: from 720 dots high on, they are drawn on fewer,
// down to half as many each way.
int driftHigh(int h) { return std::max({h / 2, std::min(h, 720), 1}); }

void sizeTargets() {
  int w, h;
  frameSize(&w, &h);
  if (w == width && h == height) return;
  vkDeviceWaitIdle(device());
  drop(msColor);
  drop(msDepth);
  drop(flatDepth);
  drop(corner);
  drop(soft);
  for (Img* im : {&bounced, &glowed, &airy, &fewer, &drifting}) drop(*im);
  if (hdrTop) vkDestroyImageView(device(), hdrTop, nullptr);
  drop(hdr);
  drop(small);
  for (Img& im : kept) drop(im);
  drop(ways);
  dropBetween();
  keptThere = false;
  drop(big);
  width = w;
  height = h;
  const auto samples = static_cast<VkSampleCountFlagBits>(msaa);
  if (msaa > 1)
    msColor = makeImg(w, h, 1, 1, samples, kHdr,
                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                          VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT,
                      VK_IMAGE_ASPECT_COLOR_BIT);
  msDepth = makeImg(w, h, 1, 1, samples, kDepth,
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                    VK_IMAGE_ASPECT_DEPTH_BIT);
  flatDepth = makeImg(w, h, 1, 1, VK_SAMPLE_COUNT_1_BIT, kDepth,
                      VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                      VK_IMAGE_ASPECT_DEPTH_BIT);
  for (Img* im : {&corner, &soft})
    *im = makeImg(static_cast<uint32_t>(std::max(w / 2, 1)), static_cast<uint32_t>(std::max(h / 2, 1)), 1, 1, VK_SAMPLE_COUNT_1_BIT, im == &corner ? kHdr : kPicture,
                  VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                  VK_IMAGE_ASPECT_COLOR_BIT);
  for (Img* im : {&bounced, &glowed, &airy, &fewer})
    *im = makeImg(static_cast<uint32_t>(std::max(w / 4, 1)), static_cast<uint32_t>(std::max(h / 4, 1)), 1, 1, VK_SAMPLE_COUNT_1_BIT, kHdr,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
  const auto kReadDepth = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
  const auto kReadColor = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  bindImage(depthSet, 0, pointSampler, flatDepth.view, kReadDepth);
  bindImage(fewerSet, 0, pointSampler, fewer.view, kReadColor);
  bindImage(cornerSet, 0, pointSampler, corner.view, kReadColor);
  bindImage(pairSet, 0, groundSampler, soft.view, kReadColor);
  for (const VkDescriptorSet s : finishSet) bindImage(s, 1, groundSampler, bounced.view, kReadColor), bindImage(s, 3, pointSampler, airy.view, kReadColor), bindImage(s, 4, groundSampler, glowed.view, kReadColor);
  bindImage(pairSet, 1, pointSampler, flatDepth.view, kReadDepth);
  drifting = makeImg(static_cast<uint32_t>(std::max(w * driftHigh(h) / h, 1)), static_cast<uint32_t>(driftHigh(h)), 1, 1, VK_SAMPLE_COUNT_1_BIT, kHdr, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
  bindImage(driftSet, 0, groundSampler, drifting.view, kReadColor);
  hdrMips = kBloomMips;
  while (hdrMips > 1 && (std::min(w, h) >> (hdrMips - 1)) < 1) hdrMips--;
  hdr = makeImg(w, h, hdrMips, 1, VK_SAMPLE_COUNT_1_BIT, kHdr,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                    VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                VK_IMAGE_ASPECT_COLOR_BIT);
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = hdr.image;
  vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vi.format = kHdr;
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  check(vkCreateImageView(device(), &vi, nullptr, &hdrTop), "view");
  bindImage(toneSet, 0, toneSampler, hdr.view,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  for (Img* im : {&small, &big})
    *im = makeImg(w, h, 1, 1, VK_SAMPLE_COUNT_1_BIT, kPicture,
                  VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                  VK_IMAGE_ASPECT_COLOR_BIT);
  ways = makeImg(w, h, 1, 1, VK_SAMPLE_COUNT_1_BIT, kHdr, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
  for (const VkDescriptorSet s : finishSet) bindImage(s, 2, pointSampler, ways.view, kReadColor);
  for (int k = 0; k < 2; k++) {
    kept[k] = makeImg(w, h, 1, 1, VK_SAMPLE_COUNT_1_BIT, kHdr, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    bindImage(keptSet[k], 0, groundSampler, kept[k].view, kReadColor);
    bindImage(pastSet[k], 0, groundSampler, kept[k].view, kReadColor);
    bindImage(pastSet[k], 1, pointSampler, flatDepth.view, kReadDepth);
  }
  bindImage(smallSet, 0, groundSampler, small.view,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  bindImage(bigSet, 0, groundSampler, big.view,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

// The hours: sun, moon and the colours of the sky, mixed between key times.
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
  // Under clouds the sun hardly gets through, and the whole sky takes one grey.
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

// The part of the world one shadow map covers: a ball round a slice of the
// view, moved in whole texels so its edges do not crawl.
M4 shadowMatrix(V3 eye, V3 forward, V3 sun, float nearAt, float farAt,
                float tanY, float aspect) {
  const float mid = (nearAt + farAt) * 0.5F;
  const float half = (farAt - nearAt) * 0.5F;
  const float ry = farAt * tanY, rx = ry * aspect;
  float radius = std::sqrt(half * half + rx * rx + ry * ry);
  radius = std::ceil(radius);
  V3 centre{eye.x + forward.x * mid, eye.y + forward.y * mid,
            eye.z + forward.z * mid};
  const V3 up{0, 0, 1};
  M4 turn = lookAt({0, 0, 0}, {-sun.x, -sun.y, -sun.z}, up);
  const float texel = 2.0F * radius / kShadowSize;
  float cx = turn.m[0] * centre.x + turn.m[4] * centre.y + turn.m[8] * centre.z;
  float cy = turn.m[1] * centre.x + turn.m[5] * centre.y + turn.m[9] * centre.z;
  const float cz = turn.m[2] * centre.x + turn.m[6] * centre.y + turn.m[10] * centre.z;
  cx = std::floor(cx / texel) * texel;
  cy = std::floor(cy / texel) * texel;
  const float back = radius + 150.0F, front = radius + 60.0F;
  M4 ortho;
  ortho.m[0] = ortho.m[5] = 1.0F / radius;
  ortho.m[12] = -cx / radius;
  ortho.m[13] = -cy / radius;
  // View z rises towards the sun: cz + back -> 0, cz - front -> 1.
  ortho.m[10] = -1.0F / (back + front);
  ortho.m[14] = (cz + back) / (back + front);
  return mul(ortho, turn);
}

// The four side planes of a view (inward normals, unit length) and, for the
// sun, none of the depth limits: casters outside them are still wanted.
struct Sides {
  // The fifth is a mirror's surface; it leaves nothing out of other views.
  float p[5][4] = {{}, {}, {}, {}, {0, 0, 0, 1e9F}};
};
Sides sidesOf(const M4& vp) {
  Sides s;
  for (int k = 0; k < 4; k++) {
    const int row = k / 2;
    const float sign = k % 2 ? -1.0F : 1.0F;
    for (int c = 0; c < 4; c++)
      s.p[k][c] = vp.m[c * 4 + 3] + sign * vp.m[c * 4 + row];
    const float len = std::sqrt(s.p[k][0] * s.p[k][0] + s.p[k][1] * s.p[k][1] +
                                s.p[k][2] * s.p[k][2]);
    for (float& f : s.p[k]) f /= len;
  }
  return s;
}
bool inside(const Sides& s, const Mesh& m, const Instance& at) {
  const float* r = at.rows;
  const V3 c = m.centre;
  const float x = r[0] * c.x + r[1] * c.y + r[2] * c.z + r[3];
  const float y = r[4] * c.x + r[5] * c.y + r[6] * c.z + r[7];
  const float z = r[8] * c.x + r[9] * c.y + r[10] * c.z + r[11];
  float grow = 0;
  for (int k = 0; k < 3; k++)
    grow = std::max(grow, r[k] * r[k] + r[k + 4] * r[k + 4] + r[k + 8] * r[k + 8]);
  const float radius = m.radius * std::sqrt(grow) + 0.9F;  // room for wind
  for (const auto& p : s.p)
    if (p[0] * x + p[1] * y + p[2] * z + p[3] < -radius) return false;
  return true;
}

// One view's choices: what it can see, and how simple far things may be.
struct Eye {
  Sides sides;
  V3 at;
  float detail;
  bool cull;
  float fade;  // the part of a distance over which one level turns into the next
  const HidePicture* hidden = nullptr;  // what is behind this is left out
  VkDescriptorSet set = VK_NULL_HANDLE;  // a mirror's own constants, else the picture's
  bool water = true;  // the water's own picture leaves the water out
  int first = 0;  // Scene::depthFirst
  bool round = false;  // a side of Scene::around
};
bool behind(const HidePicture& h, const Group& g, const Mesh& m) {
  const float room = (std::sqrt(dot(m.centre, m.centre)) + m.radius) * g.biggest + 0.5F;
  const float half[3] = {g.half.x + room, g.half.y + room, g.half.z + room};
  constexpr float still[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
  return h.hides(&g.centre.x, half, still);
}
bool behind(const HidePicture& h, const Instance& at, const Mesh& m, float wind) {
  // Wind bends a thing out of its box; that much is in metres of the world.
  const float* r = at.rows;
  const float size = std::max(std::sqrt(r[0] * r[0] + r[4] * r[4] + r[8] * r[8]), 1e-3F), room = (wind > 0.01F ? 0.5F : 0.02F) / size;
  const float half[3] = {m.half.x + room, m.half.y + room, m.half.z + room};
  return h.hides(&m.centre.x, half, r);
}
// Water in a tub or a pool, see Surface::basin.
bool inTub(int surface) { return surface >= 0 && paints[static_cast<size_t>(surface)].s.basin != Surface::Basin::None; }
}  // namespace
}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
#include "pc_modern_sea.hpp"
#include "pc_modern_mirror.hpp"
namespace Tyra {
namespace Platform {
namespace Modern {
namespace {
Crew& crew() {
  static Crew it;
  return it;
}
// Draws the hiders in view, as the processor sees them: each core some of them
// into a picture of its own.
void drawHidden(const Scene& sc, const M4& viewProj) {
  const auto from = std::chrono::steady_clock::now();
  const Sides sides = sidesOf(viewProj);
  static std::vector<std::pair<const Hider*, const float*>> all;
  all.clear();
  for (const auto& [shape, where] : hiding) {
    const Hider& h = hiders[static_cast<size_t>(shape)];
    for (const Instance& at : groups[static_cast<size_t>(where)].list) {
      Mesh ball;
      ball.centre = {h.centre[0], h.centre[1], h.centre[2]}, ball.radius = h.radius;
      if (!inside(sides, ball, at)) continue;
      const float* r = at.rows;
      const V3 c = ball.centre;
      const V3 to{r[0] * c.x + r[1] * c.y + r[2] * c.z + r[3] - sc.eye[0], r[4] * c.x + r[5] * c.y + r[6] * c.z + r[7] - sc.eye[1],
                  r[8] * c.x + r[9] * c.y + r[10] * c.z + r[11] - sc.eye[2]};
      const float size = std::sqrt(r[0] * r[0] + r[4] * r[4] + r[8] * r[8]);
      if (h.radius * size < 0.01F * std::sqrt(dot(to, to))) continue;  // a few dots: hides nothing
      all.push_back({&h, r});
    }
  }
  constexpr size_t kParts = 4;
  static HidePicture part[kParts - 1];
  crew().work(kParts, 1, [&](size_t p) {
    HidePicture& to = p ? part[p - 1] : hidden;
    to.begin(viewProj.m);
    for (size_t k = p; k < all.size(); k += kParts) to.add(all[k].first->points, all[k].first->triangles, all[k].second);
  });
  for (const HidePicture& p : part) hidden.join(p);
  hidden.finish();
  counted.hideMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - from).count();
}

// Things without a surface of their own: painted if they are plain-coloured,
// just their picture if they have one.
/** What the shader finds in `look`, which means something else for some materials. */
std::array<float, 4> stuffOf(Material m, const Surface& s) {
  if (m == Material::Water) return {s.waves, s.flow, s.clear, static_cast<float>(s.basin)};
  return {s.roughness, s.metal, s.sheen, m == Material::Glow ? s.room : s.through};
}
const Surface& bare(bool plain) {
  static const Surface painted = surfaceType("painted"), pictured;
  return plain ? painted : pictured;
}

// What one view shows of one draw.
struct Kept {
  const Instance* at;
  float shown;  // 1 = all of it; for the shaders, see modern_fade.glsl
  float far = 0;
};
struct Choice {
  std::vector<Kept> kept[4];  // by how simple a shape
  size_t total = 0;
  int hidden = 0;
};
int withoutNow = 0;  // Scene::without
void choose(const Draw& d, const Mesh& whole, int cascade, const Eye& eye, Choice& to_) {
  for (auto& k : to_.kept) k.clear();
  to_.total = 0, to_.hidden = 0;
  if (withoutNow & 3 && cascade < 0) {
    const bool land = d.material == Material::Terrain || d.material == Material::Land;
    if (land ? withoutNow & 1 : withoutNow & 2 && d.material == Material::Plain && d.skin < 0) return;
  }
  const Group& group = groups[d.instances];
  const auto& all = group.list;
  const bool seeThrough = d.material == Material::Water || d.material == Material::Haze || sheer(d.material);
  if (all.empty() || (eye.round && !d.around) || (d.material == Material::Fur && (cascade >= 0 || eye.set)) || d.material == Material::Mirror || (cascade >= 0 && (!d.shadow || seeThrough)) || (!eye.water && d.material == Material::Water)) return;
  // Small things stop being drawn past a range: the one asked for, or else
  // where they are smaller than a dot of the picture. Nor does what is smaller
  // than a dot of a shadow map throw a shadow there.
  const float gone = d.gone > 0 ? d.gone : whole.balls >= 0 ? 0 : 1400 * whole.radius;
  constexpr float kDot[3] = {0.0F, 0.03F, 0.11F};
  const float least = cascade < 0 || whole.balls >= 0 ? 0 : kDot[std::min(cascade, 2)];
  if (eye.cull && whole.radius * group.biggest < least) return;
  // A box round all its levels: far trees have fewer, bigger leaves.
  Mesh box = whole;
  if (eye.hidden && whole.balls < 0) {
    V3 lo = sub(whole.centre, whole.half), hi{whole.centre.x + whole.half.x, whole.centre.y + whole.half.y, whole.centre.z + whole.half.z};
    for (const auto& l : d.lod)
      if (l.mesh >= 0 && meshes[l.mesh].count) {
        const Mesh& q = meshes[l.mesh];
        lo = {std::min(lo.x, q.centre.x - q.half.x), std::min(lo.y, q.centre.y - q.half.y), std::min(lo.z, q.centre.z - q.half.z)};
        hi = {std::max(hi.x, q.centre.x + q.half.x), std::max(hi.y, q.centre.y + q.half.y), std::max(hi.z, q.centre.z + q.half.z)};
      }
    box.centre = {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2}, box.half = sub(hi, box.centre);
    box.radius = std::sqrt(dot(box.half, box.half));
  }
  const bool cull = eye.cull && (d.skin < 0 || whole.balls >= 0);
  if (cull && group.radius >= 0) {
    const float r = group.radius + (std::sqrt(dot(whole.centre, whole.centre)) + whole.radius) * group.biggest;
    const V3 to = sub(group.centre, eye.at);
    bool seen = gone <= 0 || (std::sqrt(dot(to, to)) - r) / eye.detail < gone * group.biggest;
    for (const auto& q : eye.sides.p)
      seen = seen && q[0] * group.centre.x + q[1] * group.centre.y + q[2] * group.centre.z + q[3] > -r;
    const bool covered = seen && eye.hidden && behind(*eye.hidden, group, box);
    if (!seen || covered) {
      if (covered) to_.hidden = static_cast<int>(all.size());
      return;
    }
  }
  for (const Instance& at : all) {
    if (!cull) {
      to_.kept[0].push_back({&at, 1.0F, 0.0F}), to_.total++;
      continue;
    }
    if (!inside(eye.sides, whole, at)) continue;
    const float* r = at.rows;
    const V3 c = whole.centre;
    const V3 to{r[0] * c.x + r[1] * c.y + r[2] * c.z + r[3] - eye.at.x,
                r[4] * c.x + r[5] * c.y + r[6] * c.z + r[7] - eye.at.y,
                r[8] * c.x + r[9] * c.y + r[10] * c.z + r[11] - eye.at.z};
    const float size = std::sqrt(r[0] * r[0] + r[4] * r[4] + r[8] * r[8]);
    if (whole.radius * size < least) continue;
    const float far =
        std::max(std::sqrt(dot(to, to)) - whole.radius * size, 0.0F) / eye.detail;
    // Big things matter from further away than small ones.
    if (gone > 0 && far > gone * size) continue;
    if (eye.hidden && behind(*eye.hidden, at, box, d.wind)) {
      to_.hidden++;
      continue;
    }
    int level = 0;
    for (int k = 0; k < 3; k++)
      if (d.lod[k].mesh >= 0 && far > d.lod[k].from * size) level = k + 1;
    // Nothing changes at once: over the last stretch before a distance the
    // next one's share of the dots grows, and this one's shrinks to match.
    float shown = 1, next = 0;
    if (gone > 0) shown = std::min(1.0F, (1 - far / (gone * size)) / eye.fade);
    if (shown >= 1 && level < 3 && d.lod[level].mesh >= 0)
      next = std::clamp(1 - (1 - far / (d.lod[level].from * size)) / eye.fade, 0.0F, 1.0F);
    // Nobody sees a shadow's fine detail beyond the first few metres, nor
    // that of a body's.
    const auto drawn = [&](int k) { return (cascade > 0 || (cascade == 0 && whole.balls >= 0)) && k < 3 && d.lod[k].mesh >= 0 ? k + 1 : k; };
    const int one = drawn(level), two = drawn(level + 1);
    if (next > 0 && one != two) {
      to_.kept[one].push_back({&at, 1 - next, far});
      to_.kept[two].push_back({&at, -next, far});
    } else {
      to_.kept[one].push_back({&at, shown, far});
    }
    to_.total++;
  }
  // The nearest first, so that the card needn't colour what gets covered.
  if (cascade < 0)
    for (auto& k : to_.kept)
      if (k.size() > 1) std::sort(k.begin(), k.end(), [](const Kept& a, const Kept& c) { return a.far < c.far; });
}
// Every view of the picture to come, and what each of them shows.
struct Look {
  int cascade;  // or -1
  Eye eye;
  std::vector<Choice> of;  // for each draw
};
std::vector<Look> views;
size_t looksNow = 0;
void newLook(int cascade, const Eye& eye) {
  if (looksNow == views.size()) views.emplace_back();
  views[looksNow].cascade = cascade, views[looksNow++].eye = eye;
}
void chooseAll() {
  const auto from = std::chrono::steady_clock::now();
  const size_t many = draws.size();
  for (size_t k = 0; k < looksNow; k++)
    if (views[k].of.size() < many) views[k].of.resize(many);
  crew().work(many * looksNow, 8, [many](size_t k) {
    Look& l = views[k / many];
    choose(draws[k % many], stands[k % many], l.cascade, l.eye, l.of[k % many]);
  });
  counted.sortMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - from).count();
}

// Hair: the nearer, the more layers.
constexpr int kFurLayers = 40;
constexpr float kLeastHair = 5;
float furLayers(float far) { return std::clamp(std::max(46 - 14 * far, 30 - 3.2F * far), kLeastHair, static_cast<float>(kFurLayers)); }
// But no more than one each so many of the picture's dots its hairs are long:
// closer together nobody can tell them apart.
constexpr float kApart = 1.9F, kApartDear = 1.5F;
struct {
  float dots = 1000;  // how many of them a metre is long, a metre before the eye
  float all = 1e9F;   // of one picture
  float most = 0;     // Scene::hairs, in dots
} hairNow;

// `grass` is called where it costs the least: once the depth of everything else
// is known (Scene::depthFirst), and before the ground it covers is coloured.
void drawList(VkCommandBuffer cmd, int slot, int cascade, bool water,
              Look& look_, const std::function<void()>& grass = nullptr) {
  const Eye& eye = look_.eye;
  VkPipeline bound = VK_NULL_HANDLE;
  const Stream& stream = streams[slot];
  auto* out = static_cast<Instance*>(stream.buf.map);
  struct Run {
    const Mesh* mesh;
    size_t from, many;  // in the stream
  };
  struct Job {
    VkPipeline want;
    VkDescriptorSet sets[2];
    Push push;
    size_t from, runs;
  };
  struct First {
    bool open;
    size_t job;
    Run run;
  };
  static std::vector<Run> runs;
  static std::vector<Job> jobs;
  static std::vector<First> firsts;
  runs.clear(), jobs.clear(), firsts.clear();
  const bool first = eye.first > 0 && cascade < 0 && !water;
  const auto ready = [&](VkPipeline want, const VkDescriptorSet* sets, const Push& push) {
    if (want != bound) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, want), bound = want;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 2, sets, 0, nullptr);
    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
  };
  const auto draw = [&](const Run& r) {
    const VkBuffer bufs[2] = {blocks[r.mesh->v.block].buffer, stream.buf.buffer};
    const VkDeviceSize offs[2] = {r.mesh->v.at, r.from * sizeof(Instance)};
    vkCmdBindVertexBuffers(cmd, 0, 2, bufs, offs);
    vkCmdBindIndexBuffer(cmd, blocks[r.mesh->i.block].buffer, r.mesh->i.at, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd, r.mesh->count, static_cast<uint32_t>(r.many), 0, 0, 0);
  };
  // Hair, once the bodies are there to hide what is on their far side. A Job's
  // `from` is its draw here.
  static std::vector<Job> furs;
  furs.clear();
  struct Tuft {
    const Job* job;
    Push push;
    Run run;
  };
  const auto hair = [&] {
    // How many layers each may have, by how big it is in the picture, and then
    // all of them together: when they would cost too much, everybody's layers
    // move apart alike, and if that isn't enough the furthest lose their hair,
    // but nobody within kBare metres.
    struct Coat {
      float layers, dots, most, far;  // dots: how much of the picture one layer covers
      bool dear;
      float shown = 1;
    };
    static std::vector<Coat> coats;
    coats.clear();
    const float mirrored = eye.set ? 0.5F : 1.0F;
    static const bool whole = std::getenv("TYRA_PC_WHOLE_HAIR");  // to compare: as many as before
    for (const Job& j : furs) {
      const Draw& d = draws[j.from];
      const float length = d.surface >= 0 ? paints[d.surface].s.fur : 0.02F;
      for (int level = 0; level < 4; level++)
        for (const Kept& k : look_.of[j.from].kept[level]) {
          const float* r = k.at->rows;
          const float size = std::sqrt(r[0] * r[0] + r[4] * r[4] + r[8] * r[8]), round = std::max(stands[j.from].radius * size, 0.1F);
          const float far = k.far * eye.detail, metre = hairNow.dots * mirrored / std::max(far, 0.15F), wide = hairNow.dots * mirrored * 2 * round / (far + round);
          const float most = furLayers(k.far), layers = whole ? most : std::clamp(length * size * metre / (d.dear ? kApartDear : kApart), kLeastHair, most);
          coats.push_back({layers, std::min(0.3F * wide * wide, 0.6F * hairNow.all * mirrored * mirrored) * std::fabs(k.shown), most, far, d.dear});
        }
    }
    // The dear ones have a share of their own, so that a crowd never thins them:
    // only their own nearness does, when they fill the picture.
    if (hairNow.most > 0) for (const bool dear : {false, true}) {
      const float most = hairNow.most * mirrored * mirrored;
      const auto cost = [&](float apart) {
        float sum = 0;
        for (const Coat& c : coats) sum += c.dear != dear ? 0 : c.dots * std::max(c.layers / apart, kLeastHair);
        return sum;
      };
      constexpr float kFurthest = 2.5F, kBare = 5;
      float apart = 1;
      if (cost(1) > most) {
        float low = 1, high = kFurthest;
        for (int k = 0; k < 12; k++) (cost((low + high) / 2) > most ? low : high) = (low + high) / 2;
        apart = high;
      }
      float over = cost(apart) - most;
      for (Coat& c : coats)
        if (c.dear == dear) c.layers = std::max(c.layers / apart, kLeastHair);
      if (!dear && apart >= kFurthest - 0.01F && over > 0) {
        static std::vector<Coat*> furthest;
        furthest.clear();
        for (Coat& c : coats)
          if (!c.dear && c.far > kBare) furthest.push_back(&c);
        std::sort(furthest.begin(), furthest.end(), [](const Coat* a, const Coat* b) { return a->far > b->far; });
        for (Coat* c : furthest) {
          if (over <= 0) break;
          const float whole = c->dots * c->layers, less = std::min(over, whole);
          c->shown = 1 - less / std::max(whole, 1.0F), over -= less;
        }
      }
    }
    if (!eye.set && !water)
      for (const Coat& c : coats) counted.hairs += c.dots * c.layers * c.shown * 1e-6F;
    const bool two = hairTwice() && !eye.set && !water;
    static std::vector<Tuft> tufts;
    tufts.clear();
    size_t coat = 0;
    for (const Job& j : furs) {
      const Draw& d = draws[j.from];
      const float length = d.surface >= 0 ? paints[d.surface].s.fur : 0.02F;
      if (!two) ready(j.want, j.sets, j.push);
      for (int level = 0; level < 4; level++) {
        const int mesh = level ? d.lod[level - 1].mesh : d.mesh;
        for (const Kept& k : look_.of[j.from].kept[level]) {
          const Mesh& m = meshes[mesh];
          const Coat& c = coats[coat++];
          if (!m.count || c.shown < 0.02F) continue;
          // A part of a layer more is one that only just comes out of the
          // skin, so that nothing jumps when somebody walks up.
          const int layers = std::min(static_cast<int>(std::ceil(c.layers)), kFurLayers);
          Push q = j.push;
          q.more[0] = static_cast<float>(msaa), q.more[1] = c.layers, q.more[3] = length;
          std::copy(d.air, d.air + 3, q.air), q.air[3] = d.airWaves;
          if (!d.aired) {  // whatever the scene has there
            const float* r = k.at->rows;
            float g = 0.45F + 1.1F * gust(r[3], r[11], airNow.blown);
            q.air[0] = airNow.wind[0] * g, q.air[1] = 0, q.air[2] = airNow.wind[1] * g;
            q.air[3] = std::fmod(airNow.time * 6.0F, 6.2831853F);
          }
          for (int e = 0; e < 3; e++) q.air[e] = std::clamp(q.air[e], -5.0F, 5.0F);
          if (!two) vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(q), &q);
          const size_t begin = streamUsed;
          for (int i = 0; i <= layers; i++) out[streamUsed] = *k.at, out[streamUsed++].tint[3] = k.shown * c.shown;
          const Run all_{&m, begin, static_cast<size_t>(layers)};
          if (two) tufts.push_back({&j, q, all_});
          else draw(all_);
          counted.triangles += m.count / 3 * static_cast<size_t>(two ? 2 * layers : layers);
          // One more, for modern_ways.vert: it sets out the tips' layer alone.
          out[streamUsed - 1].tint[0] = -length, out[streamUsed - 1].tint[1] = (10 + q.air[1]) * (d.surface >= 0 && paints[d.surface].s.fine ? 1.0F : -1.0F);
          out[streamUsed - 1].tint[2] = q.air[0], out[streamUsed - 1].tint[3] = q.air[2];
          if (!water && d.skin >= 0 && groups[d.instances].list.size() == 1) movers.push_back({j.from, mesh, streamUsed - 1});
        }
      }
    }
    for (const Tuft& t : tufts) ready(pFurFirst, t.job->sets, t.push), draw(t.run);
    for (const Tuft& t : tufts) ready(t.job->want, t.job->sets, t.push), draw(t.run);
  };
  // The nearest first, so that the card needn't colour what gets covered; the
  // ground, which lies under everything, last.
  static std::vector<std::pair<float, size_t>> order;
  order.clear();
  for (size_t n = 0; n < draws.size(); n++) {
    const Draw& d = draws[n];
    const Group& g = groups[d.instances];
    V3 to = sub(g.centre, eye.at);
    float near = std::sqrt(dot(to, to)) - std::max(g.radius, 0.0F);
    if (g.radius < 0 && cascade < 0) {  // a few by themselves: the nearest of them
      const Mesh& m = meshes[static_cast<size_t>(d.mesh)];
      near = 1e9F;
      for (const Instance& at : g.list) {
        const float* r = at.rows;
        const V3 c = m.centre;
        to = {r[0] * c.x + r[1] * c.y + r[2] * c.z + r[3] - eye.at.x, r[4] * c.x + r[5] * c.y + r[6] * c.z + r[7] - eye.at.y, r[8] * c.x + r[9] * c.y + r[10] * c.z + r[11] - eye.at.z};
        near = std::min(near, std::sqrt(dot(to, to)) - m.radius * std::sqrt(r[0] * r[0] + r[4] * r[4] + r[8] * r[8]));
      }
    }
    const bool land = d.material == Material::Land || d.material == Material::Terrain;
    order.push_back({cascade >= 0 || (water && !sheer(d.material)) ? 0 : land ? 1e9F : d.skin >= 0 ? 0 : near, n});
  }
  // What is seen through, the furthest first, before smoke and sparks.
  if (water) {
    const auto rank = [](const auto& a) {
      const Material m = draws[a.second].material;
      return m == Material::Haze ? 1e9F : sheer(m) ? 1e8F - a.first : -1.0F;
    };
    if (std::any_of(order.begin(), order.end(), [](const auto& a) { return sheer(draws[a.second].material); }))
      std::stable_sort(order.begin(), order.end(), [&](const auto& a, const auto& c) { return rank(a) < rank(c); });
  }
  if (cascade < 0 && !water && eye.cull) std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& c) { return a.first < c.first; });
  for (const auto& [away, n] : order) {
    const Draw& d = draws[n];
    const bool isWater = d.material == Material::Water || d.material == Material::Haze || sheer(d.material);
    if (cascade >= 0 ? (!d.shadow || isWater) : isWater != water || d.material == Material::Mirror) continue;
    if (!eye.water && d.material == Material::Water) continue;
    const auto& all = groups[d.instances].list;
    if (all.empty()) continue;
    Choice& picked = look_.of[n];
    auto& kept = picked.kept;
    const size_t total = picked.total;
    counted.hidden += picked.hidden;
    if (cascade < 0) {
      counted.drawn += static_cast<int>(total);
      counted.skipped += static_cast<int>(all.size() - total);
    }
    if (!total) continue;
    const Surface& look = d.surface >= 0 ? paints[d.surface].s : bare(d.texture < 0);
    const VkDescriptorSet sets[2] = {
        eye.set ? eye.set : sceneSet[slot], (d.material == Material::Land || d.material == Material::Terrain) && d.surface < 0 && d.texture < 0 ? landPaint
                        : d.surface >= 0 ? paints[d.surface].set
                                       : texs[d.texture < 0 ? whiteTex : d.texture].paint};
    // For whoever has a skin, moss has no meaning: below 0 it is mud (hundredths) and wetness.
    // With dirt joint by joint it is 1000 and how many joints there are.
    const float worn = d.skin >= 0 && d.dirty > 0 ? -(1000.0F + static_cast<float>(d.dirty) + std::clamp(d.wet, 0.0F, 1.0F) * 0.99F) : d.skin >= 0 && (d.mud > 0.005F || d.wet > 0.005F) ? -(std::floor(std::clamp(d.mud, 0.0F, 1.0F) * 100) + std::clamp(d.wet, 0.0F, 1.0F) * 0.99F) : 0;
    const auto stuff = stuffOf(d.material, look);
    const Push p{d.skin, cascade, static_cast<int>(d.material), d.wind,
                 {stuff[0], stuff[1], stuff[2], stuff[3]},
                 {look.bumps, look.brush, worn < 0 ? worn : d.material == Material::Land ? (look.zoned ? -1.0F : look.snowLine) : look.moss, d.material == Material::Leaves ? (look.leaf >= 0 ? 1.0F : 0.0F) : d.material == Material::Land ? (look.photographed ? 1.0F : 0.0F) : look.glowing},
                 {look.tint[0], look.tint[1], look.tint[2], (look.normal >= 0 ? 1.0F : 0.0F) + (d.aside ? 2.0F : 0.0F) + (look.fine && d.skin >= 0 ? 4.0F : 0.0F)}};
    const bool fine = look.fine && d.skin >= 0;
    // Dust lies on land alone, and nearly always in dry weather.
    const bool grows = d.material == Material::Land || d.material == Material::Terrain;
    const bool spotless = worn >= 0 && !(d.material == Material::Leaves && look.leaf >= 0) && !(d.material == Material::Land && look.photographed);
    const bool twoGoes = d.material == Material::Fur && hairTwice() && !eye.set && !water;
    const VkPipeline want = cascade >= 0 ? pShadow : meshPipe(twoGoes ? kFurSeen : static_cast<int>(d.material), eye.set != VK_NULL_HANDLE, leftNow | (grows ? 0 : 64) | (spotless ? 8 : 0) | (d.material == Material::Fur && fine ? 32 : fine ? 0 : 16) | flatness(d));
    if (d.material == Material::Fur) {
      furs.push_back({want, {sets[0], sets[1]}, p, n, 0});
      continue;
    }
    const bool twice = first && !sheer(d.material);
    const int color = d.surface >= 0 ? paints[d.surface].s.color : d.texture;
    const bool holed = d.material == Material::Leaves || d.aside || (d.material == Material::Plain && color >= 0 && texs[static_cast<size_t>(color)].holes);
    if (!twice) ready(want, sets, p);
    else jobs.push_back({want, {sets[0], sets[1]}, p, runs.size(), 0});
    for (int level = 0; level < 4; level++) {
      if (kept[level].empty()) continue;
      const Mesh& m = meshes[level ? d.lod[level - 1].mesh : d.mesh];
      const size_t begin = streamUsed;
      if (sheer(d.material)) std::reverse(kept[level].begin(), kept[level].end());
      for (const Kept& k : kept[level]) {
        out[streamUsed] = *k.at;
        out[streamUsed++].tint[3] = k.shown;
      }
      if (!m.count) continue;
      const Run all_{&m, begin, streamUsed - begin};
      if (twice) {
        runs.push_back(all_), jobs.back().runs++;
        // Those half faded in or out have holes too.
        const auto whole_ = [&](const Kept& k) { return k.shown > 0.999F; };
        for (size_t a = 0; a < kept[level].size();) {
          size_t e = a + 1;
          while (e < kept[level].size() && whole_(kept[level][e]) == whole_(kept[level][a])) e++;
          const bool open = holed || !whole_(kept[level][a]);
          if (!open || eye.first > 1) firsts.push_back({open, jobs.size() - 1, {&m, begin + a, e - a}});
          a = e;
        }
      } else {
        draw(all_);
      }
      counted.triangles += m.count / 3 * (streamUsed - begin);
      if (cascade < 0 && !water && !eye.set && d.skin >= 0 && all.size() == 1) movers.push_back({n, level ? d.lod[level - 1].mesh : d.mesh, begin});
    }
  }
  if (!first) {
    hair();
    if (grass) grass();
    return;
  }
  // Those without holes before the others: they hide the most and cost the least.
  for (const bool open : {false, true}) {
    size_t last = jobs.size();
    for (const First& f : firsts) {
      if (f.open != open) continue;
      if (f.job != last) ready(eye.set ? pFirstSeen : open ? pFirstHoled : pFirst, jobs[f.job].sets, jobs[f.job].push), last = f.job;
      draw(f.run);
    }
  }
  if (grass) grass(), bound = VK_NULL_HANDLE;
  for (const Job& j : jobs) {
    if (j.runs) ready(j.want, j.sets, j.push);
    for (size_t k = 0; k < j.runs; k++) draw(runs[j.from + k]);
  }
  hair();
}

// Mirrors, each copy by itself: `pictures` says which have one of their own.
void drawMirrors(VkCommandBuffer cmd, int slot, const Eye& eye, bool pictures) {
  auto* out = static_cast<Instance*>(streams[slot].buf.map);
  for (size_t k = 0; k < draws.size(); k++) {
    const Draw& d = draws[k];
    if (d.material != Material::Mirror) continue;
    const Mesh& m = meshes[static_cast<size_t>(d.mesh)];
    const auto& all = groups[static_cast<size_t>(d.instances)].list;
    const Surface& look = d.surface >= 0 ? paints[static_cast<size_t>(d.surface)].s : bare(d.texture < 0);
    for (size_t i = 0; i < all.size() && m.count; i++) {
      if (eye.cull && (!inside(eye.sides, m, all[i]) || (eye.hidden && behind(*eye.hidden, all[i], m, 0)))) continue;
      int own = 0;
      for (size_t v = 0; pictures && v < mirrorViews.size(); v++)
        if (!mirrorViews[v].water && mirrorViews[v].draw == k && mirrorViews[v].instance == i) own = (static_cast<int>(v) + 1) * (d.through ? -1 : 1);
      vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, d.through && !eye.set ? pDoor : (eye.set ? pMeshSeen : pMesh)[static_cast<int>(d.material)]);
      const VkDescriptorSet sets[2] = {eye.set ? eye.set : sceneSet[slot],
                                       d.surface >= 0 ? paints[static_cast<size_t>(d.surface)].set : texs[static_cast<size_t>(d.texture < 0 ? whiteTex : d.texture)].paint};
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 2, sets, 0, nullptr);
      const Push p{-1, -1, static_cast<int>(d.material), 0,
                   {look.roughness, look.metal, look.sheen, look.through},
                   {look.bumps, look.brush, look.moss, static_cast<float>(own)},
                   {look.tint[0], look.tint[1], look.tint[2], look.normal >= 0 ? 1.0F : 0.0F}};
      vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(p), &p);
      out[streamUsed] = all[i], out[streamUsed].tint[3] = 1;
      const VkBuffer bufs[2] = {blocks[static_cast<size_t>(m.v.block)].buffer, streams[slot].buf.buffer};
      const VkDeviceSize offs[2] = {m.v.at, streamUsed++ * sizeof(Instance)};
      vkCmdBindVertexBuffers(cmd, 0, 2, bufs, offs);
      vkCmdBindIndexBuffer(cmd, blocks[static_cast<size_t>(m.i.block)].buffer, m.i.at, VK_INDEX_TYPE_UINT32);
      vkCmdDrawIndexed(cmd, m.count, 1, 0, 0, 0);
      counted.triangles += m.count / 3;
    }
  }
}

// Grass in square patches round the player: only the patches in view. Two
// rings: single blades near by, tufts of three broad ones further out, which
// begin where the first thin out (`inner`).
constexpr int kPatches = 12;  // a side
struct Ring {
  float radius, inner;
  int side;
};
void drawGrass(VkCommandBuffer cmd, const Scene& sc, const Ring& ring, const Eye& eye, const float* round = nullptr) {
  const float* mid = round ? round : sc.player;
  const int side = ring.side;
  if (side < kPatches) return;
  const int cells = side / kPatches;
  const float step = 2.0F * ring.radius / static_cast<float>(side);
  const float patch = step * static_cast<float>(cells);
  const float x0 = (std::floor(mid[0] / step) - static_cast<float>(side / 2)) * step;
  const float z0 = (std::floor(mid[2] / step) - static_cast<float>(side / 2)) * step;
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, eye.set ? pGrassSeen : pGrass);
  int bound = -1;
  // The nearest first: what they cover needn't be coloured.
  static std::array<std::pair<float, int>, kPatches * kPatches> order;
  for (int k = 0; k < kPatches * kPatches; k++) {
    const float dx = x0 + (static_cast<float>(k % kPatches) + 0.5F) * patch - eye.at.x, dz = z0 + (static_cast<float>(k / kPatches) + 0.5F) * patch - eye.at.z;
    order[static_cast<size_t>(k)] = {dx * dx + dz * dz, k};
  }
  std::sort(order.begin(), order.end());
  for (const auto& [off, k] : order) {
    const float x = x0 + (static_cast<float>(k % kPatches) + 0.5F) * patch;
    const float z = z0 + (static_cast<float>(k / kPatches) + 0.5F) * patch;
    const float dx = x - mid[0], dz = z - mid[2];
    const float away = std::sqrt(dx * dx + dz * dz);
    int simple = 0;
    if (eye.cull) {
      if (away - patch * 0.75F > ring.radius || away + patch * 0.75F < ring.inner * 0.75F) continue;
      // Sideways only: the ground's height under the patch is not known here.
      bool seen = true;
      for (int q = 0; q < 2 && seen; q++) {
        const float* p = eye.sides.p[q];
        seen = p[0] * x + p[1] * mid[1] + p[2] * z + p[3] >
               -(patch * 0.75F + 1.0F + std::fabs(p[1]) * 20.0F);
      }
      if (!seen) continue;
      if (ring.inner <= 0) simple = away > ring.radius * (sc.natural > 0 ? 0.62F : 0.45F) * eye.detail;
    }
    if (ring.inner > 0) simple = 2;
    if (simple != bound) {
      const Push p{cells, -1, simple, 0, {ring.radius, static_cast<float>(side), ring.inner, 0}, {}, {}};
      vkCmdPushConstants(cmd, layout,
                         VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                         0, sizeof(p), &p);
      bound = simple;
    }
    const auto n = static_cast<uint32_t>(cells * cells);
    vkCmdDraw(cmd, simple == 2 ? 9 : simple ? 3 : 15, n, 0, static_cast<uint32_t>(k) * n);
    counted.blades += n;
    counted.triangles += static_cast<size_t>(n) * (simple == 2 ? 3 : simple ? 1 : 5);
  }
}

// The sun's shadows beyond the doorway that fills most of the screen; the
// others, if there are any, go without.
struct DoorShade {
  int view = -1;  // which of mirrorViews, or none
  M4 shadow[kDoorShades];
  bool redraw[kDoorShades] = {};
};
DoorShade shadeDoor(V3 forward, V3 sun, float nearAt, float tanY, float aspect, bool sunMoved, int every) {
  static M4 last[kDoorShades];
  static float led[12] = {};
  static int turn = 0, unseen = 1;
  DoorShade o;
  unseen++;
  for (size_t k = 0; k < mirrorViews.size() && o.view < 0; k++)
    if (mirrorViews[k].door) o.view = static_cast<int>(k);
  if (o.view < 0) return o;
  const MirrorView& v = mirrorViews[static_cast<size_t>(o.view)];
  const float* to = draws[v.draw].leads;
  const bool other = unseen > 1 || !doorShade.image || !std::equal(to, to + 12, led);
  if (!doorShade.image) {
    doorShade = makeImg(kShadowSize, kShadowSize, 1, kDoorShades, VK_SAMPLE_COUNT_1_BIT, kDepth, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    shadowLayers(doorShade, doorShadeLayer, kDoorShades);
  }
  std::copy(to, to + 12, led), unseen = 0, turn++;
  // Nothing on this side of the doorway is seen.
  const float from = std::clamp(-over(v.plane, v.eye), nearAt, 150.0F), ends[kDoorShades + 1] = {from, from + 28, 220};
  const V3 ahead{to[0] * forward.x + to[1] * forward.y + to[2] * forward.z, to[4] * forward.x + to[5] * forward.y + to[6] * forward.z, to[8] * forward.x + to[9] * forward.y + to[10] * forward.z};
  for (int i = 0; i < kDoorShades; i++) {
    o.shadow[i] = shadowMatrix(v.eye, ahead, sun, i ? ends[i] * 0.8F : from, ends[i + 1], tanY, aspect);
    const float *a = o.shadow[i].m, *was = last[i].m;
    const float off = std::max(std::fabs(a[12] - was[12]), std::fabs(a[13] - was[13]));
    o.redraw[i] = i == 0 || other || sunMoved || every == 1 || a[0] != was[0] || off > 0.03F || turn % every == 0;
    if (o.redraw[i]) last[i] = o.shadow[i];
    else o.shadow[i] = last[i];
  }
  return o;
}

// Pictures for `many` mirrors, as large as this part of the window.
void sizeMirrors(VkCommandBuffer cmd, int many, float part) {
  // Once there was a doorway there may be one again: don't stop for it twice.
  static bool doors = false;
  for (const MirrorView& v : mirrorViews) doors = doors || v.door;
  if (doors) many = std::max(many, 1), part = 1;
  const int w = many ? std::max(static_cast<int>(std::ceil(static_cast<float>(width) * part)), 16) : 0;
  const int h = many ? std::max(static_cast<int>(std::ceil(static_cast<float>(height) * part)), 16) : 0;
  if (w == mirrorW && h == mirrorH && many <= mirrorPics) return;
  if (!many && !mirrorPics && mirrorW == 0 && mirrorDepth.image == VK_NULL_HANDLE && mirrorH == 0) return;
  vkDeviceWaitIdle(device());
  for (int k = 0; k < kMirrorPictures; k++) {
    if (mirrorTop[k]) vkDestroyImageView(device(), mirrorTop[k], nullptr);
    mirrorTop[k] = VK_NULL_HANDLE;
    drop(mirrorPic[k]);
  }
  drop(mirrorDepth);
  mirrorW = w, mirrorH = h, mirrorPics = many;
  for (mirrorMips = 1; mirrorMips < 6 && (std::min(w, h) >> mirrorMips) >= 8;) mirrorMips++;
  if (many)
    mirrorDepth = makeImg(static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1, 1, VK_SAMPLE_COUNT_1_BIT, kDepth,
                          VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
  for (int k = 0; k < kMirrorPictures; k++) {
    VkImageView shown = texs[static_cast<size_t>(whiteTex)].img.view;
    if (k < many) {
      mirrorPic[k] = makeImg(static_cast<uint32_t>(w), static_cast<uint32_t>(h), static_cast<uint32_t>(mirrorMips), 1, VK_SAMPLE_COUNT_1_BIT, kHdr,
                             VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                             VK_IMAGE_ASPECT_COLOR_BIT);
      VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      vi.image = mirrorPic[k].image, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = kHdr;
      vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      check(vkCreateImageView(device(), &vi, nullptr, &mirrorTop[k]), "view");
      barrier(cmd, mirrorPic[k].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      shown = mirrorPic[k].view;
    }
    for (int slot = 0; slot < kFrameSlots; slot++)
      bindImage(sceneSet[slot], kFirstMirror + static_cast<uint32_t>(k), toneSampler, shown, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  }
}

// The cube for Scene::around, `side` dots a side.
void sizeAround(VkCommandBuffer cmd, int side) {
  if (side == aroundSide) return;
  vkDeviceWaitIdle(device());
  if (aroundTop) vkDestroyImageView(device(), aroundTop, nullptr);
  aroundTop = VK_NULL_HANDLE;
  for (Img* im : {&aroundPic, &aroundDepth, &aroundCube}) drop(*im);
  aroundSide = side, aroundMips = 1, allRound = {};
  if (side) {
    while (side >> aroundMips >= 2) aroundMips++;
    const auto s = static_cast<uint32_t>(side), m = static_cast<uint32_t>(aroundMips);
    constexpr VkImageUsageFlags kCopied = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    aroundPic = makeImg(s, s, m, 1, VK_SAMPLE_COUNT_1_BIT, kHdr, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | kCopied, VK_IMAGE_ASPECT_COLOR_BIT);
    aroundDepth = makeImg(s, s, 1, 1, VK_SAMPLE_COUNT_1_BIT, kDepth, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    aroundCube = makeImg(s, s, m, 6, VK_SAMPLE_COUNT_1_BIT, kHdr, kCopied, VK_IMAGE_ASPECT_COLOR_BIT, true);
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = aroundPic.image, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = kHdr;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    check(vkCreateImageView(device(), &vi, nullptr, &aroundTop), "view");
    barrier(cmd, aroundCube.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  }
  for (int slot = 0; slot < kFrameSlots; slot++) {
    bindImage(sceneSet[slot], kAroundAt, toneSampler, side ? aroundCube.view : noCube.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    for (int k = 0; k < kMirrorPictures; k++)  // but not the one its own sides are drawn with
      bindImage(mirrorSet[slot][k], kAroundAt, toneSampler, side ? aroundCube.view : noCube.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  }
}
// Takes the side just drawn, blurred ones and all, into the cube.
void keepSide(VkCommandBuffer cmd, int which) {
  blitMips(cmd, aroundPic.image, aroundSide, aroundSide, aroundMips);
  barrier(cmd, aroundPic.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  barrier(cmd, aroundCube.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  std::vector<VkImageCopy> all(static_cast<size_t>(aroundMips));
  for (uint32_t m = 0; m < all.size(); m++) {
    const uint32_t s = std::max(static_cast<uint32_t>(aroundSide) >> m, 1U);
    all[m].srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0, 1}, all[m].dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, static_cast<uint32_t>(which), 1};
    all[m].extent = {s, s, 1};
  }
  vkCmdCopyImage(cmd, aroundPic.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, aroundCube.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                 static_cast<uint32_t>(all.size()), all.data());
  barrier(cmd, aroundCube.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

void view(VkCommandBuffer cmd, int w, int h, bool flip) {
  const float fw = static_cast<float>(w), fh = static_cast<float>(h);
  const VkViewport v = flip ? VkViewport{0, fh, fw, -fh, 0, 1}
                            : VkViewport{0, 0, fw, fh, 0, 1};
  const VkRect2D s{{0, 0}, {static_cast<uint32_t>(w), static_cast<uint32_t>(h)}};
  vkCmdSetViewport(cmd, 0, 1, &v);
  vkCmdSetScissor(cmd, 0, 1, &s);
}

}  // namespace
}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
#include "pc_modern_lamp_pass.hpp"
namespace Tyra {
namespace Platform {
namespace Modern {

namespace {
// -1 for a mesh without joints.
int ballsOf(const std::vector<Vertex>& v) {
  struct Box {
    V3 lo{1e30F, 1e30F, 1e30F}, hi{-1e30F, -1e30F, -1e30F};
    float far = 0;
  };
  std::map<int, Box> of;
  const auto each = [&](const auto& f) {
    for (const Vertex& q : v)
      for (int e = 0; e < 4; e++)
        if (q.weights[e]) f(of[q.joints[e]], q.pos);
  };
  each([](Box& b, const float* p) {
    b.lo = {std::min(b.lo.x, p[0]), std::min(b.lo.y, p[1]), std::min(b.lo.z, p[2])};
    b.hi = {std::max(b.hi.x, p[0]), std::max(b.hi.y, p[1]), std::max(b.hi.z, p[2])};
  });
  if (of.empty()) return -1;
  const auto middle = [](const Box& b) { return V3{(b.lo.x + b.hi.x) / 2, (b.lo.y + b.hi.y) / 2, (b.lo.z + b.hi.z) / 2}; };
  each([&](Box& b, const float* p) {
    const V3 off = sub({p[0], p[1], p[2]}, middle(b));
    b.far = std::max(b.far, dot(off, off));
  });
  Balls made;
  for (const auto& [joint, b] : of) made.push_back({joint, middle(b), std::sqrt(b.far)});
  if (freeBodies.empty()) {
    bodies.push_back(std::move(made));
    return static_cast<int>(bodies.size()) - 1;
  }
  const int k = freeBodies.back();
  freeBodies.pop_back();
  bodies[static_cast<size_t>(k)] = std::move(made);
  return k;
}
// The mesh as it stands in this pose: every joint takes its ball along, and
// skin between joints stays between their balls.
Mesh posed(const Mesh& m, int skin) {
  Mesh out = m;
  V3 lo{1e30F, 1e30F, 1e30F}, hi{-1e30F, -1e30F, -1e30F};
  for (const Ball& b : bodies[static_cast<size_t>(m.balls)]) {
    const size_t at = static_cast<size_t>(skin + b.joint) * 16;
    if (at + 16 > joints.size()) continue;
    const float* j = &joints[at];
    float grow = 0;
    for (int c = 0; c < 3; c++) grow = std::max(grow, j[c * 4] * j[c * 4] + j[c * 4 + 1] * j[c * 4 + 1] + j[c * 4 + 2] * j[c * 4 + 2]);
    const float r = b.radius * std::sqrt(grow);
    const V3 c = b.centre;
    const V3 p{j[0] * c.x + j[4] * c.y + j[8] * c.z + j[12], j[1] * c.x + j[5] * c.y + j[9] * c.z + j[13], j[2] * c.x + j[6] * c.y + j[10] * c.z + j[14]};
    lo = {std::min(lo.x, p.x - r), std::min(lo.y, p.y - r), std::min(lo.z, p.z - r)};
    hi = {std::max(hi.x, p.x + r), std::max(hi.y, p.y + r), std::max(hi.z, p.z + r)};
  }
  if (lo.x > hi.x) return out;
  out.centre = {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2}, out.half = sub(hi, out.centre);
  out.radius = std::sqrt(dot(out.half, out.half));
  return out;
}
Mesh upload(const std::vector<Vertex>& v, const std::vector<uint32_t>& i) {
  Mesh m;
  m.v = toCard(v.data(), v.size() * sizeof(Vertex));
  m.i = toCard(i.data(), i.size() * 4);
  m.count = static_cast<uint32_t>(i.size());
  if (!v.empty()) {
    float lo[3], hi[3];
    for (int k = 0; k < 3; k++) lo[k] = hi[k] = v[0].pos[k];
    for (const Vertex& q : v)
      for (int k = 0; k < 3; k++)
        lo[k] = std::min(lo[k], q.pos[k]), hi[k] = std::max(hi[k], q.pos[k]);
    m.centre = {(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2};
    const V3 half{hi[0] - m.centre.x, hi[1] - m.centre.y, hi[2] - m.centre.z};
    m.radius = std::sqrt(half.x * half.x + half.y * half.y + half.z * half.z);
    m.half = half;
    m.facing = {v[0].normal[0], v[0].normal[1], v[0].normal[2]};
    m.flat = true;
    for (const Vertex& q : v) m.flat = m.flat && dot(m.facing, {q.normal[0], q.normal[1], q.normal[2]}) > 0.9999F * dot(m.facing, m.facing);
    if (m.flat && m.facing.y > 0.99F && m.radius > 4) m.parts = partsOf(m, v, i);
  }
  m.balls = ballsOf(v);
  return m;
}
VkDescriptorSet paintSet(const Surface& p) {
  VkDescriptorSet set = VK_NULL_HANDLE;
  if (freeSets.empty()) set = newSet(paintLayout);
  else set = freeSets.back(), freeSets.pop_back();
  const int pictures[4] = {p.color < 0 ? whiteTex : p.color, p.normal < 0 ? whiteTex : p.normal,
                           p.rough < 0 ? whiteTex : p.rough, p.leaf >= 0 ? p.leaf : p.glow < 0 ? whiteTex : p.glow};
  for (uint32_t k = 0; k < 4; k++)
    bindImage(set, k, texSampler, texs[static_cast<size_t>(pictures[k])].img.view,
              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  return set;
}
}  // namespace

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
int makeMesh(const std::vector<Vertex>& v, const std::vector<uint32_t>& i) {
  if (!freeMeshes.empty()) {
    const int m = freeMeshes.back();
    freeMeshes.pop_back();
    meshes[m] = upload(v, i);
    return m;
  }
  meshes.push_back(upload(v, i));
  return static_cast<int>(meshes.size()) - 1;
}

bool simplerShape(const std::vector<Vertex>& v, const std::vector<uint32_t>& i, float part, float most, std::vector<Vertex>& outV, std::vector<uint32_t>& outI, bool across) {
  return simpler(v, i, part, most, outV, outI, nullptr, across);
}

int makeSimpler(const std::vector<Vertex>& v, const std::vector<uint32_t>& i, float part, float most) {
  std::vector<Vertex> few;
  std::vector<uint32_t> ix;
  return simpler(v, i, part, most, few, ix) ? makeMesh(few, ix) : -1;
}

void freeMesh(int mesh) {
  if (mesh < 0) return;
  leave(meshes[mesh].v), leave(meshes[mesh].i);
  if (meshes[mesh].balls >= 0) freeBodies.push_back(meshes[mesh].balls);
  meshes[mesh] = Mesh{};
  freeMeshes.push_back(mesh);
}

void setMesh(int mesh, const std::vector<Vertex>& v,
             const std::vector<uint32_t>& i) {
  leave(meshes[mesh].v), leave(meshes[mesh].i);
  if (meshes[mesh].balls >= 0) freeBodies.push_back(meshes[mesh].balls);
  meshes[mesh] = upload(v, i);
}

namespace {
// An empty picture in the shared blocks.
Tex roomFor(int w, int h, int mips, VkFormat format, VkImageUsageFlags more) {
  Tex t;
  VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ii.imageType = VK_IMAGE_TYPE_2D;
  ii.format = format;
  ii.extent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
  ii.mipLevels = static_cast<uint32_t>(mips);
  ii.arrayLayers = 1;
  ii.samples = VK_SAMPLE_COUNT_1_BIT;
  ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | more;
  check(vkCreateImage(device(), &ii, nullptr, &t.img.image), "image");
  VkMemoryRequirements req;
  vkGetImageMemoryRequirements(device(), t.img.image, &req);
  t.where = picSpan(req);
  vkBindImageMemory(device(), t.img.image, picBlocks[static_cast<size_t>(t.where.block)].memory, t.where.at);
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image = t.img.image;
  vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
  vi.format = ii.format;
  vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, ii.mipLevels, 0, 1};
  check(vkCreateImageView(device(), &vi, nullptr, &t.img.view), "image view");
  return t;
}
Tex onItsWay(int w, int h, const unsigned char* rgba) {
  int mips = 1;
  while ((std::max(w, h) >> mips) > 0) mips++;
  const Tex t = roomFor(w, h, mips, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
  const auto [from, at] = onWay(rgba, static_cast<VkDeviceSize>(w) * static_cast<VkDeviceSize>(h) * 4);
  picCopies.push_back({from, at, t.img.image, w, h, mips});
  return t;
}
int keep(const Tex& t) {
  int id = static_cast<int>(texs.size());
  if (freeTexs.empty()) texs.push_back(t);
  else id = freeTexs.back(), freeTexs.pop_back(), texs[static_cast<size_t>(id)] = t;
  if (whiteTex < 0) whiteTex = id;
  Surface own;
  own.color = id;
  texs[static_cast<size_t>(id)].paint = paintSet(own);
  // Until render() has run once, pictures may be needed without it.
  if (!pictureNo) sendNow();
  else sendIfMuch();
  return id;
}
}  // namespace

int makeTexture(int w, int h, const unsigned char* rgba) {
  prepare();
  Tex t = onItsWay(w, h, rgba);
  t.holes = holesIn(rgba, static_cast<size_t>(w) * static_cast<size_t>(h));
  return keep(t);
}

bool packs() {
  static const bool can = [] {
    prepare();
    VkPhysicalDeviceFeatures f;
    vkGetPhysicalDeviceFeatures(physicalDevice(), &f);
    return f.textureCompressionBC == VK_TRUE;
  }();
  return can;
}

namespace {
// No image in it: this card can't, or something about it is not right.
Tex packedOnItsWay(int w, int h, int mips, Packed how, const unsigned char* blocks, size_t bytes) {
  const VkFormat format = how == Packed::BC1 ? VK_FORMAT_BC1_RGBA_UNORM_BLOCK : how == Packed::BC3 ? VK_FORMAT_BC3_UNORM_BLOCK : VK_FORMAT_BC7_UNORM_BLOCK;
  const int block = how == Packed::BC1 ? 8 : 16;
  if (!packs() || w < 1 || h < 1 || w % 4 || h % 4 || mips < 1 || (std::max(w, h) >> (mips - 1)) < 1) return {};
  VkDeviceSize need = 0;
  for (int m = 0; m < mips; m++) need += packedBytes(std::max(w >> m, 1), std::max(h >> m, 1), block);
  if (bytes < need) return {};
  Tex t = roomFor(w, h, mips, format, 0);
  t.holes = holesInPacked(blocks, static_cast<size_t>(w / 4) * static_cast<size_t>(h / 4), how == Packed::BC1 ? 1 : how == Packed::BC3 ? 3 : 7);
  const auto [from, at] = onWay(blocks, need);
  picCopies.push_back({from, at, t.img.image, w, h, mips, block});
  return t;
}

void inItsPlace(int texture, const Tex& now) {
  Tex& was = texs[static_cast<size_t>(texture)];
  std::erase_if(picCopies, [&](const PicCopy& p) { return p.to == was.img.image; });
  going.push_back({pictureNo + kFrameSlots, was});
  was = now;
  Surface own;
  own.color = texture;
  was.paint = paintSet(own);
  for (Paint& p : paints) {
    if (!p.set || (p.s.color != texture && p.s.normal != texture && p.s.rough != texture && p.s.glow != texture && p.s.leaf != texture)) continue;
    going.push_back({pictureNo + kFrameSlots, {}, p.set});
    p.set = paintSet(p.s);
  }
  if (!pictureNo) sendNow();
  else sendIfMuch();
}
}  // namespace

int makePacked(int w, int h, int mips, Packed how, const unsigned char* blocks, size_t bytes) {
  prepare();
  const Tex t = packedOnItsWay(w, h, mips, how, blocks, bytes);
  return t.img.image ? keep(t) : -1;
}

void setTexture(int texture, int w, int h, const unsigned char* rgba) { 
  Tex t = onItsWay(w, h, rgba);
  t.holes = holesIn(rgba, static_cast<size_t>(w) * static_cast<size_t>(h));
  inItsPlace(texture, t);
}

bool setPacked(int texture, int w, int h, int mips, Packed how, const unsigned char* blocks, size_t bytes) {
  const Tex t = packedOnItsWay(w, h, mips, how, blocks, bytes);
  if (!t.img.image) return false;
  return inItsPlace(texture, t), true;
}

void freeTexture(int texture) {
  if (texture < 0 || texture == whiteTex || texture == blackTex) return;
  Tex& t = texs[static_cast<size_t>(texture)];
  if (!t.img.image) return;
  std::erase_if(picCopies, [&](const PicCopy& p) { return p.to == t.img.image; });
  going.push_back({pictureNo + kFrameSlots, t});
  t = Tex{};
  freeTexs.push_back(texture);
}

int makeSurface(const Surface& s) {
  prepare();
  if (!freePaints.empty()) {
    const int id = freePaints.back();
    freePaints.pop_back();
    paints[static_cast<size_t>(id)] = {s, paintSet(s)};
    return id;
  }
  paints.push_back({s, paintSet(s)});
  return static_cast<int>(paints.size()) - 1;
}

void freeSurface(int surface) {
  if (surface < 0 || !paints[static_cast<size_t>(surface)].set) return;
  going.push_back({pictureNo + kFrameSlots, {}, paints[static_cast<size_t>(surface)].set});
  paints[static_cast<size_t>(surface)] = {};
  freePaints.push_back(surface);
}

namespace {
Group grouped(const std::vector<Instance>& list) {
  Group g;
  g.list = list;
  if (list.size() < 8) return g;
  V3 lo{1e30F, 1e30F, 1e30F}, hi{-1e30F, -1e30F, -1e30F};
  g.biggest = 0;
  for (const Instance& i : list) {
    const float* r = i.rows;
    lo = {std::min(lo.x, r[3]), std::min(lo.y, r[7]), std::min(lo.z, r[11])};
    hi = {std::max(hi.x, r[3]), std::max(hi.y, r[7]), std::max(hi.z, r[11])};
    for (int k = 0; k < 3; k++)
      g.biggest = std::max(g.biggest, std::sqrt(r[k] * r[k] + r[k + 4] * r[k + 4] + r[k + 8] * r[k + 8]));
  }
  g.centre = {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2};
  const V3 half = sub(hi, g.centre);
  g.radius = std::sqrt(dot(half, half));
  g.half = half;
  return g;
}
}  // namespace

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

void setInstances(int instances, const std::vector<Instance>& list) {
  groups[instances] = grouped(list);
}

void moveInstance(int instances, int index, const Instance& value) {
  groups[instances].list[index] = value;
  groups[instances].radius = -1;
}

namespace {
void newGround(int size, const std::vector<float>& rgba, VkSampler sampler) {
  prepare();
  if (groundImg.image) {
    vkDeviceWaitIdle(device());
    drop(groundImg);
  }
  groundTexels = size;
  // Full 32-bit heights: 16-bit ones step by centimetres on a hill.
  groundImg = uploadImage(size, size, 1, VK_FORMAT_R32G32B32A32_SFLOAT,
                          rgba.data(), rgba.size() * 4);
  for (VkDescriptorSet s : sceneSet)
    bindImage(s, 2, sampler, groundImg.view,
              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  sceneSetsReady = true;
}
}  // namespace

void setGround(int size, float worldSize, const std::vector<float>& rgba) {
  prepare();
  newGround(size, rgba, groundSampler);
  groundSize = worldSize, groundShift = worldSize * 0.5F;
}

void setGroundRolling(int size, float spacing) {
  prepare();
  // Until a square is filled in: far below, so nothing takes it for land.
  std::vector<float> empty(static_cast<size_t>(size) * size * 4, 0.0F);
  for (size_t k = 0; k < empty.size(); k += 4) empty[k] = -1000.0F;
  newGround(size, empty, rollSampler);
  groundSize = static_cast<float>(size) * spacing, groundShift = 0.5F * spacing;
}

void updateGround(int x, int z, int w, int h, const std::vector<float>& rgba) {
  const auto [from, at] = onWay(rgba.data(), static_cast<VkDeviceSize>(w) * h * 16);
  const int n = groundTexels;
  auto wrap = [&](int v) { return ((v % n) + n) % n; };
  // In up to four parts, where it runs over the picture's edge.
  for (int dz = 0; dz < h;) {
    const int tz = wrap(z + dz), ph = std::min(h - dz, n - tz);
    for (int dx = 0; dx < w;) {
      const int tx = wrap(x + dx), pw = std::min(w - dx, n - tx);
      VkBufferImageCopy c{};
      c.bufferOffset = at + (static_cast<VkDeviceSize>(dz) * w + dx) * 16;
      c.bufferRowLength = static_cast<uint32_t>(w);
      c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      c.imageOffset = {tx, tz, 0};
      c.imageExtent = {static_cast<uint32_t>(pw), static_cast<uint32_t>(ph), 1};
      groundCopies.push_back({from, c});
      dx += pw;
    }
    dz += ph;
  }
  sendIfMuch();
}

int addSkin(const float* matrices, int count, const float* dirt) {
  const int first = static_cast<int>(joints.size() / 16);
  joints.insert(joints.end(), matrices, matrices + count * 16);
  if (dirt) {  // four joints to a matrix, behind the skin's own
    joints.insert(joints.end(), dirt, dirt + count * 4);
    joints.resize((joints.size() + 15) / 16 * 16);
  }
  return first;
}

const Stats& stats() { return shown; }

namespace {
double seconds() {
  static const auto start = std::chrono::steady_clock::now();
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}
// The size for this picture (Sharp Enough, pc_modern_pace.hpp).
float sizeFor(const Scene& sc) {
  static double last = -1;
  const double now = seconds();
  const float frame = last < 0 ? 0 : static_cast<float>((now - last) * 1000);
  last = now;
  shown.frameMs = frame, shown.processorMs = std::max(0.0F, frame - Tyra::Platform::Pc::waited());
  if (sc.renderScale > 0) return sc.renderScale;
  static int seen = 0;
  if (const char* own = seen ? nullptr : std::getenv("TYRA_PC_PACE")) pace.set(own);
  if (seen++ % 30 == 0 || pace.budget <= 0) pace.budget = sc.targetMs > 0 ? sc.targetMs : 1000 / Tyra::Platform::Pc::frameRate();
  pace.least = std::clamp(sc.leastScale, 0.25F, 1.0F), pace.leastBraced = std::clamp(sc.leastBraced, 0.25F, pace.least);
  // Times from a window nobody sees mean nothing.
  if (glfwGetWindowAttrib(Tyra::Platform::Pc::window(), GLFW_ICONIFIED)) pace.forget(now);
  else if (frame > 0) pace.sample(frame, shown.cardMs, shown.processorMs, now, shown.steps[0]);
  return pace.evaluate(now);
}
}  // namespace

int brace(const std::string& reason, float most, float forSeconds) { return pace.brace(reason, most, forSeconds, seconds()); }
void release(int token) { pace.release(token); }
void releaseBraces() { pace.releaseAll(); }
std::string bracesLearned() { return pace.remembered(); }
void learnBraces(const std::string& lines) { pace.remember(lines); }
void tunePace(const std::string& settings) {
  pace = decltype(pace){};
  if (const char* own = std::getenv("TYRA_PC_PACE")) pace.set(own);
  pace.set(settings);
}
std::string paceWords() {
  static const char* const limits[] = {"not known", "nothing", "graphics card", "processor"};
  char t[200];
  std::snprintf(t, sizeof t, "Sharp Enough: %.0f%%, aims at %.0f a second, held back by: %s", shown.scale * 100, 1000 / pace.budget, limits[static_cast<int>(pace.limit)]);
  std::string s = t;
  const auto why = pace.reasons();
  for (size_t k = 0; k < why.size(); k++) s += (k ? ", " : "; heads-up: ") + why[k];
  return s;
}

void add(const Draw& draw) { draws.push_back(draw); }

int makeHider(const std::vector<float>& points, const std::vector<uint32_t>& triangles) {
  Hider h{points, triangles};
  if (!points.empty()) {
    float lo[3] = {points[0], points[1], points[2]}, hi[3] = {points[0], points[1], points[2]};
    for (size_t k = 0; k < points.size(); k++) lo[k % 3] = std::min(lo[k % 3], points[k]), hi[k % 3] = std::max(hi[k % 3], points[k]);
    for (int k = 0; k < 3; k++) h.centre[k] = (lo[k] + hi[k]) / 2, h.radius += (hi[k] - lo[k]) * (hi[k] - lo[k]) / 4;
    h.radius = std::sqrt(h.radius);
  }
  if (!freeHiders.empty()) {
    const int id = freeHiders.back();
    freeHiders.pop_back();
    hiders[static_cast<size_t>(id)] = std::move(h);
    return id;
  }
  hiders.push_back(std::move(h));
  return static_cast<int>(hiders.size()) - 1;
}
void freeHider(int hider) {
  if (hider < 0) return;
  hiders[static_cast<size_t>(hider)] = {};
  freeHiders.push_back(hider);
}
void hide(int hider, int instances) {
  if (hider >= 0 && instances >= 0) hiding.push_back({hider, instances});
}

float halfToFloat(uint16_t h) {
  const int e = h >> 10 & 31, m = h & 1023;
  const float v = e == 0 ? std::ldexp(static_cast<float>(m), -24) : e == 31 ? 65504.0F : std::ldexp(static_cast<float>(m | 1024), e - 25);
  return h & 0x8000 ? -v : v;
}
// How much brighter or darker to show the picture while the eyes get used to a
// new place. What it settles on is always 1, so the painted look stays as it is.
float eyes(const Scene& sc, int slot) {
  static float used = 0, now = 0;  // both in doublings of light
  static bool known = false;
  static std::chrono::steady_clock::time_point last;
  const auto t = std::chrono::steady_clock::now();
  const float dt = std::clamp(std::chrono::duration<float>(t - last).count(), 0.0F, 0.1F);
  last = t;
  const int w = std::exchange(tinyW[slot], 0), h = tinyH[slot];
  if (sc.adjust <= 0) return known = false, 1.0F;
  if (w) {  // this slot's last picture is finished
    const auto* p = static_cast<const uint16_t*>(tinyBuf[slot].map);
    float sum = 0, all = 0;
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++, p += 4) {
        const float dx = (static_cast<float>(x) + 0.5F) / static_cast<float>(w) - 0.5F, dy = (static_cast<float>(y) + 0.5F) / static_cast<float>(h) - 0.5F;
        const float k = 1.2F - 2 * (dx * dx + dy * dy);  // the middle counts most
        const float light = 0.30F * halfToFloat(p[0]) + 0.59F * halfToFloat(p[1]) + 0.11F * halfToFloat(p[2]);
        sum += k * std::log2(std::clamp(light, 0.004F, 4.0F)), all += k;
      }
    now = sum / all;
    if (!known) used = now, known = true;
  }
  if (!known) return 1.0F;
  // Quicker towards the light than into the dark, as real ones are.
  used += (now - used) * (1 - std::exp(-dt * (now > used ? 1.3F : 0.8F)));
  const float off = now - used, felt = std::copysign(std::max(std::fabs(off) - 0.35F, 0.0F), off);  // a turn of the head is not felt
  return std::exp2(std::clamp(felt * 0.55F * std::min(sc.adjust, 1.0F), -1.1F, 0.95F));
}

// Drivers put off some of their work until something is first drawn, and then
// the picture stops for a moment. So every material is drawn at once at the
// start, as a speck nobody can see.
void drawEverythingOnce(const Scene& sc) {
  Vertex v[3]{};
  v[1].pos[0] = v[2].pos[1] = 1;
  for (Vertex& q : v) q.normal[1] = 1;
  const int speck = makeMesh({v, v + 3}, {0, 1, 2});
  const float way[3] = {sc.look[0] - sc.eye[0], sc.look[1] - sc.eye[1], sc.look[2] - sc.eye[2]};
  const float far = std::max(std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]), 1e-3F);
  Instance at{};
  for (int k = 0; k < 3; k++) at.rows[k * 5] = 1e-4F, at.rows[k * 4 + 3] = sc.eye[k] + way[k] / far;
  const int where = makeInstances({at});
  for (int i = 0; i < kMaterials; i++) {
    Draw d;
    d.mesh = speck, d.instances = where, d.material = static_cast<Material>(i);
    if (d.material != Material::Mirror) add(d);
  }
}

void warmUp() { begin(true); }

void render(const Scene& sc) {
  prepare();
  addSea(sc);
  static int early = 0;
  if (early == 0) drawEverythingOnce(sc);
  if (early < 4) Tyra::Platform::Pc::doing(early == 0 ? "sending the world to the card" : "drawing the first pictures"), early++;
  if (!sceneSetsReady) setGround(1, 1.0F, {0, 0, 0, 0});
  if (changeEdges(sc.edges)) width = height = 0;  // sizeTargets() makes the pictures anew
  VkCommandBuffer cmd = outsidePass();
  const int slot = frameSlot();
  sizeTargets();
  sendAll(cmd);
  counted = Stats{};
  if (clockStep > 0) {
    // This slot's last frame is finished, so its times are ready.
    uint64_t t[kMarks];
    if (clockUsed[slot] &&
        vkGetQueryPoolResults(device(), clock_, slot * kMarks, kMarks, sizeof(t), t, 8,
                              VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
      const auto ms = [&](uint64_t a, uint64_t b) { return static_cast<float>(static_cast<double>(b - a) * clockStep * 1e-6); };
      shown.betweenMs = betweenTook(slot);
      shown.cardMs = ms(t[0], t[kMarks - 1]) + shown.betweenMs;
      constexpr int order[kMarks - 1] = {0, 5, 3, 1, 2, 1, 3, 6, 4};  // mirrors come second, then the clouds
      for (float& step : shown.steps) step = 0;
      for (uint32_t k = 0; k + 1 < kMarks; k++) shown.steps[order[k]] += ms(t[k], t[k + 1]);
    }
    vkCmdResetQueryPool(cmd, clock_, slot * kMarks, kMarks);
    clockUsed[slot] = true;
  }
  uint32_t marks = 0;
  const auto mark = [&](VkCommandBuffer to) {
    if (clockStep > 0)
      vkCmdWriteTimestamp2(to, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, clock_, slot * kMarks + marks++);
  };
  mark(cmd);
  float scale = sizeFor(sc);
  scale = std::clamp(scale, 0.25F, 1.0F);
  if (scale > 0.97F) scale = 1.0F;
  const int drawW = std::max(static_cast<int>(static_cast<float>(width) * scale), 16);
  const int drawH = std::max(static_cast<int>(static_cast<float>(height) * scale), 16);
  counted.scale = scale, counted.width = drawW, counted.height = drawH, counted.edges = msaa;

  // --- this frame's constants
  SceneBlock b{};
  const V3 eye{sc.eye[0], sc.eye[1], sc.eye[2]};
  const V3 forward = unit(sub({sc.look[0], sc.look[1], sc.look[2]}, eye));
  // Rises at 5.7 in +x, stands high towards +z, sets at 18.3 in -x; the moon
  // takes the same road at night.
  Hour now = skyAt(sc.hour, sc.clouds);
  // A bold day: Scene::vivid. Under clouds the sky has no blue to deepen.
  const float bold = std::clamp(sc.vivid, 0.0F, 1.0F) * now.day, blue = bold * (1 - 0.7F * std::clamp(sc.clouds, 0.0F, 1.0F));
  {
    constexpr float kTop[3] = {0.50F, 0.70F, 0.98F}, kLow[3] = {0.52F, 0.70F, 0.92F}, kPuffs[3] = {0.86F, 0.90F, 0.97F};
    for (int c = 0; c < 3; c++) now.top[c] *= 1 + (kTop[c] - 1) * blue, now.horizon[c] *= 1 + (kLow[c] - 1) * blue, now.cloud[c] *= 1 + (kPuffs[c] - 1) * blue, now.light[c] *= 1 + 0.18F * blue;
  }
  const OtherSky& o = sc.other;
  const auto to01 = [](float v) { return std::clamp(v, 0.0F, 1.0F); };
  for (float& v : b.other) v = 1;
  if (o.part > 0) {
    // As bright as this hour is beside a fine afternoon; dusk keeps some of its red.
    static const Hour kFine = skyAt(15.5F, 0);
    const auto grey = [](const float* c) { return 0.25F * c[0] + 0.55F * c[1] + 0.20F * c[2]; };
    const float how = to01(o.part) * (now.day > 0 ? 0.60F + 0.40F * now.day : 1.0F) * (1 - 0.35F * to01(sc.clouds)), much = how * (now.day + (1 - now.day) * to01(o.nights));
    const float bright = grey(now.horizon) / grey(kFine.horizon);
    const auto turns = [&](float* c, const float* to, const float* fine) {
      const float k = grey(c) / grey(fine);
      for (int e = 0; e < 3; e++) c[e] += (to[e] * k - c[e]) * much;
    };
    if (o.mid[0] >= 0)
      for (int c = 0; c < 3; c++) b.mid[c] = (o.mid[c] - 0.5F * (o.top[c] + o.low[c])) * bright * much;
    turns(now.top, o.top, kFine.top), turns(now.horizon, o.low, kFine.horizon), turns(now.cloud, o.cloud, kFine.cloud);
    for (int c = 0; c < 3; c++) {
      now.light[c] *= 1 + (o.sun[c] - 1) * much;
      b.other[c] = 1 + (o.shade[c] - 1) * much;
      b.veins[c] = o.vein[c] * bright, b.ring[c] = o.ringColor[c] * (0.12F + 1.15F * bright);
      b.deep[c] = o.deep[c], b.glow[c] = o.glowing[c];
    }
    b.other[3] = to01(o.part), b.veins[3] = to01(o.veins) * how * (1 - to01(sc.clouds)), b.ring[3] = to01(o.ring) * to01(o.part) * (1 - to01(sc.clouds));
    for (int c = 0; c < 3; c++) b.odd[c] = to01(c == 0 ? o.spirals : c == 1 ? o.plates : o.towers) * to01(o.part) * (1 - to01(sc.clouds));
    for (int c = 0; c < 3; c++) {
      b.charge[c] = o.charge[c], b.sand[c] = o.sand[c];
      for (int k = 0; k < 3; k++) b.leaves[k][c] = o.leaves[k][c];
    }
    b.mid[3] = std::clamp(o.ringWide, 0.03F, 1.0F), b.odd[3] = to01(o.planet) * to01(o.part) * (1 - to01(sc.clouds));
    b.charge[3] = to01(o.charged) * to01(o.part), b.leaves[0][3] = to01(o.leafy) * to01(o.part), b.sand[3] = to01(o.sandy) * to01(o.part);
    b.deep[3] = to01(o.water) * to01(o.part), b.glow[3] = to01(o.glow) * to01(o.part) * (1.0F - 0.35F * now.day);
  }
  const float h24 = std::fmod(std::fmod(sc.hour, 24.0F) + 24.0F, 24.0F);
  const bool isDay = h24 >= kSunrise && h24 <= kSunset;
  const float part = isDay ? (h24 - kSunrise) / (kSunset - kSunrise)
                           : std::fmod(h24 - kSunset + 24.0F, 24.0F) /
                                 (24.0F - kSunset + kSunrise);
  const float turn = 3.14159265F * part;
  V3 disc = unit({std::cos(turn), std::sin(turn) * 0.85F, 0.45F});
  if (!isDay) {
    // The moons go the sun's road, each at its own time and leaning.
    static const std::vector<Moon> kOne(1);
    const std::vector<Moon>& moons = sc.moons.empty() ? kOne : sc.moons;
    const int many = std::min<int>(static_cast<int>(moons.size()), 2);
    for (int k = 0; k < many; k++) {
      const Moon& m = moons[static_cast<size_t>(k)];
      const float road = turn - 3.14159265F * m.behind / (24.0F - kSunset + kSunrise);
      const V3 at = unit({std::cos(road), std::sin(road) * 0.85F, m.lean});
      // None once it has set; new moons give next to nothing.
      const float up = std::clamp(at.y / 0.12F + 0.5F, 0.0F, 1.0F), full = std::clamp(m.full, 0.0F, 1.0F), gives = m.light * full * full * (sc.moons.empty() ? 1.0F : up);
      const float to[4] = {at.x, at.y, at.z, 0.0346F * m.size}, look[4] = {m.color[0], m.color[1], m.color[2], full};
      std::memcpy(b.moon[k], to, 16), std::memcpy(b.moonColor[k], look, 16);
      for (int c = 0; c < 3; c++) {
        const float tint = m.color[c] / kOne[0].color[c];
        if (k) b.moonLight[c] = now.light[c] * gives * tint;  // before the first one changes it
      }
      if (!k) disc = at;
    }
    b.moonLight[3] = static_cast<float>(many);
    const Moon& first = moons[0];
    const float full = std::clamp(first.full, 0.0F, 1.0F), up = sc.moons.empty() ? 1.0F : std::clamp(disc.y / 0.12F + 0.5F, 0.0F, 1.0F);
    for (int c = 0; c < 3; c++) now.light[c] *= first.light * full * full * up * first.color[c] / kOne[0].color[c];
  }
  // Torn storm clouds: a dark ceiling, brighter only where it lets light in.
  // Lightning lifts it all for a moment.
  if (const float torn = to01(sc.storm), flash = to01(sc.flash[3]); torn > 0 || flash > 0) {
    constexpr float kFlash[3] = {0.30F, 0.38F, 0.60F};
    for (int c = 0; c < 3; c++) {
      now.top[c] = now.top[c] * (1 - 0.62F * torn) + kFlash[c] * 0.5F * flash, now.horizon[c] = now.horizon[c] * (1 - 0.42F * torn) + kFlash[c] * 0.4F * flash;
      now.cloud[c] *= 1 - 0.15F * torn, now.light[c] *= 1 - 0.35F * torn, b.mid[c] *= 1 - torn;
    }
  }
  // Starlight has no direction: it lifts the shade and the sky itself.
  const float starry = std::clamp(sc.starlight, 0.0F, 1.0F) * now.stars;
  b.night[0] = starry, b.night[1] = 1 + 4.5F * starry + 5 * std::clamp(sc.paleNight, 0.0F, 1.0F), b.night[2] = std::clamp(sc.meadow, 0.0F, 1.0F);
  for (int c = 0; c < 3; c++) now.top[c] *= 1 + 1.2F * starry, now.horizon[c] *= 1 + 1.5F * starry;
  // The light itself never lies flat, or shadows would run to the horizon.
  const V3 sun = unit({disc.x, std::max(disc.y, 0.16F), disc.z});
  const float aspect = static_cast<float>(width) / static_cast<float>(height);
  const float tanY = std::tan(sc.fovY * 0.5F);
  withoutNow = sc.without;
  hairNow = {static_cast<float>(drawH) / (2 * tanY), static_cast<float>(drawW) * static_cast<float>(drawH), sc.hairs * 1e6F};
  const float nearAt = 0.1F;
  M4 proj;  // reversed depth, no far edge
  std::memset(proj.m, 0, 64);
  proj.m[0] = 1.0F / (tanY * aspect);
  proj.m[5] = 1.0F / tanY;
  proj.m[11] = -1.0F;
  proj.m[14] = nearAt;
  const M4 looks = lookAt(eye, {sc.look[0], sc.look[1], sc.look[2]}, {0, 1, 0});
  const M4 straight = mul(proj, looks);
  // Each picture from a slightly other spot inside its dots, evenly spread.
  const bool steady = sc.steady && scale < 1.0F;
  const bool follow = steady || sc.between;  // asks which way bodies went
  const bool aside = sc.between && setAside();
  float shift[2] = {0, 0};
  if (steady) {
    static uint32_t turn = 0;
    const auto many = static_cast<uint32_t>(std::ceil(8 / (scale * scale)));
    turn = (turn + 1) % many;
    for (int k = 0; k < 2; k++) {
      const uint32_t base = k ? 3 : 2;
      float part = 1;
      for (uint32_t n = turn + 1; n; n /= base) part /= static_cast<float>(base), shift[k] += part * static_cast<float>(n % base);
      shift[k] -= 0.5F;
    }
    proj.m[8] = -2 * shift[0] / static_cast<float>(drawW), proj.m[9] = 2 * shift[1] / static_cast<float>(drawH);
  }
  b.viewProj = mul(proj, looks);
  b.invViewProj = inverse(b.viewProj);
  const float ends[4] = {nearAt, 14.0F, 55.0F, 220.0F};
  // The far shadow maps take turns: what they show hardly moves from one picture
  // to the next, so the one that waits keeps its last picture and that picture's
  // matrix. Not when the view has moved on too far for it, or pictures are slow.
  static M4 lastShadow[kCascades];
  static float lastSun = -100;
  static int turnOf = 0;
  static bool drawnOnce = false;
  bool redraw[kCascades];
  const int every = sc.shadowEvery > 0 ? std::min(sc.shadowEvery, 8) : shown.frameMs > 25 ? 1 : pace.strained && sc.renderScale <= 0 ? 4 : 2;
  const bool sunMoved = std::fabs(sc.hour - lastSun) > 0.02F;
  turnOf++;
  for (int i = 0; i < kCascades; i++) {
    b.shadow[i] = shadowMatrix(eye, forward, sun, i ? ends[i] * 0.8F : nearAt,
                               ends[i + 1], tanY, aspect);
    b.cascade[i] = ends[i + 1];
    const float* a = b.shadow[i].m;
    const float* was = lastShadow[i].m;
    // How far its middle has gone, as a part of its half width.
    const float off = std::max(std::fabs(a[12] - was[12]), std::fabs(a[13] - was[13]));
    redraw[i] = !drawnOnce || i == 0 || every == 1 || sunMoved || a[0] != was[0] || off > 0.03F || turnOf % every == (i - 1) * (every / 2);
    if (redraw[i]) lastShadow[i] = b.shadow[i];
    else b.shadow[i] = lastShadow[i];
  }
  if (sunMoved) lastSun = sc.hour;
  auto set4 = [](float* o, float x, float y, float z, float w) {
    o[0] = x, o[1] = y, o[2] = z, o[3] = w;
  };
  set4(b.eye, eye.x, eye.y, eye.z, sc.time);
  set4(b.sunDir, sun.x, sun.y, sun.z, sc.water);
  set4(b.sunColor, now.light[0], now.light[1], now.light[2], std::clamp(sc.clouds, 0.0F, 1.0F));
  set4(b.skyTop, now.top[0], now.top[1], now.top[2], groundShift);
  set4(b.skyHorizon, now.horizon[0], now.horizon[1], now.horizon[2], std::clamp(sc.mist, 0.0F, 1.0F));
  set4(b.paint, std::clamp(sc.heaps, 0.0F, 1.0F), std::clamp(sc.streaks, 0.0F, 1.0F), isDay ? std::clamp(sc.rainbow, 0.0F, 1.0F) : 0, isDay ? 0 : std::clamp(sc.aurora, 0.0F, 1.0F));
  set4(b.disc, disc.x, disc.y, disc.z, isDay ? 0.0F : 1.0F);
  // Where daylight doesn't come, nearest first.
  int shut = 0;
  if (sc.dark.size() >= 5) {
    std::vector<std::pair<float, size_t>> near;
    for (size_t k = 0; k + 4 < sc.dark.size(); k += 5) {
      const float dx = sc.dark[k] - sc.player[0], dy = sc.dark[k + 1] - sc.player[1], dz = sc.dark[k + 2] - sc.player[2];
      // Too far to be seen from here, for a dark spot in a big world.
      if (const float d = std::sqrt(dx * dx + dy * dy + dz * dz) - sc.dark[k + 3]; d < 150) near.push_back({d, k});
    }
    std::sort(near.begin(), near.end());
    for (; shut < 16 && shut < static_cast<int>(near.size()); shut++) {
      const float* d = &sc.dark[near[shut].second];
      set4(b.dark[shut], d[0], d[1], d[2], std::max(d[3], 0.01F));
      b.darkHow[shut] = std::clamp(d[4], 0.0F, 1.0F);
    }
  }
  const float dusk = std::max(0.0F, 1.0F - now.day / 0.7F);
  set4(b.darkMore, static_cast<float>(shut), dusk, some(sc.wet), 0.32F * blue * bold);
  const auto cel = [&](float own) { return std::clamp(own < 0 ? sc.cel : own, 0.0F, 1.0F); };
  set4(b.cel, cel(sc.cel), cel(sc.celPeople), cel(sc.celLand), cel(sc.celSky));
  // Where drawn() begins and ends.
  for (int k = 0; k < 3; k++) flatNow[k] = b.cel[k] <= 0.55F ? 128 : b.cel[k] >= 1 ? 256 : 0;
  set4(b.season, some(sc.spring), some(sc.autumn), some(sc.bare), some(sc.snow));
  if (sc.snow > 0 || sc.wet > 0 || sc.mud > 0) {
    std::vector<std::pair<float, size_t>> near;
    for (size_t k = 0; k + 5 < sc.roofs.size(); k += 6)
      near.push_back({std::hypot(sc.roofs[k] - sc.player[0], sc.roofs[k + 1] - sc.player[2]), k});
    std::sort(near.begin(), near.end());
    for (size_t k = 0; k < 8 && k < near.size(); k++) {
      const float* r = &sc.roofs[near[k].second];
      set4(b.roof[k], r[0], r[1], r[2], r[3]);
      set4(b.roofMore[k], std::cos(r[4]), std::sin(r[4]), r[5], 1);
    }
  }
  if (sc.wind[0] == 0 && sc.wind[1] == 0) set4(b.wind, 0.87F, 0.49F, 6.6F * sc.time, 3.6F * sc.time);
  else set4(b.wind, sc.wind[0], sc.wind[1], sc.blown[0], sc.blown[1]);
  airNow = {{b.wind[0], b.wind[1]}, {b.wind[2], b.wind[3]}, sc.time};
  set4(b.sea, sc.sea.x, sc.sea.z, sc.sea.out[0], sc.sea.out[1]);
  float runs[2];
  seaWays(sc.sea, runs);
  set4(b.seaMore, std::max(sc.sea.high, 0.0F), runs[0], runs[1], std::max(sc.clearView, 0.0F));
  // Every lamp near enough to matter, once the light goes or where it never
  // came, and for each square of the world the ones that reach it.
  static LampMap lamps;
  lamps.make(sc.lamps, sc.lampColors, sc.eye, dusk > 0 || shut > 0);
  lampPass.choose(sc, lamps.all, b, dusk, shut);
  counted.lamps = static_cast<int>(lamps.all.size() / 8);
  give(lampBuf[slot], sceneSet[slot], 4, lamps.all.data(), lamps.all.size() * 4);
  give(lampMap[slot], sceneSet[slot], 5, lamps.map.data(), lamps.map.size() * 4);
  static Ripples ripples;
  ripples.pass(sc.time, sc.player, sc.stirs, sc.shore);
  give(rippleBuf[slot], sceneSet[slot], 6, ripples.out.data(), ripples.out.size() * 4);
  set4(b.lampAt, lamps.x, lamps.z, 0, 0);
  set4(b.cloud, now.cloud[0], now.cloud[1], now.cloud[2], static_cast<float>(counted.lamps));
  set4(b.player, sc.player[0], sc.player[1], sc.player[2], sc.grassRadius);
  const int side = static_cast<int>(std::sqrt(static_cast<float>(sc.grassBlades))) /
                   kPatches * kPatches;
  set4(b.world, groundSize, static_cast<float>(std::max(side, 1)), now.day,
       now.stars);
  const bool hides = sc.hide && sc.cull && !hiding.empty();
  if (hides) drawHidden(sc, b.viewProj);
  const Eye seen{sidesOf(b.viewProj), eye, sc.detail, sc.cull, std::max(sc.fade, 1e-4F), hides ? &hidden : nullptr, VK_NULL_HANDLE, true, sc.depthFirst};
  // What mirrors and water show. Their pictures follow the 3D's own size.
  chooseMirrors(sc, b.viewProj, seen);
  const float share = std::clamp(sc.reflections, 0.0F, 1.0F);
  sizeMirrors(cmd, share > 0 ? std::clamp(sc.mirrors, 0, kMirrorPictures) : 0, std::min(share * 2, 1.0F));
  for (MirrorView& v : mirrorViews) {
    const float size = v.door ? 1.0F : v.water ? share : std::min(share * 2, 1.0F);
    v.w = std::clamp(static_cast<int>(static_cast<float>(drawW) * size), 1, mirrorW);
    v.h = std::clamp(static_cast<int>(static_cast<float>(drawH) * size), 1, mirrorH);
  }
  counted.mirrors = static_cast<int>(mirrorViews.size());
  sizeAround(cmd, sc.around > 0 ? std::clamp(sc.around, 16, 1024) : 0);
  if (aroundSide) {
    mirrorViews.push_back(lookRound(sc));
    mirrorViews.back().w = mirrorViews.back().h = aroundSide;
    // This picture's side is drawn before the scene, so it counts already.
    allRound.done = std::min(allRound.done + 1, 6);
    if (allRound.done == 6) allRound.much = std::min(allRound.much + 0.2F, 1.0F);
    set4(b.around, allRound.at.x, allRound.at.y, allRound.at.z, allRound.much);
  }
  const auto placeOf = [](size_t k) { return mirrorViews[k].side >= 0 ? static_cast<size_t>(kMirrorPictures) : k; };
  set4(b.waterAt, -1e9F, -1e9F, -1e9F, -1e9F);
  {
    std::vector<std::pair<float, const Hull*>> near;
    for (const Hull& h : sc.hulls) near.push_back({std::hypot(h.at.rows[3] - eye.x, h.at.rows[7] - eye.y, h.at.rows[11] - eye.z), &h});
    std::sort(near.begin(), near.end());
    const size_t many = std::min<size_t>(near.size(), 4);
    set4(b.natural, some(sc.natural), sc.grassTone[0], sc.grassTone[1], sc.grassTone[2]);
    {
      const auto part = [](float v) { return std::clamp(v, 0.0F, 1.0F); };
      const float torn = part(sc.storm) * now.day, wide = std::hypot(sc.gap[0], sc.gap[1]);
      set4(b.storm, some(sc.storm), some(sc.rain), some(sc.banks), part(sc.flash[3]));
      const V3 to = unit(wide > 0.01F ? V3{sc.gap[0] / wide, 0.24F, sc.gap[1] / wide} : V3{b.sunDir[0], 0.24F * std::max(0.1F, std::hypot(b.sunDir[0], b.sunDir[2])), b.sunDir[2]});
      set4(b.gap, to.x, to.y, to.z, torn);
      const V3 at = unit({sc.flash[0], sc.flash[1] + 1e-4F, sc.flash[2]});
      set4(b.flash, at.x, at.y, at.z, 0);
    }
    set4(b.under, std::clamp(sc.under, 0.0F, 1.0F), sc.surface, std::max(sc.clearness, 1.0F), 0);
    set4(b.airy, some(sc.natural) > 0 ? std::clamp(sc.airy, 0.0F, 5.0F) : 0, 0, 0, 0);
    set4(b.hulls, static_cast<float>(many), some(sc.mud), some(sc.parched), 0);
    trimsDone();
    const auto none = [](std::initializer_list<float> all) { return std::all_of(all.begin(), all.end(), [](float v) { return some(v) <= 0; }); };
    leftNow = (none({sc.mud, sc.wet, sc.storm, sc.rain, sc.banks, sc.under}) ? 1 : 0) | (none({sc.parched}) ? 64 : 0) | (none({sc.spring, sc.autumn, sc.bare, sc.snow}) ? 2 : 0) | (none({sc.natural}) ? 4 : 0);
    for (size_t k = 0; k < many; k++) {
      const Hull& h = *near[k].second;
      float(*to)[4] = b.hull + k * 8;
      const float* r = h.at.rows;
      for (int a = 0; a < 3; a++) set4(to[a], r[a], r[4 + a], r[8 + a], -(r[a] * r[3] + r[4 + a] * r[7] + r[8 + a] * r[11]));  // the way back: turned, not stretched
      set4(to[3], h.stern, h.bow, *std::max_element(h.wide, h.wide + 8), 7 / std::max(h.bow - h.stern, 0.01F));
      std::copy(h.wide, h.wide + 8, to[4]), std::copy(h.rim, h.rim + 8, to[6]);
    }
  }
  const DoorShade beyond = sc.without & 4 ? DoorShade{} : shadeDoor(forward, sun, nearAt, tanY, aspect, sunMoved, every);
  set4(b.mirrorMore, -1, std::clamp(sc.waves, 0.0F, 3.0F), static_cast<float>(mirrorMips - 1), std::clamp(std::hypot(sc.wind[0], sc.wind[1]) * 1.4F - 0.14F, 0.0F, 1.0F));
  for (size_t k = 0; k < mirrorViews.size(); k++) {
    SceneBlock m = b;
    const MirrorView& v = mirrorViews[k];
    m.viewProj = v.viewProj, m.invViewProj = inverse(v.viewProj);
    set4(m.eye, v.eye.x, v.eye.y, v.eye.z, sc.time);
    if (v.door) {  // grass grows round whoever looks
      const V3 on = placed(draws[v.draw].leads, {sc.player[0], sc.player[1], sc.player[2]});
      set4(m.player, on.x, on.y, on.z, sc.grassRadius);
    }
    std::copy(v.plane, v.plane + 4, m.clip);
    if (static_cast<int>(k) == beyond.view)
      for (int i = 0; i < kCascades; i++) {
        if (i < kDoorShades) m.shadow[i] = beyond.shadow[i];
        else m.shadow[i] = M4{}, m.shadow[i].m[12] = 9;  // holds no spot at all
      }
    if (v.side >= 0) m.around[3] = -1;
    std::memcpy(mirrorBuf[slot][placeOf(k)].map, &m, sizeof(m));
  }
  for (size_t k = 0; k < mirrorViews.size(); k++) {
    const MirrorView& v = mirrorViews[k];
    if (v.side >= 0) continue;
    b.waterAt[k] = v.water ? v.high : -1e9F;
    if (v.water && std::fabs(v.high - sc.water) < 0.05F) b.mirrorMore[0] = static_cast<float>(k);
    const float usedX = static_cast<float>(v.w) / static_cast<float>(mirrorW), usedY = static_cast<float>(v.h) / static_cast<float>(mirrorH);
    set4(b.mirrorSize[k], usedX / static_cast<float>(drawW), usedY / static_cast<float>(drawH), usedX - 1.0F / static_cast<float>(mirrorW), usedY - 1.0F / static_cast<float>(mirrorH));
  }
  std::memcpy(sceneBuf[slot].map, &b, sizeof(b));
  const int nowJoints = static_cast<int>(joints.size() / 16);
  if (follow) joints.insert(joints.end(), stoodJoints.begin(), stoodJoints.end());
  give(jointBuf[slot], sceneSet[slot], 3, joints.data(), joints.size() * 4);
  joints.resize(static_cast<size_t>(nowJoints) * 16);
  movers.clear();
  stands.clear();
  for (const Draw& q : draws) {
    const Mesh& m = meshes[q.mesh];
    stands.push_back(q.skin >= 0 && m.balls >= 0 ? posed(m, q.skin) : m);
  }
  // Room for every instance in every view, twice for those between two levels.
  size_t most = 0;
  for (const Draw& q : draws) most += groups[q.instances].list.size() * (q.material == Material::Fur ? static_cast<size_t>(kFurLayers + 1) * 2 : (kCascades + kDoorShades + 1 + mirrorViews.size()) * 2);
  Stream& stream = streams[slot];
  if (most > stream.room) {
    if (stream.buf.buffer) {  // the card is done with this slot's last picture
      vkDestroyBuffer(device(), stream.buf.buffer, nullptr);
      vkFreeMemory(device(), stream.buf.memory, nullptr);
    }
    stream.room = most * 3 / 2;
    stream.buf = hostBuf(stream.room * sizeof(Instance),
                         VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
  }
  streamUsed = 0;
  // What each view shows, on several cores at once.
  looksNow = 0;
  size_t lookOf[kCascades] = {};
  for (int i = 0; i < kCascades; i++)
    if (redraw[i]) lookOf[i] = looksNow, newLook(i, {sidesOf(b.shadow[i]), eye, sc.detail * (i && pace.strained && sc.renderScale <= 0 ? 0.6F : 1.0F), sc.cull, std::max(sc.fade, 1e-4F)});
  size_t doorLook[kDoorShades] = {};
  for (int i = 0; i < kDoorShades; i++)
    if (beyond.view >= 0 && beyond.redraw[i]) doorLook[i] = looksNow, newLook(i, {sidesOf(beyond.shadow[i]), mirrorViews[static_cast<size_t>(beyond.view)].eye, sc.detail * (i ? 0.6F : 1.0F), sc.cull, std::max(sc.fade, 1e-4F), nullptr, mirrorSet[slot][placeOf(static_cast<size_t>(beyond.view))]});
  const size_t mirrorLooks = looksNow;
  // Simpler shapes will do in a mirror, more so in water, which is never still.
  for (size_t k = 0; k < mirrorViews.size(); k++) {
    const MirrorView& v = mirrorViews[k];
    newLook(-1, {sidesOf(v), v.eye, sc.detail * (v.door ? 1.0F : v.side >= 0 ? 0.3F : v.water ? 0.35F : 0.6F), sc.cull, std::max(sc.fade, 1e-4F), nullptr, mirrorSet[slot][placeOf(k)], !v.water, sc.depthFirst, v.side >= 0});
  }
  const size_t mainLook = looksNow;
  newLook(-1, seen);
  chooseAll();

  // --- the shadows of lamps, then the sun's
  lampPass.draw(cmd, slot, std::max(sc.lampSides, 1), pictureNo);
  counted.lampShadows = lampPass.shades.inUse(), counted.lampSides = lampPass.sides;
  for (size_t k = 0; k < mirrorViews.size(); k++) {
    const VkDescriptorSet mineSet = mirrorSet[slot][placeOf(k)];
    // All but its own constants it shares with the main view.
    VkCopyDescriptorSet same[kFirstMirror - 1];
    for (uint32_t q = 1; q < kFirstMirror; q++) {
      same[q - 1] = VkCopyDescriptorSet{VK_STRUCTURE_TYPE_COPY_DESCRIPTOR_SET};
      same[q - 1].srcSet = sceneSet[slot], same[q - 1].dstSet = mineSet;
      same[q - 1].srcBinding = same[q - 1].dstBinding = q, same[q - 1].descriptorCount = 1;
    }
    vkUpdateDescriptorSets(device(), 0, nullptr, kFirstMirror - 1, same);
    bindImage(mineSet, kLampShadeAt, shadowSampler, lampPass.map.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
    if (static_cast<int>(k) == beyond.view) bindImage(mineSet, 1, shadowSampler, doorShade.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
  }
  const auto shade = [&](VkImageView layer, int i, size_t look) {
    VkRenderingAttachmentInfo d{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    d.imageView = layer;
    d.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    d.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    d.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    d.clearValue.depthStencil = {1.0F, 0};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea.extent = {kShadowSize, kShadowSize};
    ri.layerCount = 1;
    ri.pDepthAttachment = &d;
    vkCmdBeginRendering(cmd, &ri);
    view(cmd, kShadowSize, kShadowSize, false);
    drawList(cmd, slot, i, false, views[look]);
    vkCmdEndRendering(cmd);
  };
  constexpr auto kShut = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, kOpen = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  barrier(cmd, shadowMap.image, VK_IMAGE_ASPECT_DEPTH_BIT, drawnOnce ? kShut : VK_IMAGE_LAYOUT_UNDEFINED, kOpen);
  drawnOnce = true;
  for (int i = 0; i < kCascades; i++)
    if (redraw[i]) shade(shadowLayer[i], i, lookOf[i]);
  barrier(cmd, shadowMap.image, VK_IMAGE_ASPECT_DEPTH_BIT, kOpen, kShut);
  if (beyond.view >= 0) {
    static bool before = false;
    barrier(cmd, doorShade.image, VK_IMAGE_ASPECT_DEPTH_BIT, before ? kShut : VK_IMAGE_LAYOUT_UNDEFINED, kOpen);
    before = true;
    for (int i = 0; i < kDoorShades; i++)
      if (beyond.redraw[i]) shade(doorShadeLayer[i], i, doorLook[i]);
    barrier(cmd, doorShade.image, VK_IMAGE_ASPECT_DEPTH_BIT, kOpen, kShut);
  }

  mark(cmd);

  const auto kColor = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  // --- what mirrors and water show
  for (size_t k = 0; k < mirrorViews.size(); k++) {
    const MirrorView& v = mirrorViews[k];
    const int seenW = v.w, seenH = v.h;
    const bool side = v.side >= 0;
    const VkImage pic = side ? aroundPic.image : mirrorPic[k].image;
    const Img& deepPic = side ? aroundDepth : mirrorDepth;
    const int allW = side ? aroundSide : mirrorW, allH = side ? aroundSide : mirrorH;
    barrier(cmd, pic, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, kColor, 0, 1);
    if ((side ? aroundMips : mirrorMips) > 1) barrier(cmd, pic, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1);
    barrier(cmd, deepPic.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    VkRenderingAttachmentInfo to{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}, deep{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    to.imageView = side ? aroundTop : mirrorTop[k], to.imageLayout = kColor;
    to.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, to.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    // Beside its part of the screen, for blurring: the sky's own colour.
    for (int c = 0; c < 3; c++) to.clearValue.color.float32[c] = b.skyHorizon[c];
    deep.imageView = deepPic.view, deep.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    deep.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, deep.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    VkRenderingInfo pass{VK_STRUCTURE_TYPE_RENDERING_INFO};
    // Only the part of the screen the surface covers.
    const auto dots = [](float at, int all) { return std::clamp(static_cast<int>(at * static_cast<float>(all)), 0, all); };
    const int x0 = dots(v.rect[0] * 0.5F + 0.5F, seenW), x1 = dots(v.rect[2] * 0.5F + 0.5F, seenW) + 1;
    const int y0 = dots(0.5F - v.rect[3] * 0.5F, seenH), y1 = dots(0.5F - v.rect[1] * 0.5F, seenH) + 1;
    // And a dot of the most blurred one round it: what new memory held would
    // get into that.
    const int blurriest = 1 << ((side ? aroundMips : mirrorMips) - 1);
    const auto from = [&](int at) { return side ? 0 : std::max(at / blurriest - 1, 0) * blurriest; };
    const auto until = [&](int at, int all) { return side ? all : std::min((at / blurriest + 2) * blurriest, all); };
    const int clearX = from(x0), clearY = from(y0), clearX1 = until(x1, allW), clearY1 = until(y1, allH);
    pass.renderArea = {{clearX, clearY}, {static_cast<uint32_t>(clearX1 - clearX), static_cast<uint32_t>(clearY1 - clearY)}};
    pass.layerCount = pass.colorAttachmentCount = 1;
    pass.pColorAttachments = &to, pass.pDepthAttachment = &deep;
    vkCmdBeginRendering(cmd, &pass);
    view(cmd, seenW, seenH, true);
    const VkRect2D cut{{x0, y0}, {static_cast<uint32_t>(std::min(x1, seenW) - std::min(x0, seenW - 1)), static_cast<uint32_t>(std::min(y1, seenH) - std::min(y0, seenH - 1))}};
    vkCmdSetScissor(cmd, 0, 1, &cut);
    const int drawn = counted.drawn, skipped = counted.skipped;
    Look& mine = views[mirrorLooks + k];
    const Eye& own = mine.eye;
    vkCmdSetFrontFace(cmd, v.door ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE);
    drawList(cmd, slot, -1, false, mine);
    drawMirrors(cmd, slot, own, false);
    const VkDescriptorSet sets[2] = {own.set, texs[static_cast<size_t>(whiteTex)].paint};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 2, sets, 0, nullptr);
    if (v.door) {
      const V3 on = placed(draws[v.draw].leads, {sc.player[0], sc.player[1], sc.player[2]});
      const float round[3] = {on.x, on.y, on.z};
      drawGrass(cmd, sc, {sc.grassRadius * 0.55F, 0, side}, own, round);
      drawGrass(cmd, sc, {sc.grassRadius * 2.2F, sc.grassRadius * 0.55F, side}, own, round);
    } else if (sc.mirrorGrass && !side) drawGrass(cmd, sc, {sc.grassRadius * 2.2F, 0.01F, side}, own);
    const Push plain{-1, -1, 0, 0, {}, {}, {}};
    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(plain), &plain);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pSkySeen);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    drawList(cmd, slot, -1, true, mine);
    vkCmdEndRendering(cmd);
    counted.drawn = drawn, counted.skipped = skipped;  // those count the main view
    barrier(cmd, pic, VK_IMAGE_ASPECT_COLOR_BIT, kColor, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, 1);
    if (side) keepSide(cmd, v.side);
    else blitMips(cmd, pic, clearX, clearY, clearX1, clearY1, mirrorMips);
  }
  mark(cmd);

  // --- the clouds
  const int driftH = driftHigh(drawH), driftW = std::max(drawW * driftH / drawH, 1);
  static const bool whole = std::getenv("TYRA_PC_CLOUDS_FULL") != nullptr;
  const bool apart = driftH < drawH && !whole;
  if (apart) {
    barrier(cmd, drifting.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, kColor);
    VkRenderingAttachmentInfo to{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    to.imageView = drifting.view, to.imageLayout = kColor;
    to.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, to.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo pass{VK_STRUCTURE_TYPE_RENDERING_INFO};
    pass.renderArea.extent = {static_cast<uint32_t>(driftW), static_cast<uint32_t>(driftH)};
    pass.layerCount = pass.colorAttachmentCount = 1;
    pass.pColorAttachments = &to;
    vkCmdBeginRendering(cmd, &pass);
    view(cmd, driftW, driftH, true);
    const VkDescriptorSet with[2] = {sceneSet[slot], texs[static_cast<size_t>(whiteTex)].paint};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 2, with, 0, nullptr);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pDrift);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
    barrier(cmd, drifting.image, VK_IMAGE_ASPECT_COLOR_BIT, kColor, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  }
  mark(cmd);

  // --- the scene
  if (msaa > 1)
    barrier(cmd, msColor.image, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_UNDEFINED, kColor);
  barrier(cmd, hdr.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
          kColor);
  barrier(cmd, msDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
          VK_IMAGE_LAYOUT_UNDEFINED,
          VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
  VkRenderingAttachmentInfo c{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  c.imageView = msaa > 1 ? msColor.view : hdrTop;
  c.imageLayout = kColor;
  c.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  c.storeOp = msaa > 1 ? VK_ATTACHMENT_STORE_OP_DONT_CARE
                       : VK_ATTACHMENT_STORE_OP_STORE;
  if (msaa > 1) {
    c.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
    c.resolveImageView = hdrTop;
    c.resolveImageLayout = kColor;
  }
  VkRenderingAttachmentInfo d{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  d.imageView = msDepth.view;
  d.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  d.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  d.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
  // The depth is kept too, one sample of each point.
  barrier(cmd, flatDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
          VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
  if (msaa > 1) {
    d.resolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
    d.resolveImageView = flatDepth.view;
    d.resolveImageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  } else {
    d.imageView = flatDepth.view;
    d.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  }
  d.clearValue.depthStencil = {0.0F, 0};
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
  ri.renderArea.extent = {static_cast<uint32_t>(drawW),
                          static_cast<uint32_t>(drawH)};
  ri.layerCount = 1;
  ri.colorAttachmentCount = 1;
  ri.pColorAttachments = &c;
  ri.pDepthAttachment = &d;
  vkCmdBeginRendering(cmd, &ri);
  view(cmd, drawW, drawH, true);
  const VkDescriptorSet sets[2] = {sceneSet[slot], texs[whiteTex].paint};
  const Push none{-1, -1, 0, 0, {}, {}, {}};
  const auto plain = [&] {
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 2, sets, 0, nullptr);
    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(none), &none);
  };
  drawList(cmd, slot, -1, false, views[mainLook], [&] {
    mark(cmd);
    plain();
    // Close grass stands three times as thick as the blades asked for would
    // over the whole circle; the tufts carry on to twice its size.
    drawGrass(cmd, sc, {sc.grassRadius * 0.55F, 0, side}, seen);
    drawGrass(cmd, sc, {sc.grassRadius * 2.2F, sc.grassRadius * 0.55F, side}, seen);
    mark(cmd);
  });
  drawMirrors(cmd, slot, seen, true);
  plain();
  mark(cmd);
  if (apart) {
    const int allH = driftHigh(height), allW = std::max(width * allH / height, 1);
    const auto wide = static_cast<float>(allW), high = static_cast<float>(allH);
    const Push from{-1, -1, 2, 0, {static_cast<float>(driftW) / wide, static_cast<float>(driftH) / high, (static_cast<float>(driftW) - 0.52F) / wide, (static_cast<float>(driftH) - 0.52F) / high}, {}, {}};  // 0.52: lastOf() in modern_tone.frag
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 1, 1, &driftSet, 0, nullptr);
    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(from), &from);
  }
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, apart ? pSkyFrom : pSky);
  vkCmdDraw(cmd, 3, 1, 0, 0);
  drawList(cmd, slot, -1, true, views[mainLook]);
  mark(cmd);
  vkCmdEndRendering(cmd);
  // Which way moving bodies went, where one sees them. Everything else stands
  // still: how far that went follows from the camera alone.
  if (follow && !aside) {
    barrier(cmd, flatDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    barrier(cmd, ways.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, kColor);
    VkRenderingAttachmentInfo to{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}, deep{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    to.imageView = ways.view, to.imageLayout = kColor;
    to.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, to.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    deep.imageView = flatDepth.view, deep.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    deep.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, deep.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    ri.pColorAttachments = &to, ri.pDepthAttachment = &deep;
    vkCmdBeginRendering(cmd, &ri);
    view(cmd, drawW, drawH, true);
    if (standardCorners && msaa > 1) {
      // The depth is that of each dot's first sample. Drawn so that this one
      // lies in the middle of the dot, every dot with a body's depth gets its
      // way, also on the rim.
      const float x = msaa == 2 ? 0.75F : msaa == 4 ? 0.375F : 0.5625F, y = msaa == 2 ? 0.75F : msaa == 4 ? 0.125F : 0.3125F;
      const VkViewport v{0.5F - x, static_cast<float>(drawH) + 0.5F - y, static_cast<float>(drawW), -static_cast<float>(drawH), 0, 1};
      vkCmdSetViewport(cmd, 0, 1, &v);
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pWays);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, wayLayout, 0, 1, &sceneSet[slot], 0, nullptr);
    std::map<std::pair<int, int>, Stood> now_;
    std::map<int, int> many;
    for (const Draw& q : draws)
      if (q.skin >= 0 && groups[q.instances].list.size() == 1) now_[{q.mesh, many[q.mesh]++}] = {q.skin, groups[q.instances].list[0]};
    // Whose joints are whose: the same mesh, the same turn, and not far off.
    std::map<size_t, const Stood*> was;
    many.clear();
    for (size_t k = 0; k < draws.size(); k++) {
      const Draw& q = draws[k];
      if (q.skin < 0 || groups[q.instances].list.size() != 1) continue;
      const auto it = stood.find({q.mesh, many[q.mesh]++});
      if (it == stood.end() || static_cast<size_t>(it->second.skin + 1) * 16 > stoodJoints.size()) continue;
      const auto place = [](const Instance& at, const float* joint) {
        V3 p;
        float* to_[3] = {&p.x, &p.y, &p.z};
        for (int r = 0; r < 3; r++) *to_[r] = at.rows[r * 4] * joint[12] + at.rows[r * 4 + 1] * joint[13] + at.rows[r * 4 + 2] * joint[14] + at.rows[r * 4 + 3];
        return p;
      };
      const V3 off = sub(place(groups[q.instances].list[0], &joints[static_cast<size_t>(q.skin) * 16]), place(it->second.at, &stoodJoints[static_cast<size_t>(it->second.skin) * 16]));
      if (dot(off, off) < 4) was[k] = &it->second;
    }
    Went w{};
    w.shift[0] = 2 * shift[0] / static_cast<float>(drawW), w.shift[1] = -2 * shift[1] / static_cast<float>(drawH);
    w.view = lastStraight;
    for (const Mover& q : movers) {
      const auto it = was.find(q.draw);
      if (it == was.end()) continue;
      w.skin = draws[q.draw].skin, w.was = nowJoints + it->second->skin;
      std::memcpy(w.rows, it->second->at.rows, sizeof w.rows);
      vkCmdPushConstants(cmd, wayLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof w, &w);
      const Mesh& m = meshes[static_cast<size_t>(q.mesh)];
      const VkBuffer bufs[2] = {blocks[static_cast<size_t>(m.v.block)].buffer, streams[slot].buf.buffer};
      const VkDeviceSize offs[2] = {m.v.at, q.at * sizeof(Instance)};
      vkCmdBindVertexBuffers(cmd, 0, 2, bufs, offs);
      vkCmdBindIndexBuffer(cmd, blocks[static_cast<size_t>(m.i.block)].buffer, m.i.at, VK_INDEX_TYPE_UINT32);
      vkCmdDrawIndexed(cmd, m.count, 1, 0, 0, 0);
    }
    vkCmdEndRendering(cmd);
    barrier(cmd, ways.image, VK_IMAGE_ASPECT_COLOR_BIT, kColor, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    stood = std::move(now_), stoodJoints = joints;
  } else if (!aside) {
    stood.clear(), stoodJoints.clear();
  }
  if (!aside) lastStraight = straight;
  mark(cmd);

  // --- glow and tone mapping, into the engine's frame
  barrier(cmd, flatDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
          VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
  barrier(cmd, hdr.image, VK_IMAGE_ASPECT_COLOR_BIT, kColor,
          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
  blitMips(cmd, hdr.image, drawW, drawH, hdrMips);
  FinishBlock f{};
  f.how[0] = eyes(sc, slot) * (1 - 0.05F * blue);
  if (sc.adjust > 0) {
    const auto level = static_cast<uint32_t>(hdrMips - 1);
    tinyW[slot] = std::max(drawW >> level, 1), tinyH[slot] = std::max(drawH >> level, 1);
    if (const int need = tinyW[slot] * tinyH[slot] * 8; need > tinyRoom[slot]) {
      if (tinyBuf[slot].buffer) vkDestroyBuffer(device(), tinyBuf[slot].buffer, nullptr), vkFreeMemory(device(), tinyBuf[slot].memory, nullptr);
      tinyBuf[slot] = hostBuf(static_cast<VkDeviceSize>(need), VK_BUFFER_USAGE_TRANSFER_DST_BIT), tinyRoom[slot] = need;
    }
    barrier(cmd, hdr.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, level, 1);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
    c.imageExtent = {static_cast<uint32_t>(tinyW[slot]), static_cast<uint32_t>(tinyH[slot]), 1};
    vkCmdCopyImageToBuffer(cmd, hdr.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, tinyBuf[slot].buffer, 1, &c);
    barrier(cmd, hdr.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, level, 1);
    VkMemoryBarrier2 m{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    m.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT, m.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    m.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT, m.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo d2{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d2.memoryBarrierCount = 1, d2.pMemoryBarriers = &m;
    vkCmdPipelineBarrier2(cmd, &d2);
  }
  M4 before;       // from this picture to the last
  bool follows = false;
  {
    // Where everything was on the last picture; after a leap to elsewhere, or
    // while time stands still, nothing has moved.
    static M4 lastView;
    static V3 lastEye{1e9F, 0, 0};
    static float lastTime = 0;
    const float passed = sc.time - lastTime, went = std::hypot(eye.x - lastEye.x, eye.y - lastEye.y, eye.z - lastEye.z);
    follows = passed >= 0 && passed < 0.25F && went < 4;
    before = mul(lastView, inverse(straight));
    const bool goes = sc.motion > 0 && passed > 0 && follows;
    if (goes) f.before = before;
    // The shutter stays open as long at any number of pictures a second.
    f.how[1] = goes ? std::min(sc.motion, 1.0F) * std::min(1.0F, 0.016F / passed) : 0.0F;
    lastView = straight, lastEye = eye, lastTime = sc.time;
  }
  f.how[2] = std::fmod(sc.time, 628.3F), f.how[3] = std::clamp(sc.heat, 0.0F, 1.0F);
  f.more[0] = std::clamp(sc.bounce, 0.0F, 1.0F);
  f.more[1] = nearAt / (std::hypot(sc.player[0] - eye.x, sc.player[1] + 1 - eye.y, sc.player[2] - eye.z) + 1.3F);
  f.more[3] = aspect;
  f.lens[0] = tanY * aspect, f.lens[1] = tanY, f.lens[2] = nearAt, f.lens[3] = steady ? 1.0F : 0.0F;
  {
    std::vector<std::pair<float, std::array<float, 4>>> near;
    for (size_t k = 0; k + 3 < sc.hot.size(); k += 4) {
      const float p[4] = {sc.hot[k], sc.hot[k + 1], sc.hot[k + 2], 1};
      float at[4] = {0, 0, 0, 0};
      for (int r = 0; r < 4; r++)
        for (int e = 0; e < 4; e++) at[r] += b.viewProj.m[e * 4 + r] * p[e];
      if (at[3] < 0.3F || at[3] > 40) continue;
      near.push_back({at[3], {at[0] / at[3] * 0.5F + 0.5F, 0.5F - at[1] / at[3] * 0.5F, sc.hot[k + 3] / at[3] / tanY * 0.5F, nearAt / at[3]}});
    }
    std::sort(near.begin(), near.end());
    const size_t many = std::min<size_t>(near.size(), 8);
    for (size_t k = 0; k < many; k++) std::copy(near[k].second.begin(), near[k].second.end(), f.hot[k]);
    f.more[2] = static_cast<float>(many);
  }
  std::memcpy(finishBuf[slot].map, &f, sizeof f);
  const auto stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
  const float* extra = nullptr;
  uint32_t extraSize = 32;
  auto fullScreen = [&](VkPipeline p, VkDescriptorSet from, const float* four) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, toneLayout, 0,
                            1, &from, 0, nullptr);
    // Four numbers: the sizes. The first passes take more: `extra`.
    vkCmdPushConstants(cmd, toneLayout, stages, 0, 16, four);
    if (extra) vkCmdPushConstants(cmd, toneLayout, stages, 16, extraSize, extra);
    vkCmdDraw(cmd, 3, 1, 0, 0);
  };
  auto into = [&](Img& im, int w, int h, VkPipeline p, VkDescriptorSet from,
                  const float* four) {
    barrier(cmd, im.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, kColor);
    VkRenderingAttachmentInfo to{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    to.imageView = im.view;
    to.imageLayout = kColor;
    to.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    to.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo pass{VK_STRUCTURE_TYPE_RENDERING_INFO};
    pass.renderArea.extent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h)};
    pass.layerCount = 1;
    pass.colorAttachmentCount = 1;
    pass.pColorAttachments = &to;
    vkCmdBeginRendering(cmd, &pass);
    view(cmd, w, h, true);
    fullScreen(p, from, four);
    vkCmdEndRendering(cmd);
    barrier(cmd, im.image, VK_IMAGE_ASPECT_COLOR_BIT, kColor,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  };
  const float sizes[4] = {static_cast<float>(drawW), static_cast<float>(drawH),
                          static_cast<float>(width), static_cast<float>(height)};
  const VkDescriptorSet others[2] = {pairSet, finishSet[slot]};
  static VkImage bouncedNew = VK_NULL_HANDLE, airyNew = VK_NULL_HANDLE;
  // Shade in corners and rays of sunlight, at half the size.
  float sunU = 0.5F, sunV = 0.5F, sunThere = 0;
  {
    // Where the sun stands on the picture, and how much of it to show there.
    const float to[3] = {disc.x, disc.y, disc.z};
    float at[4] = {0, 0, 0, 0};
    for (int k = 0; k < 4; k++)
      for (int e = 0; e < 3; e++) at[k] += b.viewProj.m[e * 4 + k] * to[e];
    float rays = 0, u = 0, v = 0;
    if (at[3] > 0.05F && isDay && sc.clouds < 1) {
      u = at[0] / at[3] * 0.5F + 0.5F, v = 0.5F - at[1] / at[3] * 0.5F;
      const float off = std::max({-u, u - 1, -v, v - 1, 0.0F});
      rays = sc.rays * (1 - sc.clouds) * std::clamp(1 - off / 0.45F, 0.0F, 1.0F);
    }
    sunU = u, sunV = v;
    sunThere = at[3] > 0.05F && isDay && std::max({-u, u - 1, -v, v - 1}) < 0 ? 1 - std::min(sc.clouds, 1.0F) : 0.0F;
    const int fourthW = std::clamp(drawW / 4, 1, std::max(width / 4, 1)), fourthH = std::clamp(drawH / 4, 1, std::max(height / 4, 1));
    static const bool full = std::getenv("TYRA_PC_CORNERS_FULL") != nullptr;  // to compare
    const float lens[12] = {tanY * aspect, tanY, nearAt, std::clamp(sc.corners, 0.0F, 1.0F), u, v, rays, std::clamp(sc.beams, 0.0F, 4.0F),
                            full || sc.without & 8 ? 1e9F : 12.0F, static_cast<float>(fourthW), static_cast<float>(fourthH), 0};
    const int halfW = std::max(width / 2, 1), halfH = std::max(height / 2, 1);
    const int partW = std::clamp(drawW / 2, 1, halfW), partH = std::clamp(drawH / 2, 1, halfH);
    into(fewer, fourthW, fourthH, pFewer, depthSet, sizes);
    extra = lens, extraSize = sizeof lens;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, airLayout, 1, 1, &sceneSet[slot], 0, nullptr);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, airLayout, 2, 1, &fewerSet, 0, nullptr);
    into(corner, partW, partH, pCorner, depthSet, sizes);
    const auto unread = [&](Img& im, VkImage& was) {  // read by nobody, but it must be readable
      if (was != im.image) barrier(cmd, im.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    };
    if (lens[7] > 0) into(airy, fourthW, fourthH, pAir, depthSet, sizes);
    else unread(airy, airyNew);
    airyNew = airy.image;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, toneLayout, 1, 2, others, 0, nullptr);
    into(soft, partW, partH, pSoften, cornerSet, sizes);
    extra = nullptr;
    into(glowed, fourthW, fourthH, pGlow, toneSet, sizes);
    if (f.more[0] > 0) into(bounced, fourthW, fourthH, pBounce, toneSet, sizes);
    else unread(bounced, bouncedNew);
    bouncedNew = bounced.image;
  }
  // Low sun colours the rays most.
  const float strong = 0.16F + 0.30F * std::clamp(1 - disc.y * 1.6F, 0.0F, 1.0F);
  float finish[24] = {std::clamp(sc.corners, 0.0F, 1.0F), 1, std::clamp(sc.ink, 0.0F, 1.0F), sunU,
                      now.light[0] * strong, now.light[1] * strong, now.light[2] * strong, sunV};
  std::memcpy(finish + 8, sc.grade, sizeof sc.grade);
  finish[20] = nearAt / std::max(sc.focus, 0.1F), finish[21] = std::clamp(sc.blur, 0.0F, 1.0F);
  finish[22] = std::clamp(sc.flare, 0.0F, 1.0F) * sunThere, finish[23] = 1 / aspect;
  extra = finish, extraSize = sizeof finish;
  if (scale < 1.0F) {
    into(small, drawW, drawH, pToneSmall, toneSet, sizes);
    extra = nullptr;
    if (steady) {
      float more[20];
      std::memcpy(more, before.m, 64);
      const float rest[4] = {shift[0], shift[1], keptThere && follows ? 1.0F : 0.0F, 0};
      std::memcpy(more + 16, rest, sizeof rest);
      const int past = keptNow;
      keptNow ^= 1;
      if (!keptThere)  // read by nobody, but it must be readable
        barrier(cmd, kept[past].image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, toneLayout, 1, 1, &pastSet[past], 0, nullptr);
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, toneLayout, 2, 1, &finishSet[slot], 0, nullptr);
      extra = more, extraSize = sizeof more;
      into(kept[keptNow], width, height, pSteady, smallSet, sizes);
      extra = nullptr;
    } else {
      into(big, width, height, pUpscale, smallSet, sizes);
    }
    cmd = framePass();
    const float sharp = steady ? 0.0F : 0.35F;  // 0 is the most
    extra = &sharp, extraSize = sizeof sharp;
    fullScreen(pSharpen, steady ? keptSet[keptNow] : bigSet, sizes);
  } else {
    cmd = framePass();
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, toneLayout, 1, 2, others, 0, nullptr);
    fullScreen(pTone, toneSet, sizes);
  }
  keptThere = steady;
  if (sc.between && !aside) keepPlain(slot, drawW, drawH, straight, follows), cmd = framePass();
  else if (!aside) plainThere = false;
  mark(cmd);
  if (!screenList.empty()) {
    Stream& t = screenBuf[slot];
    if (screenList.size() > t.room) {
      if (t.buf.buffer) {
        vkDestroyBuffer(device(), t.buf.buffer, nullptr);
        vkFreeMemory(device(), t.buf.memory, nullptr);
      }
      t.room = screenList.size() * 2;
      t.buf = hostBuf(t.room * sizeof(ScreenVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    }
    std::memcpy(t.buf.map, screenList.data(), screenList.size() * sizeof(ScreenVertex));
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pScreen);
    const VkDeviceSize zero = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &t.buf.buffer, &zero);
    // framePass() leaves a viewport with y up or down to the backend; the
    // screen sets its own, y down.
    view(cmd, width, height, false);
    const float map[4] = {2.0F / static_cast<float>(width), 2.0F / static_cast<float>(height), -1, -1};
    vkCmdPushConstants(cmd, toneLayout, stages, 0, 16, map);
    size_t pictures = 0;
    for (const ScreenBatch& b : screenBatches) {
      if (b.page < -1) {  // it may be another image with every frame
        const Tex& t2 = texs[static_cast<size_t>(-2 - b.page)];
        if (!t2.img.image) continue;
        if (pictures == pictureSets[slot].size()) pictureSets[slot].push_back(newSet(texLayout));
        const VkDescriptorSet set = pictureSets[slot][pictures++];
        bindImage(set, 0, toneSampler, t2.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, toneLayout, 0, 1, &set, 0, nullptr);
        vkCmdDraw(cmd, b.count, 1, b.first, 0);
        continue;
      }
      const int tex = b.page < 0 ? whiteTex : fontPages[static_cast<size_t>(b.page)].texture;
      const auto [set, fresh] = screenSets.try_emplace(tex);  // font pages: never let go of
      if (fresh) {
        set->second = newSet(texLayout);
        bindImage(set->second, 0, toneSampler, texs[static_cast<size_t>(tex)].img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      }
      vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, toneLayout, 0, 1, &set->second, 0, nullptr);
      vkCmdDraw(cmd, b.count, 1, b.first, 0);
    }
    view(cmd, width, height, true);
    screenList.clear(), screenBatches.clear();
  }
  counted.cardMs = shown.cardMs, counted.frameMs = shown.frameMs, counted.processorMs = shown.processorMs;
  counted.betweenMs = shown.betweenMs;
  std::copy(shown.steps, shown.steps + Stats::kSteps, counted.steps);
  shown = counted;
  draws.clear();
  hiding.clear();
  joints.clear();
  nextPicture();
}

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
