/*
# Omni Engine's PS3 party: the cube winds up, bursts into confetti, and
# fireworks go up behind it, over and over (docs/ps3-target.md).
# Licensed under Apache License 2.0
#
# Cross: burst (or bring the cube back). Circle: a firework. Left stick:
# turn the cube. Start: end.
*/

#include <io/pad.h>
#include <sys/process.h>
#include <sys/systime.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "ps3_gpu.hpp"
#include "ps3_sound.hpp"

SYS_PROCESS_PARAM(1001, 0x100000);

extern "C" {
extern const u8 ps3_bag_lit_vpo[], ps3_bag_color_vpo[], ps3_textured_fpo[],
    ps3_plain_fpo[], omni_rgba[];
#define SOUND(name) extern const u8 sound_##name[], sound_##name##_end[];
SOUND(chime) SOUND(burst) SOUND(launch) SOUND(boom_a) SOUND(boom_b)
SOUND(boom_c) SOUND(twinkle)
#undef SOUND
}

using namespace TyraPs3;

namespace {

constexpr float kPi = 3.14159265F;

// ---- small maths -----------------------------------------------------------

struct V3 {
  float x = 0, y = 0, z = 0;
};
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }

struct Matrix {
  float m[16];
};
Matrix operator*(const Matrix& a, const Matrix& b) {
  Matrix r;
  for (int y = 0; y < 4; y++)
    for (int x = 0; x < 4; x++) {
      float s = 0.0F;
      for (int k = 0; k < 4; k++) s += a.m[y * 4 + k] * b.m[k * 4 + x];
      r.m[y * 4 + x] = s;
    }
  return r;
}
Matrix turnX(float a) {
  const float c = cosf(a), s = sinf(a);
  return {{1, 0, 0, 0, 0, c, -s, 0, 0, s, c, 0, 0, 0, 0, 1}};
}
Matrix turnY(float a) {
  const float c = cosf(a), s = sinf(a);
  return {{c, 0, s, 0, 0, 1, 0, 0, -s, 0, c, 0, 0, 0, 0, 1}};
}
Matrix scaled(float s) {
  return {{s, 0, 0, 0, 0, s, 0, 0, 0, 0, s, 0, 0, 0, 0, 1}};
}
const Matrix kIdentity = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
V3 turned(const Matrix& a, V3 v) {
  return {a.m[0] * v.x + a.m[1] * v.y + a.m[2] * v.z,
          a.m[4] * v.x + a.m[5] * v.y + a.m[6] * v.z,
          a.m[8] * v.x + a.m[9] * v.y + a.m[10] * v.z};
}

u32 seed = 0x1234567;
float random01() {
  seed ^= seed << 13;
  seed ^= seed >> 17;
  seed ^= seed << 5;
  return (seed & 0xFFFFFF) / 16777216.0F;
}
float between(float a, float b) { return a + (b - a) * random01(); }
V3 onSphere() {
  const float z = between(-1, 1), a = between(0, 2 * kPi);
  const float r = sqrtf(1.0F - z * z);
  return {r * cosf(a), r * sinf(a), z};
}

// ---- sound -----------------------------------------------------------------

struct Voice {
  const s16* at = nullptr;
  const s16* end = nullptr;
  float left = 0, right = 0;
};
constexpr int kVoices = 24;
Voice voices[kVoices];
// One writer (the game) and one reader (the sound thread) share this queue.
struct Request {
  const u8 *from, *to;
  float volume, pan;
};
Request requests[32];
volatile u32 asked = 0, taken = 0;

void play(const u8* from, const u8* to, float volume, float pan) {
  if (asked - taken >= 32) return;
  requests[asked % 32] = {from, to, volume, pan};
  __sync_synchronize();
  asked = asked + 1;
}

