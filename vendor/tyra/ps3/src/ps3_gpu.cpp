/*
# TyraX PS3 target - screen, programs, textures and per-frame vertex memory
# on the RSX (docs/ps3-target.md).
# Licensed under Apache License 2.0
*/

#include "ps3_gpu.hpp"

#include <malloc.h>
#include <ppu-asm.h>
#include <sysutil/sysutil.h>
#include <sysutil/video.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <sys/systime.h>
#include <unordered_map>
#include <vector>

namespace TyraPs3 {
namespace {

// The joints of a hundred people, drawn into the picture and three shadows,
// are more than 1 MB of commands; a full buffer makes the processor wait.
constexpr u32 kCommandBytes = 4 * 1024 * 1024;
constexpr u32 kStreamAt = kCommandBytes + 1024 * 1024;
// Main memory the GPU may read: the command buffer, then the vertex stream,
// one half for each frame in flight. A heavier frame gets more, see stream().
constexpr u32 kSharedBytes = 8 * 1024 * 1024;
constexpr u32 kStreamBytes = (kSharedBytes - kStreamAt) / 2;
constexpr u8 kFrameLabel = 64;  // 0-63 are the system's

gcmContextData* context = nullptr;
u8* streamBase = nullptr;
u32 streamUsed = 0;
size_t moreAt = 0;  // of what a frame needs beyond that: which piece, and how far
u32 moreUsed = 0;
u32 frame = 0;

Surface screens[2];
Surface smooth;  // smoothEdges(): two samples a pixel; width 0 = off
int back = 0;
bool shownOne = false;
float aspect = 16.0F / 9.0F;
bool keepRunning = true;

void onSystem(u64 status, u64, void*) {
  if (status == SYSUTIL_EXIT_GAME) keepRunning = false;
}

volatile u32* frameLabel() {
  return reinterpret_cast<volatile u32*>(gcmGetLabelAddress(kFrameLabel));
}

void waitForFrame(u32 number) {
  while (static_cast<s32>(*frameLabel() - number) < 0) usleep(50);
}

void openVideo() {
  static const u32 modes[] = {VIDEO_RESOLUTION_720, VIDEO_RESOLUTION_480,
                              VIDEO_RESOLUTION_576};
  for (u32 mode : modes) {
    if (videoGetResolutionAvailability(VIDEO_PRIMARY, mode, VIDEO_ASPECT_AUTO,
                                       0) != 1)
      continue;
    videoResolution size;
    if (videoGetResolution(mode, &size) != 0) continue;
    videoConfiguration config;
    std::memset(&config, 0, sizeof(config));
    config.resolution = mode;
    config.format = VIDEO_BUFFER_FORMAT_XRGB;
    config.aspect = VIDEO_ASPECT_AUTO;
    config.pitch = size.width * 4;
    if (videoConfigure(VIDEO_PRIMARY, &config, nullptr, 0) != 0) continue;
    videoState state;
    if (videoGetState(VIDEO_PRIMARY, 0, &state) == 0)
      aspect = state.displayMode.aspect == VIDEO_ASPECT_4_3 ? 4.0F / 3.0F
                                                            : 16.0F / 9.0F;
    for (Surface& s : screens) {
      s.width = size.width;
      s.height = size.height;
    }
    return;
  }
  std::printf("TyraX PS3: no usable video mode\n");
  std::exit(1);
}

int log2of(int v) {
  int n = 0;
  while ((1 << n) < v) n++;
  return n;
}

// RGBA bytes to the big-endian A8R8G8B8 word the RSX reads.
u32 argb(const u8* p) {
  return (static_cast<u32>(p[3]) << 24) | (static_cast<u32>(p[0]) << 16) |
         (static_cast<u32>(p[1]) << 8) | p[2];
}

}  // namespace

// Bit-interleaved (Morton) order, x first; the longer side's extra bits
// follow on top. The RSX's own layout for power-of-two textures.
u32 swizzled(u32 x, u32 y, int bitsX, int bitsY) {
  u32 out = 0;
  int at = 0;
  for (int i = 0; i < bitsX || i < bitsY; i++) {
    if (i < bitsX) out |= ((x >> i) & 1) << at++;
    if (i < bitsY) out |= ((y >> i) & 1) << at++;
  }
  return out;
}

gcmContextData* gpu() { return context; }
int screenWidth() { return screens[0].width; }
int screenHeight() { return screens[0].height; }
float screenAspect() { return aspect; }
const Surface& backBuffer() { return smooth.width ? smooth : screens[back]; }
const Surface& nextShown() { return screens[back]; }
const Surface* frontBuffer() { return shownOne ? &screens[back ^ 1] : nullptr; }

bool running() {
  sysUtilCheckCallback();
  return keepRunning;
}

namespace {
// The orders to the chip are written into pieces, one after the other and then
// round again. The system's own way of doing that looks at where the chip is
// reading to know whether a piece is free, and is wrong while the chip is away
// at orders it was called to (ps3_orders.hpp): then it writes over orders that
// were still to be read. So every piece starts by saying that the
// one before it is done.
constexpr u32 kPieceBytes = 128 * 1024, kPieces = kCommandBytes / kPieceBytes - 1;  // the first is the system's
constexpr u8 kPieceLabel = kFrameLabel + 1;
u32 pieceCount = 0;  // pieces begun
s32 nextPiece(gcmContextData* g, u32) {
  volatile u32* done = reinterpret_cast<volatile u32*>(gcmGetLabelAddress(kPieceLabel));
  u32* to = reinterpret_cast<u32*>(streamBase - kStreamAt + kPieceBytes * (1 + pieceCount % kPieces));
  const u32 number = ++pieceCount;
  u32 offset = 0;
  rsxAddressToOffset(to, &offset);
  *g->current = 0x20000000 | offset;  // a jump; `end` keeps room for it
  gcmControlRegister* control = gcmGetControlRegister();
  // Free once the piece that followed it the last time round has begun.
  if (number > kPieces) {
    u32 here = 0;
    rsxAddressToOffset(g->current, &here);
    asm volatile("sync");
    control->put = here;
    while (static_cast<s32>(*done - (number - kPieces + 1)) < 0) usleep(30);
  }
  to[0] = 1 << 18 | 0x64, to[1] = kPieceLabel * 16;  // the chip writes `number` as soon as it gets here
  to[2] = 1 << 18 | 0x6C, to[3] = number;
  asm volatile("sync");
  g->begin = to, g->current = to + 4, g->end = to + kPieceBytes / 4 - 1;
  u32 now = 0;
  rsxAddressToOffset(g->current, &now);
  control->put = now;
  return 0;
}
}  // namespace

namespace {
// A stretch of memory that is shared out in pieces.
struct Block {
  u8* base;
  u32 size, offset;
  std::map<u32, u32> open;  // where nothing is yet, and how much
};
u8* takeFrom(Block& b, u32 bytes) {
  for (auto it = b.open.begin(); it != b.open.end(); ++it) {
    if (it->second < bytes) continue;
    const u32 at = it->first, left = it->second - bytes;
    b.open.erase(it);
    if (left) b.open[at + bytes] = left;
    return b.base + at;
  }
  return nullptr;
}
void putBack(Block& b, const void* p, u32 bytes) {
  auto at = b.open.emplace(static_cast<u32>(static_cast<const u8*>(p) - b.base), bytes).first;
  const auto next = std::next(at);
  if (next != b.open.end() && at->first + at->second == next->first) at->second += next->second, b.open.erase(next);
  if (at == b.open.begin()) return;
  const auto before = std::prev(at);
  if (before->first + before->second == at->first) before->second += at->second, b.open.erase(at);
}
// The chip's own memory. The kit's rsxMemalign keeps its list of what is free
// inside that memory, and the main processor reads there at some 16 MB a second:
// so all of it is taken once, and who has what is written down here.
Block card = {nullptr, 0, 0, {}};
u32 cardFull = ~0U;  // so much was asked for in vain, and nothing has come back since
std::unordered_map<void*, u32> fixedRooms;
u8* takeCard(u32 bytes) {
  if (!card.base) {
    gcmConfiguration has;
    gcmGetConfiguration(&has);
    u32 all = has.localSize & ~127U;
    while (all && !(card.base = static_cast<u8*>(rsxMemalign(128, all)))) all -= 4096;
    if (!card.base) return nullptr;
    rsxAddressToOffset(card.base, &card.offset);
    card.size = all, card.open = {{0, all}};
  }
  if (bytes >= cardFull) return nullptr;
  u8* p = takeFrom(card, bytes);
  if (!p) cardFull = bytes;
  return p;
}
void putBackCard(void* p, u32 bytes) { putBack(card, p, bytes), cardFull = ~0U; }
}  // namespace

void* cardRoom(u32 bytes) {
  bytes = (bytes + 127) & ~127U;
  void* p = takeCard(bytes);
  if (p) fixedRooms[p] = bytes;
  return p;
}
void freeCardRoom(void* p) {
  const auto it = fixedRooms.find(p);
  if (it == fixedRooms.end()) return;
  putBackCard(p, it->second), fixedRooms.erase(it);
}

void openScreen() {
  if (context) return;
  // What a picture gives back it wants again in the next one: asking the system
  // each time takes longer than anything it is needed for.
  mallopt(M_TRIM_THRESHOLD, 64 * 1024 * 1024);
  void* shared = memalign(1024 * 1024, kSharedBytes);
  if (!shared || rsxInit(&context, kCommandBytes, kSharedBytes, shared) != 0) {
    std::printf("TyraX PS3: the graphics chip did not start\n");
    std::exit(1);
  }
  streamBase = static_cast<u8*>(shared) + kStreamAt;
  *reinterpret_cast<volatile u32*>(gcmGetLabelAddress(kPieceLabel)) = 0;
  context->callback = reinterpret_cast<gcmContextCallback>(__get_opd32(nextPiece));
  openVideo();
  sysUtilRegisterCallback(0, onSystem, nullptr);
  gcmSetFlipMode(GCM_FLIP_VSYNC);

  const int w = screens[0].width, h = screens[0].height;
  const u32 pitch = w * 4;
  void* depth = cardRoom(pitch * h);
  u32 depthOffset = 0;
  rsxAddressToOffset(depth, &depthOffset);
  for (int i = 0; i < 2; i++) {
    void* color = cardRoom(pitch * h);
    std::memset(color, 0, pitch * h);
    rsxAddressToOffset(color, &screens[i].colorOffset);
    screens[i].depthOffset = depthOffset;
    screens[i].colorPitch = screens[i].depthPitch = pitch;
    gcmSetDisplayBuffer(i, screens[i].colorOffset, pitch, w, h);
  }
  gcmResetFlipStatus();
  *frameLabel() = 0;
  std::printf("TyraX PS3: screen %dx%d\n", w, h);
}

bool smoothEdges() {
  if (smooth.width) return true;
  const Surface& one = screens[0];
  const u32 pitch = one.width * 2 * 4, bytes = pitch * one.height;
  void* color = cardRoom(bytes);
  void* depth = color ? cardRoom(bytes) : nullptr;
  if (!depth) {
    if (color) freeCardRoom(color);
    return false;
  }
  rsxAddressToOffset(color, &smooth.colorOffset);
  rsxAddressToOffset(depth, &smooth.depthOffset);
  smooth.colorPitch = smooth.depthPitch = pitch;
  smooth.width = one.width;
  smooth.height = one.height;
  smooth.samples = 2;
  return true;
}

void setSurface(const Surface& s) {
  gcmSurface sf;
  std::memset(&sf, 0, sizeof(sf));
  sf.colorFormat = s.wide ? GCM_SURFACE_F_W16Z16Y16X16 : GCM_SURFACE_A8R8G8B8;
  sf.colorTarget = GCM_SURFACE_TARGET_0;
  for (int i = 0; i < 4; i++) {
    sf.colorLocation[i] = GCM_LOCATION_RSX;
    sf.colorPitch[i] = 64;
  }
  sf.colorOffset[0] = s.colorOffset;
  sf.colorPitch[0] = s.colorPitch;
  sf.depthFormat = GCM_SURFACE_ZETA_Z24S8;
  sf.depthLocation = GCM_LOCATION_RSX;
  sf.depthOffset = s.depthOffset;
  sf.depthPitch = s.depthPitch;
  sf.type = GCM_SURFACE_TYPE_LINEAR;
  sf.antiAlias = s.samples == 2 ? GCM_SURFACE_DIAGONAL_CENTERED_2
                                : GCM_SURFACE_CENTER_1;
  sf.width = s.width;
  sf.height = s.height;
  rsxSetSurface(context, &sf);
  rsxSetAntialiasingControl(context, s.samples == 2 ? GCM_TRUE : GCM_FALSE,
                            GCM_FALSE, GCM_FALSE, 0xFFFF);
  setWindow(s, -1);
}

void setWindow(const Surface& s, int half) {
  // GL's conventions: x and y -1..1 with y up, depth -1..1 into 0..1.
  const float scale[4] = {s.width * 0.5F, s.height * -0.5F, 0.5F, 0.0F};
  const int halfH = s.height / 2;
  const int shift = half < 0 ? 0 : half == 0 ? -(s.height / 4) : s.height / 4;
  const float offset[4] = {s.width * 0.5F, s.height * 0.5F + shift, 0.5F, 0.0F};
  rsxSetViewport(context, 0, 0, s.width, s.height, 0.0F, 1.0F, scale, offset);
  if (half < 0)
    rsxSetScissor(context, 0, 0, s.width, s.height);
  else
    rsxSetScissor(context, 0, half == 0 ? 0 : halfH, s.width,
                  half == 0 ? halfH : s.height - halfH);
  for (int i = 0; i < 8; i++)
    rsxSetViewportClip(context, i, s.width, s.height);
}

void clearSurface(float r, float g, float b, float a, bool color, bool depth,
                  bool stencil, u32 stencilMask) {
  auto byte = [](float v) {
    return static_cast<u32>(v < 0.0F ? 0.0F : v > 255.0F ? 255.0F : v);
  };
  rsxSetColorMask(context, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G |
                               GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
  rsxSetDepthWriteEnable(context, GCM_TRUE);
  rsxSetStencilMask(context, stencilMask);
  rsxSetClearColor(context, (byte(a) << 24) | (byte(r) << 16) |
                                (byte(g) << 8) | byte(b));
  rsxSetClearDepthStencil(context, 0xffffff00);
  u32 what = 0;
  if (color) what |= GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A;
  if (depth) what |= GCM_CLEAR_Z;
  if (stencil) what |= GCM_CLEAR_S;
  rsxClearSurface(context, what);
}

void beginScreen(float r, float g, float b) {
  setSurface(backBuffer());
  rsxSetZMinMaxControl(context, GCM_FALSE, GCM_TRUE, GCM_FALSE);
  rsxSetUserClipPlaneControl(
      context, GCM_USER_CLIP_PLANE_DISABLE, GCM_USER_CLIP_PLANE_DISABLE,
      GCM_USER_CLIP_PLANE_DISABLE, GCM_USER_CLIP_PLANE_DISABLE,
      GCM_USER_CLIP_PLANE_DISABLE, GCM_USER_CLIP_PLANE_DISABLE);
  rsxSetShadeModel(context, GCM_SHADE_MODEL_SMOOTH);
  rsxSetCullFaceEnable(context, GCM_FALSE);
  rsxSetColorMaskMrt(context, 0);
  clearSurface(r, g, b, 255.0F, true, true, true, 0xFF);
}

namespace {
u64 waitTicks = 0, waitLast = 0;
// Two time stamps a frame, for the last four frames.
u32 stampOf(u32 of, int end) { return 128 + (of & 3) * 2 + end; }
double cardLast = 0;
}
double waitedLast() {
  return static_cast<double>(waitLast) / static_cast<double>(sysGetTimebaseFrequency());
}
double cardTime() { return cardLast; }
double waited() {
  return static_cast<double>(waitTicks) / static_cast<double>(sysGetTimebaseFrequency());
}

namespace {
// TYRA_PS3_FPS=1: how many pictures a second reach the TV, top right. Small
// boxes cleared to one colour, so it costs next to nothing, needs no letters
// of the engine's and is the same in both looks.
void showCounter() {
  static const char* wish = std::getenv("TYRA_PS3_FPS");
  if (!wish || *wish != '1') return;
  static u64 from = sysGetSystemTime();
  static u32 since = 0, fps = 0;
  since++;
  const u64 now = sysGetSystemTime();
  if (now - from >= 500000) {
    fps = static_cast<u32>(since * 1000000.0 / static_cast<double>(now - from) + 0.5);
    from = now, since = 0;
  }
  // Three dots wide and five high, a row in an octal digit, the top one first.
  static const u16 digits[10] = {075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717};
  static const u16 word[3] = {074744, 075744, 074717};  // F P S
  u16 signs[8];
  int n = 0;
  const u32 shown = fps > 999 ? 999 : fps;
  if (shown >= 100) signs[n++] = digits[shown / 100];
  if (shown >= 10) signs[n++] = digits[shown / 10 % 10];
  signs[n++] = digits[shown % 10], signs[n++] = 0;
  for (u16 w : word) signs[n++] = w;

  const Surface& s = screens[back];
  setSurface(s);
  const int dot = s.height >= 1080 ? 6 : s.height >= 720 ? 4 : 2;
  const int wide = (n * 4 - 1) * dot, left = s.width - s.width / 40 - wide, top = s.height / 24;
  const auto box = [&](int x, int y, int w, int h) {
    rsxSetScissor(context, static_cast<u16>(x), static_cast<u16>(y), static_cast<u16>(w), static_cast<u16>(h));
    rsxClearSurface(context, GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A);
  };
  rsxSetColorMask(context, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
  rsxSetClearColor(context, 0xFF101418);
  box(left - 2 * dot, top - 2 * dot, wide + 4 * dot, 9 * dot);
  rsxSetClearColor(context, shown >= 30 ? 0xFF7CF29A : 0xFFFFB04A);  // green, or orange below 30
  for (int k = 0; k < n; k++)
    for (int row = 0; row < 5; row++) {
      const int dots = signs[k] >> (12 - 3 * row) & 7;
      for (int x = 0; x < 3; x++) {
        int run = 0;
        while (x + run < 3 && (dots >> (2 - x - run) & 1)) run++;
        if (run) box(left + (k * 4 + x) * dot, top + row * dot, run * dot, dot);
        x += run;
      }
    }
  setSurface(s);
}
}  // namespace

void present() {
  showCounter();
  doingNow = "showing the picture";
  // The flip before this one must have reached the TV: its buffer is the one
  // the next frame draws into.
  const u64 from = __builtin_ppc_get_timebase();
  if (shownOne)
    while (gcmGetFlipStatus() != 0) usleep(200);
  gcmResetFlipStatus();
  shownOne = true;

  rsxSetTimeStamp(context, stampOf(frame, 1));
  rsxSetWriteBackendLabel(context, kFrameLabel, ++frame);
  // Hand over what is written so far first: gcmSetFlip moves the graphics
  // chip's stop mark on by its own size alone, which is past the end of the
  // commands when some of them were not handed over yet.
  rsxFlushBuffer(context);
  gcmSetFlip(context, back);
  rsxFlushBuffer(context);
  gcmSetWaitFlip(context);
  rsxSetTimeStamp(context, stampOf(frame, 0));
  back ^= 1;

  // The half of the stream the next frame fills was read by the frame
  // before this one.
  if (frame >= 2) waitForFrame(frame - 1);
  waitLast = __builtin_ppc_get_timebase() - from;
  waitTicks += waitLast;
  if (frame >= 3) {  // the frame that label stood for; its stamps are in, in ns
    const u64 a = gcmGetTimeStamp(stampOf(frame - 2, 0)), b = gcmGetTimeStamp(stampOf(frame - 2, 1));
    if (b > a && b - a < 10000000000ULL) cardLast = static_cast<double>(b - a) / 1e9;
  }
  streamUsed = 0, moreAt = 0, moreUsed = 0;
  doingNow = "the game";
}

void finish() {
  static u32 reference = 1;
  rsxFinish(context, reference++);
}

void grabFrame(u8* rgba) {
  finish();
  const Surface& s = screens[back ^ 1];
  gcmConfiguration chip;
  gcmGetConfiguration(&chip);
  const u8* from = static_cast<const u8*>(chip.localAddress) + s.colorOffset;
  std::vector<u32> row(static_cast<size_t>(s.width));
  for (int y = 0; y < s.height; y++) {
    std::memcpy(row.data(), from + static_cast<size_t>(y) * s.colorPitch, row.size() * 4);
    for (const u32 c : row) {
      *rgba++ = static_cast<u8>(c >> 16), *rgba++ = static_cast<u8>(c >> 8);
      *rgba++ = static_cast<u8>(c), *rgba++ = 255;
    }
  }
}

namespace {
// What a frame needs beyond its fixed part. Taken once and kept, so a game
// pays for its own heaviest frame and nothing is asked for while it is calm.
constexpr u32 kMoreBytes = 2 * 1024 * 1024, kMoreMost = 32 * 1024 * 1024;
struct More {
  u8* base;
  u32 size, offset;
};
std::vector<More> more[2];  // a row for each of the two frames
u32 moreBytes = 0;

bool addMore(std::vector<More>& row, u32 bytes) {
  const u32 size = bytes > kMoreBytes ? (bytes + 1024 * 1024 - 1) & ~(1024U * 1024 - 1) : kMoreBytes;
  if (moreBytes + size > kMoreMost) return false;
  void* base = memalign(1024 * 1024, size);
  u32 io = 0;
  if (!base) return false;
  if (gcmMapMainMemory(base, size, &io) != 0) {
    std::free(base);
    return false;
  }
  moreBytes += size;
  row.push_back({static_cast<u8*>(base), size, io});
  return true;
}
}  // namespace

void* stream(u32 bytes, u32* offset) {
  bytes = (bytes + 127) & ~127U;
  if (streamUsed + bytes <= kStreamBytes) {
    u8* at = streamBase + (frame & 1) * kStreamBytes + streamUsed;
    streamUsed += bytes;
    rsxAddressToOffset(at, offset);
    return at;
  }
  std::vector<More>& row = more[frame & 1];
  while (moreAt < row.size() && moreUsed + bytes > row[moreAt].size) moreAt++, moreUsed = 0;
  if (moreAt == row.size() && !addMore(row, bytes)) {
    static bool said = false;
    if (!said) std::printf("TyraX PS3: no room for more vertices in one frame (%u KB, on top of %u)\n", bytes >> 10, static_cast<unsigned>((kStreamBytes + moreBytes) >> 10));
    said = true;
    return nullptr;
  }
  const More& m = row[moreAt];
  *offset = m.offset + moreUsed;
  u8* at = m.base + moreUsed;
  moreUsed += bytes;
  return at;
}

void* streamAt(u32 offset) {
  for (const auto& row : more)
    for (const More& m : row)
      if (offset - m.offset < m.size) return m.base + (offset - m.offset);
  static u32 first = 0;
  if (!first) rsxAddressToOffset(streamBase, &first);
  return streamBase + (offset - first);
}

// --- room() ---
namespace {
// Main memory is handed to the GPU in pieces of a megabyte, so it is taken in
// blocks and shared out from them. Small ones: a block goes back to the program
// only when nothing is left in it.
constexpr u32 kBlock = 2 * 1024 * 1024, kMegabyte = 1024 * 1024;
#ifndef TYRA_PS3_SHARED_MB
#define TYRA_PS3_SHARED_MB 88
#endif
std::vector<Block> blocks;
std::unordered_map<void*, u32> given;  // how large each piece is
u32 usedCard = 0, usedMain = 0, blockBytes = 0;
bool inMain(const void* p) {
  for (const Block& b : blocks)
    if (p >= b.base && p < b.base + b.size) return true;
  return false;
}
void* fromMain(u32 bytes, u32* offset) {
  for (int again = 0; again < 2; again++) {
    for (Block& b : blocks)
      if (u8* p = takeFrom(b, bytes)) {
        *offset = (b.offset + static_cast<u32>(p - b.base)) | 0x80000000U;
        return p;
      }
    u32 size = bytes > kBlock ? (bytes + kMegabyte - 1) & ~(kMegabyte - 1) : kBlock;
    if (blockBytes + size > TYRA_PS3_SHARED_MB * kMegabyte) return nullptr;
    void* base = memalign(kMegabyte, size);
    // Nearly full, there may still be half a block in a row.
    if (!base && size == kBlock && bytes <= kMegabyte) size = kMegabyte, base = memalign(kMegabyte, size);
    u32 io = 0;
    if (!base) return nullptr;
    if (gcmMapMainMemory(base, size, &io) != 0) {
      std::free(base);
      return nullptr;
    }
    blockBytes += size;
    blocks.push_back({static_cast<u8*>(base), size, io, {{0, size}}});
  }
  return nullptr;
}
}  // namespace

void* room(u32 bytes, u32* offset, bool main) {
  bytes = (bytes + 127) & ~127U;
  void* p = main ? fromMain(bytes, offset) : nullptr;
  if (!p) {
    p = takeCard(bytes);
    if (p) rsxAddressToOffset(p, offset), usedCard += bytes;
    else if (!main) p = fromMain(bytes, offset);
  }
  if (!p) return nullptr;
  if (*offset >> 31) usedMain += bytes;
  given[p] = bytes;
  return p;
}
// A block with nothing left in it goes back to the program, if the others have
// as much room again: handing one over makes the chip wait, so not to and fro.
static void giveBack() {
  for (size_t k = 0; k < blocks.size(); k++) {
    const Block& b = blocks[k];
    if (b.open.size() != 1 || b.open.begin()->second != b.size) continue;
    u32 other = 0;
    for (const Block& c : blocks)
      if (&c != &b)
        for (const auto& [at, bytes] : c.open) other += bytes;
    if (other < kBlock / 4 || gcmUnmapEaIoAddress(b.base) != 0) continue;
    std::free(b.base), blockBytes -= b.size;
    blocks.erase(blocks.begin() + static_cast<std::ptrdiff_t>(k));
    return;
  }
}
void freeRoom(void* p) {
  const auto it = given.find(p);
  if (it == given.end()) return freeCardRoom(p);
  const u32 bytes = it->second;
  given.erase(it);
  if (!inMain(p)) {
    usedCard -= bytes;
    putBackCard(p, bytes);
    return;
  }
  usedMain -= bytes;
  for (Block& b : blocks) {
    if (p < b.base || p >= b.base + b.size) continue;
    putBack(b, p, bytes);
    giveBack();
    return;
  }
}
void* betterRoom(const void* p, u32* offset, bool stays) {
  const auto it = given.find(const_cast<void*>(p));
  if (it == given.end() || !inMain(p)) return nullptr;
  const u32 bytes = it->second;
  void* to = nullptr;
  if (!stays) {
    // Some stays free there for what comes next: a jump brings a lot at once.
    constexpr u32 kSpare = 4 * kMegabyte;
    u8* spare = takeCard(kSpare);
    if (!spare) return nullptr;
    to = takeCard(bytes);
    putBackCard(spare, kSpare);
    if (!to) return nullptr;
    rsxAddressToOffset(to, offset), usedCard += bytes;
  } else {
    for (Block& b : blocks) {
      if (p >= b.base && p < b.base + b.size) return nullptr;
      if (!(to = takeFrom(b, bytes))) continue;
      *offset = (b.offset + static_cast<u32>(static_cast<u8*>(to) - b.base)) | 0x80000000U, usedMain += bytes;
      break;
    }
    if (!to) return nullptr;
  }
  std::memcpy(to, p, bytes);
  given[to] = bytes;
  return to;
}
u32 roomBytes(const void* p) {
  const auto it = given.find(const_cast<void*>(p));
  return it == given.end() ? 0 : it->second;
}
void roomUsed(float* card, float* main, float* held) {
  if (held) *held = static_cast<float>(blockBytes) / kMegabyte;
  *card = static_cast<float>(usedCard) / kMegabyte, *main = static_cast<float>(usedMain) / kMegabyte;
}

void Program::load(const u8* vpo, const u8* fpo) {
  vp = reinterpret_cast<const rsxVertexProgram*>(vpo);
  fp = reinterpret_cast<const rsxFragmentProgram*>(fpo);
  u32 size = 0;
  rsxVertexProgramGetUCode(vp, &vpCode, &size);
  void* code = nullptr;
  rsxFragmentProgramGetUCode(fp, &code, &size);
  void* placed = cardRoom(size);
  std::memcpy(placed, code, size);
  rsxAddressToOffset(placed, &fpOffset);
}

void Program::use() const {
  rsxLoadVertexProgram(context, vp, vpCode);
  rsxLoadFragmentProgramLocation(context, fp, fpOffset, GCM_LOCATION_RSX);
}

const rsxProgramConst* Program::uniform(const char* name) const {
  return rsxVertexProgramGetConst(vp, name);
}

void Program::set(const rsxProgramConst* uniform, const float* values) const {
  if (uniform) rsxSetVertexProgramParameter(context, vp, uniform, values);
}

void bindVec4(int attribute, u32 offset, u32 stride) {
  rsxBindVertexArrayAttrib(context, attribute, 0, offset, stride, 4,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_CELL);
}

void unbind(int attribute) {
  rsxBindVertexArrayAttrib(context, attribute, 0, 0, 0, 0,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
}

namespace {
// How many bytes a dot really needs, without losing anything: 1 if it is all
// white and only more or less solid, 2 if there is only red and green.
u32 bytesNeeded(const u8* rgba, size_t dots) {
  bool white = true, two = true;
  for (size_t k = 0; k < dots && (white || two); k++, rgba += 4) {
    white = white && (rgba[0] & rgba[1] & rgba[2]) == 255;
    two = two && !rgba[2] && rgba[3] == 255;
  }
  return white ? 1 : two ? 2 : 4;
}
}  // namespace

bool makeTexture(TextureImage& out, const u8* rgba, int width, int height,
                 bool mipmaps) {
  const int bitsX = log2of(width), bitsY = log2of(height);
  out.linear = (1 << bitsX) != width || (1 << bitsY) != height;
  out.width = width;
  out.height = height;
  out.levels = 1;
  const u32 each = out.linear || width < 64 || height < 64 ? 4 : bytesNeeded(rgba, static_cast<size_t>(width) * height);
  out.format = each == 1 ? GCM_TEXTURE_FORMAT_B8 : each == 2 ? GCM_TEXTURE_FORMAT_G8B8 : 0;
  out.lone = each == 1;
  if (mipmaps && !out.linear) out.levels = 1 + (bitsX > bitsY ? bitsX : bitsY);

  u32 texels = 0;
  for (int l = 0; l < out.levels; l++) {
    const int w = width >> l, h = height >> l;
    texels += (w ? w : 1) * (h ? h : 1);
  }
  out.memory = room(texels * each, &out.offset);
  if (!out.memory) {
    std::printf("TyraX PS3: out of graphics memory for a %dx%d texture\n",
                width, height);
    return false;
  }

  u8* to = static_cast<u8*>(out.memory);
  std::vector<u8> level, smaller;
  const u8* from = rgba;
  int w = width, h = height;
  for (int l = 0; l < out.levels; l++) {
    const int bx = log2of(w), by = log2of(h);
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        const u8* dot = from + (static_cast<size_t>(y) * w + x) * 4;
        const u32 at = out.linear ? static_cast<u32>(y * w + x) : swizzled(x, y, bx, by);
        if (each == 4) reinterpret_cast<u32*>(to)[at] = argb(dot);
        else if (each == 2) reinterpret_cast<u16*>(to)[at] = static_cast<u16>(dot[1] << 8 | dot[0]);
        else to[at] = dot[3];
      }
    to += static_cast<u32>(w * h) * each;
    if (l + 1 == out.levels) break;
    const int nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;
    smaller.resize(static_cast<size_t>(nw) * nh * 4);
    for (int y = 0; y < nh; y++)
      for (int x = 0; x < nw; x++) {
        const int x0 = w > 1 ? x * 2 : 0, x1 = w > 1 ? x0 + 1 : 0;
        const int y0 = h > 1 ? y * 2 : 0, y1 = h > 1 ? y0 + 1 : 0;
        for (int c = 0; c < 4; c++)
          smaller[(static_cast<size_t>(y) * nw + x) * 4 + c] = static_cast<u8>(
              (from[(y0 * w + x0) * 4 + c] + from[(y0 * w + x1) * 4 + c] +
               from[(y1 * w + x0) * 4 + c] + from[(y1 * w + x1) * 4 + c] + 2) /
              4);
      }
    level.swap(smaller);
    from = level.data();
    w = nw;
    h = nh;
  }
  return true;
}

bool makePacked(TextureImage& out, const u8* blocks, int width, int height, int levels, bool soft) {
  out = {};
  const u32 each = soft ? 16 : 8;
  const bool even = 1 << log2of(width) == width && 1 << log2of(height) == height;
  // Other sizes lie in rows, as wide as the first picture's all the way down.
  out.linear = !even;
  if (!even) levels = 1;
  u32 bytes = 0;
  for (int l = 0, w = width, h = height; l < levels; l++, w = w > 1 ? w / 2 : 1, h = h > 1 ? h / 2 : 1)
    bytes += static_cast<u32>((w + 3) / 4) * static_cast<u32>((h + 3) / 4) * each;
  out.width = width, out.height = height, out.levels = levels;
  out.pitch = even ? 0 : static_cast<u32>((width + 3) / 4) * each;
  out.format = soft ? GCM_TEXTURE_FORMAT_DXT45 : GCM_TEXTURE_FORMAT_DXT1;
  out.memory = room(bytes, &out.offset);
  if (!out.memory) {
    std::printf("TyraX PS3: out of graphics memory for a packed %dx%d texture\n", width, height);
    return false;
  }
  std::memcpy(out.memory, blocks, bytes);
  return true;
}

void freeTexture(TextureImage& t) {
  if (!t.memory) return;
  finish();  // the GPU may still be reading it
  freeRoom(t.memory);
  t.memory = nullptr;
}

void bindTexture(int unit, const TextureImage& t, bool clampS, bool clampT,
                 bool nearest) {
  gcmTexture tex;
  std::memset(&tex, 0, sizeof(tex));
  tex.format = (t.format ? t.format : GCM_TEXTURE_FORMAT_A8R8G8B8) |
               (t.linear ? GCM_TEXTURE_FORMAT_LIN : GCM_TEXTURE_FORMAT_SWZ);
  tex.mipmap = t.levels;
  tex.dimension = GCM_TEXTURE_DIMS_2D;
  tex.cubemap = GCM_FALSE;
  tex.remap =
      (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_B_SHIFT) |
      (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_G_SHIFT) |
      (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_R_SHIFT) |
      (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_A_SHIFT) |
      (GCM_TEXTURE_REMAP_COLOR_B << GCM_TEXTURE_REMAP_COLOR_B_SHIFT) |
      (GCM_TEXTURE_REMAP_COLOR_G << GCM_TEXTURE_REMAP_COLOR_G_SHIFT) |
      (GCM_TEXTURE_REMAP_COLOR_R << GCM_TEXTURE_REMAP_COLOR_R_SHIFT) |
      (GCM_TEXTURE_REMAP_COLOR_A << GCM_TEXTURE_REMAP_COLOR_A_SHIFT);
  constexpr u32 kColors = 0xFF;  // the lower half of a remap: where each comes from
  if (t.lone)
    tex.remap = (tex.remap & kColors & ~(3U << GCM_TEXTURE_REMAP_COLOR_A_SHIFT)) | GCM_TEXTURE_REMAP_COLOR_B << GCM_TEXTURE_REMAP_COLOR_A_SHIFT |
                GCM_TEXTURE_REMAP_TYPE_ONE << GCM_TEXTURE_REMAP_TYPE_B_SHIFT | GCM_TEXTURE_REMAP_TYPE_ONE << GCM_TEXTURE_REMAP_TYPE_G_SHIFT |
                GCM_TEXTURE_REMAP_TYPE_ONE << GCM_TEXTURE_REMAP_TYPE_R_SHIFT | GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_A_SHIFT;
  else if (t.format == GCM_TEXTURE_FORMAT_G8B8)
    tex.remap = (tex.remap & kColors & ~(3U << GCM_TEXTURE_REMAP_COLOR_R_SHIFT)) | GCM_TEXTURE_REMAP_COLOR_B << GCM_TEXTURE_REMAP_COLOR_R_SHIFT |
                GCM_TEXTURE_REMAP_TYPE_ZERO << GCM_TEXTURE_REMAP_TYPE_B_SHIFT | GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_G_SHIFT |
                GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_R_SHIFT | GCM_TEXTURE_REMAP_TYPE_ONE << GCM_TEXTURE_REMAP_TYPE_A_SHIFT;
  tex.width = t.width;
  tex.height = t.height;
  tex.depth = 1;
  tex.location = locationOf(t.offset);
  tex.pitch = !t.linear ? 0 : t.pitch ? t.pitch : t.width * 4;
  tex.offset = placeOf(t.offset);
  rsxLoadTexture(context, unit, &tex);
  rsxTextureControl(context, unit, GCM_TRUE, 0 << 8, (t.levels - 1) << 8,
                    t.levels > 1 ? GCM_TEXTURE_MAX_ANISO_4
                                 : GCM_TEXTURE_MAX_ANISO_1);
  const u8 mag = nearest ? GCM_TEXTURE_NEAREST : GCM_TEXTURE_LINEAR;
  rsxTextureFilter(context, unit, 0,
                   t.levels > 1 ? GCM_TEXTURE_LINEAR_MIPMAP_LINEAR : mag, mag,
                   GCM_TEXTURE_CONVOLUTION_QUINCUNX);
  auto wrap = [](bool clamp) -> u8 {
    return clamp ? GCM_TEXTURE_CLAMP_TO_EDGE : GCM_TEXTURE_REPEAT;
  };
  rsxTextureWrapMode(context, unit, wrap(clampS), wrap(clampT),
                     GCM_TEXTURE_CLAMP_TO_EDGE, 0,
                     t.compare ? GCM_TEXTURE_ZFUNC_GEQUAL : GCM_TEXTURE_ZFUNC_LESS, 0);
}

}  // namespace TyraPs3