void mix(float* out, u32 frames) {
  while (taken != asked) {
    __sync_synchronize();
    const Request& r = requests[taken % 32];
    for (Voice& v : voices)
      if (!v.at) {
        const float angle = (r.pan * 0.5F + 0.5F) * kPi * 0.5F;
        v.left = r.volume * cosf(angle);
        v.right = r.volume * sinf(angle);
        v.end = reinterpret_cast<const s16*>(r.to);
        v.at = reinterpret_cast<const s16*>(r.from);
        break;
      }
    taken = taken + 1;
  }
  std::memset(out, 0, frames * 2 * sizeof(float));
  for (Voice& v : voices) {
    if (!v.at) continue;
    for (u32 i = 0; i < frames && v.at < v.end; i++, v.at++) {
      const float s = *v.at * (1.0F / 32768.0F);
      out[i * 2] += s * v.left;
      out[i * 2 + 1] += s * v.right;
    }
    if (v.at >= v.end) v.at = nullptr;
  }
  // Three booms at once stay under full scale, softly.
  for (u32 i = 0; i < frames * 2; i++) {
    const float x = out[i];
    const float size = x < 0 ? -x : x;
    if (size > 0.5F) out[i] = (x < 0 ? -1 : 1) * (1.0F - 0.25F / size);
  }
}

#define PLAY(name, volume, pan) play(sound_##name, sound_##name##_end, volume, pan)

// ---- the pieces ------------------------------------------------------------

struct Paper {  // confetti
  V3 at, speed;
  float turn[2], spin[2];
  float size, shade[3], life;
};
struct Spark {
  V3 at, before, speed;
  float color[3], life, full, twinkle;
};
struct Rocket {
  V3 at, speed;
  float fuse, trail;
  int kind;
};

std::vector<Paper> papers;
std::vector<Spark> sparks;
std::vector<Rocket> rockets;
constexpr size_t kMostSparks = 6000;

const float kColors[6][3] = {{98, 240, 110},  {255, 170, 64}, {84, 142, 255},
                             {255, 96, 150},  {255, 226, 92}, {80, 224, 214}};

void burstCube(const Matrix& model) {
  PLAY(burst, 1.8F, 0.0F);
  PLAY(twinkle, 1.3F, 0.3F);
  for (int i = 0; i < 1800; i++) {
    // Somewhere on the cube's skin, thrown outwards.
    V3 p = {between(-1, 1), between(-1, 1), between(-1, 1)};
    const int face = static_cast<int>(random01() * 6) % 6;
    (&p.x)[face / 2] = face & 1 ? 1.0F : -1.0F;
    p = turned(model, p);
    Paper c;
    c.at = p;
    c.speed = p * between(1.5F, 6.5F) + onSphere() * between(0.2F, 2.0F) +
              V3{0, between(1.5F, 5.0F), 0};
    for (int k = 0; k < 2; k++) {
      c.turn[k] = between(0, 2 * kPi);
      c.spin[k] = between(-9, 9);
    }
    c.size = between(0.035F, 0.075F);
    const float* shade = kColors[static_cast<int>(random01() * 6) % 6];
    for (int k = 0; k < 3; k++) c.shade[k] = shade[k];
    c.life = between(5.0F, 8.0F);
    papers.push_back(c);
  }
}

void launch() {
  if (rockets.size() > 12) return;
  Rocket r;
  r.at = {between(-9, 9), -7.0F, between(-14, -9)};
  r.fuse = between(1.0F, 1.35F);
  const float high = between(1.5F, 5.0F);
  r.speed = {between(-0.8F, 0.8F),
             (high - r.at.y + 0.5F * 5.0F * r.fuse * r.fuse) / r.fuse, 0};
  r.trail = 0;
  r.kind = static_cast<int>(random01() * 3) % 3;
  rockets.push_back(r);
  PLAY(launch, 1.2F, r.at.x / 10.0F);
}

void addSpark(V3 at, V3 speed, const float* color, float life, float twinkle) {
  if (sparks.size() >= kMostSparks) return;
  sparks.push_back({at, at, speed, {color[0], color[1], color[2]}, life, life,
                    twinkle});
}

void open(const Rocket& r) {
  const float pan = r.at.x / 10.0F;
  if (r.kind == 0) PLAY(boom_a, 1.7F, pan);
  if (r.kind == 1) PLAY(boom_b, 1.7F, pan);
  if (r.kind == 2) PLAY(boom_c, 1.7F, pan);
  const int hue = static_cast<int>(random01() * 6) % 6;
  const float* a = kColors[hue];
  const float* b = kColors[(hue + 2) % 6];
  static const float gold[3] = {255, 190, 96};
  if (r.kind == 0) {  // a round flower, two colours
    for (int i = 0; i < 420; i++)
      addSpark(r.at, onSphere() * (i % 3 ? between(5.2F, 5.8F) : between(2.4F, 3.0F)),
               i % 3 ? a : b, between(1.3F, 1.9F), 0);
  } else if (r.kind == 1) {  // a willow: gold, slow to fall, glittering
    for (int i = 0; i < 380; i++)
      addSpark(r.at, onSphere() * between(1.0F, 5.0F), gold, between(2.0F, 3.0F), 1);
  } else {  // a ring round a soft heart
    const Matrix tilt = turnX(between(-0.7F, 0.7F)) * turnY(between(-0.7F, 0.7F));
    for (int i = 0; i < 160; i++) {
      const float t = 2 * kPi * i / 160;
      addSpark(r.at, turned(tilt, {6.0F * cosf(t), 6.0F * sinf(t), 0}), a, 1.7F, 0);
    }
    for (int i = 0; i < 200; i++)
      addSpark(r.at, onSphere() * between(0.6F, 2.8F), b, between(1.2F, 2.0F), 0.4F);
  }
}

void move(float dt) {
  size_t keep = 0;
  for (Paper& c : papers) {
    c.life -= dt;
    if (c.life <= 0 || c.at.y < -7) continue;
    const float drag = 1.0F - fminf(1.0F, 1.9F * dt);
    c.speed = c.speed * drag;
    c.speed.y -= 2.6F * dt;
    // Paper slides sideways as it turns.
    c.speed.x += sinf(c.turn[0]) * 2.2F * dt;
    c.speed.z += cosf(c.turn[1]) * 2.2F * dt;
    c.at = c.at + c.speed * dt;
    for (int k = 0; k < 2; k++) c.turn[k] += c.spin[k] * dt;
    papers[keep++] = c;
  }
  papers.resize(keep);

  keep = 0;
  for (Rocket& r : rockets) {
    r.fuse -= dt;
    if (r.fuse <= 0) {
      open(r);
      continue;
    }
    r.speed.y -= 5.0F * dt;
    r.at = r.at + r.speed * dt;
    r.trail += dt * 90;
    static const float ember[3] = {255, 180, 110};
    for (; r.trail > 1; r.trail -= 1)
      addSpark(r.at, onSphere() * 0.35F, ember, between(0.25F, 0.55F), 0.5F);
    rockets[keep++] = r;
  }
  rockets.resize(keep);

  keep = 0;
  for (Spark& s : sparks) {
    s.life -= dt;
    if (s.life <= 0) continue;
    s.before = s.at;
    s.speed = s.speed * (1.0F - fminf(1.0F, 1.5F * dt));
    s.speed.y -= 1.7F * dt;
    s.at = s.at + s.speed * dt;
    sparks[keep++] = s;
  }
  sparks.resize(keep);
}

// ---- drawing ---------------------------------------------------------------

struct Vertex {
  float pos[4], color[4], uv[4];
};

Program lit, glow, plain;
TextureImage logo, dot;
Matrix viewProj;

void frameUniforms(const Program& p, const Matrix& model) {
  const float scale[4] = {1, 1, 0, 0}, fog[4] = {0, -1, 0, 0},
              fogColor[4] = {0, 0, 0, 0};
  p.use();
  p.set(p.uniform("uModel"), model.m);
  p.set(p.uniform("uViewProj"), viewProj.m);
  p.set(p.uniform("uScale"), scale);
  p.set(p.uniform("uFog"), fog);
  p.set(p.uniform("uFogColor"), fogColor);
}

void draw(u32 offset, u32 count, int second) {
  bindVec4(GCM_VERTEX_ATTRIB_POS, offset, sizeof(Vertex));
  bindVec4(second, offset + 16, sizeof(Vertex));
  unbind(second == GCM_VERTEX_ATTRIB_NORMAL ? GCM_VERTEX_ATTRIB_COLOR0
                                            : GCM_VERTEX_ATTRIB_NORMAL);
  bindVec4(GCM_VERTEX_ATTRIB_TEX0, offset + 32, sizeof(Vertex));
  rsxInvalidateVertexCache(gpu());
  rsxDrawVertexArray(gpu(), GCM_TYPE_TRIANGLES, 0, count);
}

Vertex vertex(V3 p, const float* rgb, float bright, float alpha, float u,
              float v) {
  return {{p.x, p.y, p.z, 1},
          {rgb[0] * bright, rgb[1] * bright, rgb[2] * bright, alpha},
          {u, v, 1, 0}};
}

void quad(Vertex*& out, V3 p, V3 a, V3 b, const float* rgb, float bright,
          float alpha) {
  const Vertex c[4] = {vertex(p + a * -1 + b * -1, rgb, bright, alpha, 0, 0),
                       vertex(p + a + b * -1, rgb, bright, alpha, 1, 0),
                       vertex(p + a + b, rgb, bright, alpha, 1, 1),
                       vertex(p + a * -1 + b, rgb, bright, alpha, 0, 1)};
  *out++ = c[0]; *out++ = c[1]; *out++ = c[2];
  *out++ = c[0]; *out++ = c[2]; *out++ = c[3];
}

void drawSky() {
  // Two bands of night, far behind everything.
  static const float top[3] = {6, 8, 26}, low[3] = {34, 30, 74};
  u32 offset = 0;
  auto* v = static_cast<Vertex*>(stream(6 * sizeof(Vertex), &offset));
  if (!v) return;
  const float w = 60, h = 30, z = -45;
  v[0] = vertex({-w, -h, z}, low, 1, 128, 0, 0);
  v[1] = vertex({w, -h, z}, low, 1, 128, 0, 0);
  v[2] = vertex({w, h, z}, top, 1, 128, 0, 0);
  v[3] = v[0];
  v[4] = v[2];
  v[5] = vertex({-w, h, z}, top, 1, 128, 0, 0);
  frameUniforms(plain, kIdentity);
  draw(offset, 6, GCM_VERTEX_ATTRIB_COLOR0);
}

void drawCube(const Matrix& model) {
  u32 offset = 0;
  auto* out = static_cast<Vertex*>(stream(36 * sizeof(Vertex), &offset));
  if (!out) return;
  static const float corner[6][2] = {{-1, -1}, {1, -1}, {1, 1},
                                     {-1, -1}, {1, 1},  {-1, 1}};
  for (int axis = 0; axis < 3; axis++)
    for (int side = -1; side <= 1; side += 2)
      for (const auto& c : corner) {
        Vertex o;
        std::memset(&o, 0, sizeof(o));
        o.pos[axis] = o.color[axis] = static_cast<float>(side);  // the normal
        o.pos[(axis + 1) % 3] = c[0];
        o.pos[(axis + 2) % 3] = c[1];
        o.uv[0] = c[0] * 0.5F + 0.5F;
        o.uv[1] = 0.5F - c[1] * 0.5F;
        o.uv[2] = 1.0F;
        *out++ = o;
      }
  const float dirs[3][4] = {{0.45F, 0, 0, 0}, {0.6F, 0, 0, 0}, {0.65F, 0, 0, 0}};
  const float cols[4][4] = {{112, 106, 96, 0}, {0, 0, 0, 0}, {0, 0, 0, 0},
                            {34, 36, 44, 0}};
  frameUniforms(lit, model);
  char name[24];
  for (int i = 0; i < 3; i++) {
    snprintf(name, sizeof(name), "uLightDirs[%d]", i);
    lit.set(lit.uniform(name), dirs[i]);
  }
  for (int i = 0; i < 4; i++) {
    snprintf(name, sizeof(name), "uLightCols[%d]", i);
    lit.set(lit.uniform(name), cols[i]);
  }
  bindTexture(0, logo, true, true);
  draw(offset, 36, GCM_VERTEX_ATTRIB_NORMAL);
}

void drawPapers() {
  if (papers.empty()) return;
  u32 offset = 0;
  auto* start = static_cast<Vertex*>(
      stream(papers.size() * 6 * sizeof(Vertex), &offset));
  if (!start) return;
  Vertex* out = start;
  for (const Paper& c : papers) {
    const float ca = cosf(c.turn[0]), sa = sinf(c.turn[0]);
    const float cb = cosf(c.turn[1]), sb = sinf(c.turn[1]);
    const V3 a = {ca, 0, -sa}, b = {sa * sb, cb, ca * sb};
    // Lit from both sides, like paper: bright when it faces the light.
    const V3 n = {sa * cb, -sb, ca * cb};
    const float facing = std::fabs(n.x * 0.45F + n.y * 0.6F + n.z * 0.65F);
    const float bright = 0.42F + 0.75F * facing;
    const float fade = fminf(1.0F, c.life);
    float rgb[3];
    for (int k = 0; k < 3; k++) rgb[k] = fminf(255.0F, c.shade[k] * bright);
    quad(out, c.at, a * (c.size * 1.5F), b * c.size, rgb, 1.0F, 128 * fade);
  }
  frameUniforms(plain, kIdentity);
  draw(offset, out - start, GCM_VERTEX_ATTRIB_COLOR0);
}

void drawSparks(float now) {
  static V3 stars[160];
  static bool made = false;
  if (!made)
    for (V3& s : stars) s = {between(-26, 26), between(-6, 16), -40};
  made = true;
  u32 offset = 0;
  const size_t most = 160 + sparks.size() + rockets.size();
  auto* start =
      static_cast<Vertex*>(stream(most * 6 * sizeof(Vertex), &offset));
  if (!start) return;
  Vertex* out = start;
  static const float white[3] = {210, 220, 255};
  int i = 0;
  for (const V3& s : stars) {
    const float w = 0.55F + 0.45F * sinf(now * (1.0F + (i % 7) * 0.3F) + i);
    const float size = 0.06F + (i % 5) * 0.025F;
    quad(out, s, {size, 0, 0}, {0, size, 0}, white, 0.7F * w, 128);
    i++;
  }
  for (const Spark& s : sparks) {
    const float age = s.life / s.full;
    float bright = age < 0.6F ? age / 0.6F : 1.0F;
    if (s.twinkle > 0)
      bright *= 1.0F - s.twinkle * 0.7F * random01();
    // Stretched along its flight, so fast sparks leave streaks.
    V3 d = s.speed;
    const float speed = sqrtf(d.x * d.x + d.y * d.y) + 0.001F;
    const V3 along = {d.x / speed, d.y / speed, 0};
    const V3 across = {-along.y, along.x, 0};
    const float width = 0.085F, length = width + fminf(0.5F, speed * 0.05F);
    quad(out, s.at, along * length, across * width, s.color, bright * 1.6F, 128);
  }
  static const float head[3] = {255, 230, 190};
  for (const Rocket& r : rockets)
    quad(out, r.at, {0.16F, 0, 0}, {0, 0.16F, 0}, head, 1.0F, 128);
  frameUniforms(glow, kIdentity);
  bindTexture(0, dot, true, true);
  draw(offset, out - start, GCM_VERTEX_ATTRIB_COLOR0);
}

void makeDot() {
  std::vector<u8> px(64 * 64 * 4);
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      const float dx = (x - 31.5F) / 31.5F, dy = (y - 31.5F) / 31.5F;
      const float r = sqrtf(dx * dx + dy * dy);
      float v = r < 1 ? (1 - r) * (1 - r) : 0;
      v = fminf(1.0F, v * 1.5F);
      u8* p = &px[(y * 64 + x) * 4];
      p[0] = p[1] = p[2] = static_cast<u8>(v * 255);
      p[3] = 255;
    }
  makeTexture(dot, px.data(), 64, 64, true);
}

}  // namespace

int main() {
  std::printf("Omni on PS3: party\n");
  openScreen();
  ioPadInit(7);
  const bool sound = openSound(mix);
  std::printf("sound %s\n", sound ? "on" : "off");

  lit.load(ps3_bag_lit_vpo, ps3_textured_fpo);
  glow.load(ps3_bag_color_vpo, ps3_textured_fpo);
  plain.load(ps3_bag_color_vpo, ps3_plain_fpo);
  makeTexture(logo, omni_rgba, 256, 256, true);
  makeDot();
  papers.reserve(4000);
  sparks.reserve(kMostSparks);

  // Eye 7 units back. The bag programs negate z (Tyra's depth falls away from
  // the eye), so this projection's z row carries the other sign.
  const float f = 1.0F / tanf(0.42F), zn = 0.5F, zf = 80.0F, back = 7.0F;
  const float pa = (zf + zn) / (zf - zn), pb = 2.0F * zf * zn / (zf - zn);
  viewProj = {{f / screenAspect(), 0, 0, 0, 0, f, 0, 0,  //
               0, 0, pa, -back * pa + pb, 0, 0, -1, back}};

  constexpr float kWindUp = 2.0F, kBurstAt = 4.6F, kReturnAt = 15.0F;
  float clock = 0, spin = 0.6F, tilt = 0.5F, size = 1.0F, nextRocket = 0;
  float total = 0;
  bool whole = true, wound = false;
  bool crossWas = false, circleWas = false;
  float stickX = 0, stickY = 0;
  u32 frames = 0, slowest = 0;
  u64 last = sysGetSystemTime(), since = last;
  while (running()) {
    const u64 now = sysGetSystemTime();
    const float dt = fminf(0.05F, (now - last) * 1e-6F);
    if (now - last > slowest) slowest = now - last;
    last = now;
    clock += dt;
    total += dt;

    padInfo pads;
    padData pad;
    ioPadGetInfo(&pads);
    bool cross = crossWas, circle = circleWas;
    if (pads.status[0] && ioPadGetData(0, &pad) == 0 && pad.len > 0) {
      if (pad.BTN_START) break;
      cross = pad.BTN_CROSS;
      circle = pad.BTN_CIRCLE;
      stickX = (static_cast<int>(pad.ANA_L_H) - 128) / 128.0F;
      stickY = (static_cast<int>(pad.ANA_L_V) - 128) / 128.0F;
      if (std::fabs(stickX) < 0.15F) stickX = 0.0F;
      if (std::fabs(stickY) < 0.15F) stickY = 0.0F;
    }
    if (cross && !crossWas) clock = whole ? kBurstAt : kReturnAt;
    if (circle && !circleWas) launch();
    crossWas = cross;
    circleWas = circle;

    if (whole && !wound && clock > kWindUp) {
      wound = true;
      PLAY(chime, 1.5F, 0.0F);
    }
    const float winding =
        whole && clock > kWindUp ? (clock - kWindUp) / (kBurstAt - kWindUp) : 0;
    spin += dt * (0.7F + 13.0F * winding * winding + stickX * 4.0F);
    tilt += dt * stickY * 4.0F;
    // Breathe in, tremble, let go.
    size += ((whole ? 1.0F + 0.22F * winding : 0.0F) - size) * fminf(1.0F, dt * 6);
    const float shown = size + sinf(clock * 60) * 0.025F * winding;
    const Matrix model = turnX(tilt) * turnY(spin) * scaled(shown);
    if (whole && clock >= kBurstAt) {
      burstCube(model);
      whole = false;
      size = 0;
      nextRocket = clock + 0.7F;
    }
    if (!whole && clock > nextRocket && clock < kReturnAt - 3.2F) {
      launch();
      nextRocket = clock + between(0.35F, 0.95F);
    }
    if (!whole && clock >= kReturnAt) {
      whole = true;
      wound = false;
      clock = 0;
      size = 0.02F;
      PLAY(twinkle, 1.4F, -0.2F);
    }
    move(dt);

    beginScreen(6, 8, 26);
    auto* g = gpu();
    rsxSetDepthFunc(g, GCM_LEQUAL);
    rsxSetAlphaTestEnable(g, GCM_FALSE);
    rsxSetStencilTestEnable(g, GCM_FALSE);
    rsxSetBlendEquation(g, GCM_FUNC_ADD, GCM_FUNC_ADD);
    rsxSetBlendEnable(g, GCM_FALSE);
    rsxSetDepthTestEnable(g, GCM_TRUE);
    rsxSetDepthWriteEnable(g, GCM_TRUE);
    drawSky();
    if (whole) drawCube(model);
    rsxSetBlendEnable(g, GCM_TRUE);
    rsxSetBlendFunc(g, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_ONE, GCM_ZERO);
    drawPapers();
    rsxSetDepthWriteEnable(g, GCM_FALSE);
    rsxSetBlendFunc(g, GCM_ONE, GCM_ONE, GCM_ZERO, GCM_ONE);
    drawSparks(total);
    present();

    if (++frames == 300) {
      std::printf("%d frames a second, slowest %d ms, %d confetti, %d sparks\n",
                  static_cast<int>(300000000ULL / (now - since + 1)),
                  static_cast<int>(slowest / 1000),
                  static_cast<int>(papers.size()),
                  static_cast<int>(sparks.size()));
      frames = slowest = 0;
      since = now;
    }
  }
  closeSound();
  finish();
  return 0;
}
