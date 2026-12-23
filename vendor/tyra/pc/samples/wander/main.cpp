/*
 * wander - walk a character round a small valley, drawn with the modern path
 * (src/pc_modern.hpp) of the Vulkan PC build. The land, village, bridge, trees
 * and grass are all made by this file; the character is any pair of rigged
 * .glb files: hero_walk.glb and hero_idle.glb in the working directory (a
 * plain figure stands in when they are missing).
 *
 * WASD or left stick: walk. Shift or R1: run. Mouse or right stick: look.
 * Space or Cross: jump. Esc: quit. T: time passes fast. F1: readout.
 * F2: picture size (automatic, full, two thirds, half). F3: detail.
 * WANDER_OTHER=1,1,0,0,1,0.3,1 shows the sky of another world; see build().
 * WANDER_BENCH=1 walks by itself with the savers off and on, and writes
 * speed-report.txt.
 */
#include <tyra>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <string>
#include <vector>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include "pc_internal.hpp"
#include "pc_modern.hpp"

#include "../common/boot_animation.hpp"
#include "../common/hero.hpp"
#include "../common/pieces.hpp"

namespace {

constexpr int kGround = 1024;       // samples a side
constexpr float kWorld = 1024.0F;   // metres a side
constexpr float kBridgeZ = 6.0F;

float riverX(float z) { return 46.0F + 14.0F * std::sin(z * 0.021F) + 5.0F * std::sin(z * 0.057F + 1.0F); }

float pathDistance(float x, float z) {
  // West out of the hills, through the village, over the bridge, up east.
  const float line = kBridgeZ + 7.0F * std::sin((x - 46.0F) * 0.045F) * smooth(8, 40, std::fabs(x - 46.0F));
  float d = std::fabs(z - line);
  // A side lane to the dock.
  if (z > 0 && z < 48) d = std::min(d, std::fabs(x - (26.0F - 0.05F * (z - 6.0F))) + (z > 44 ? z - 44 : 0));
  return d;
}

float landHeight(float x, float z) {
  const float r = std::sqrt(x * x + z * z);
  float h = 2.2F + 5.5F * (fbm2(x * 0.013F + 5, z * 0.013F + 9, 4) - 0.35F);
  h += 26.0F * smooth(90, 260, r) * fbm2(x * 0.009F + 31, z * 0.009F + 7, 5);
  const float peak = fbm2(x * 0.0055F + 3, z * 0.0055F + 77, 6);
  h += 210.0F * smooth(230, 480, r) * peak * peak * 1.6F;
  // Level ground for the village.
  h = mix(2.0F, h, smooth(26, 62, std::sqrt((x - 6) * (x - 6) + (z - 8) * (z - 8))));
  // The path is worn a little smoother; the river cuts through everything.
  const float d = std::fabs(x - riverX(z));
  const float bank = smooth(6.5F, 13.0F, d);
  h = mix(h, std::min(h, 1.6F + (d - 13.0F) * 0.12F), 1.0F - smooth(13, 60, d));
  h = std::max(h, 1.25F);
  return mix(-1.9F, h, bank);
}

struct Ground {
  std::vector<float> h = std::vector<float>(kGround * kGround);
  float at(float x, float z) const {
    const float u = std::clamp((x / kWorld + 0.5F) * kGround - 0.5F, 0.0F, kGround - 1.001F);
    const float v = std::clamp((z / kWorld + 0.5F) * kGround - 0.5F, 0.0F, kGround - 1.001F);
    const int i = static_cast<int>(u), j = static_cast<int>(v);
    const float fu = u - i, fv = v - j;
    const float* p = &h[j * kGround + i];
    return mix(mix(p[0], p[1], fu), mix(p[kGround], p[kGround + 1], fu), fv);
  }
};
Ground land;

float bridgeDeck(float x) { return archTop(x - riverX(kBridgeZ)); }  // -100 off it
float dockDeck(float x, float z) {
  return x > 27 && x < 41.5F && z > 42 && z < 44.6F ? 1.55F : -100.0F;
}

// ---------------------------------------------------------------- the game

struct Solid {
  float x, z, turn, hx, hz;  // a house
};

class Wander : public Tyra::Game {
 public:
  explicit Wander(Tyra::Engine* e) : engine(e) {}

  void init() override {
    if (const char* s = std::getenv("WANDER_HOUR")) hour = std::strtof(s, nullptr);
    if (const char* s = std::getenv("WANDER_SCALE")) scale = std::strtof(s, nullptr);
    if (const char* s = std::getenv("WANDER_DETAIL")) detail = std::strtof(s, nullptr);
    if (const char* s = std::getenv("WANDER_CULL")) cull = std::atoi(s) != 0;
    if (const char* s = std::getenv("WANDER_SNOW")) snow = std::strtof(s, nullptr);
    if (const char* s = std::getenv("WANDER_WET")) wet = std::strtof(s, nullptr);
    if (const char* s = std::getenv("WANDER_MUD")) std::sscanf(s, "%f,%f", &mud, &parched);
    if (const char* s = std::getenv("WANDER_DARK")) shut = std::strtof(s, nullptr);  // metres past the first house's walls
    if (const char* s = std::getenv("WANDER_READOUT")) readout = std::atoi(s) != 0;
    if (const char* s = std::getenv("WANDER_BENCH")) bench = std::atoi(s);
    if (!bench && !std::getenv("TYRA_PC_SCREENSHOT")) BootAnimation::play(engine);
    Tyra::Platform::Pc::doing("making the village");
    makeLand();
    makeVillage();
    makeTrees();
    hero.load();
    heroAt = M::makeInstances({place(0, 0, 0, 0, 1)});
    if (const char* s = std::getenv("WANDER_AT")) std::sscanf(s, "%f,%f,%f,%f", &x, &z, &camYaw, &camPitch), face = camYaw;
    if (const char* s = std::getenv("WANDER_DEMO")) demo = std::atoi(s) != 0;
    if (const char* s = std::getenv("WANDER_GRASS")) blades = std::atoi(s);
    if (bench) demo = true;
    startX = x, startZ = z, startFace = face, startYaw = camYaw;
    y = floorAt(x, z);
    last = glfwGetTime();
  }

  void loop() override {
    const double now = glfwGetTime();
    float dt = std::clamp(static_cast<float>(now - last), 0.001F, 0.05F);
    const auto real = static_cast<float>(now - last);
    last = now;
    if ((demo && !bench) || std::getenv("TYRA_PC_SCREENSHOT")) dt = 1 / 30.0F;
    if (const char* step = std::getenv("WANDER_STEP")) dt = std::strtof(step, nullptr);
    time += dt;
    GLFWwindow* win = Tyra::Platform::Pc::window();
    auto down = [&](int k) { return glfwGetKey(win, k) == GLFW_PRESS; };

    auto pressed = [&](int k) {
      const bool is = down(k), was = held[k];
      held[k] = is;
      return is && !was;
    };
    if (pressed(GLFW_KEY_F1)) readout = !readout;
    if (pressed(GLFW_KEY_F2)) scale = scale == 0 ? 1.0F : scale == 1.0F ? 0.667F : scale > 0.6F ? 0.5F : 0.0F;
    if (pressed(GLFW_KEY_F3)) detail = detail > 1.2F ? 0.6F : detail > 0.8F ? 1.5F : 1.0F;
    if (pressed(GLFW_KEY_F4)) cull = !cull;
    hour = std::fmod(hour + dt * (down(GLFW_KEY_T) ? 2.0F : 24.0F / kDaySeconds), 24.0F);
    if (bench) benchStep(real);

    // Look: mouse, or the right stick.
    if (!demo) {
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
    }
    auto stick = [](int v) { const float f = (v - 127) / 127.5F; return std::fabs(f) < 0.18F ? 0.0F : f; };
    const auto& r = engine->pad.getRightJoyPad();
    camYaw -= stick(r.h) * 2.6F * dt;
    camPitch = std::clamp(camPitch + stick(r.v) * 1.8F * dt, -0.35F, 1.25F);

    // Walk.
    const auto& l = engine->pad.getLeftJoyPad();
    float sx = stick(l.h), sy = -stick(l.v);
    if (demo) {
      sx = 0, sy = 1;
      camYaw = face + 0.45F * std::sin(time * 0.35F);
      const float ahead = kBridgeZ + 7.0F * std::sin((x + 3 - 46.0F) * 0.045F) * smooth(8, 40, std::fabs(x + 3 - 46.0F));
      face = std::atan2(3.0F, ahead - z);
    }
    float amount = std::min(1.0F, std::hypot(sx, sy));
    const bool run = down(GLFW_KEY_LEFT_SHIFT) || engine->pad.getPressed().R1;
    if (amount > 0.05F) {
      const float want = demo ? face : camYaw + std::atan2(-sx, sy);
      float turn = std::remainder(want - face, 2 * kPi);
      face += turn * std::min(1.0F, 12 * dt);
      speed += (amount * (run ? 6.2F : 2.3F) - speed) * std::min(1.0F, 8 * dt);
    } else {
      speed += (0 - speed) * std::min(1.0F, 10 * dt);
    }
    move(std::sin(face) * speed * dt, std::cos(face) * speed * dt);

    // Fall and jump.
    const float floor = floorAt(x, z);
    if (onFloor && (down(GLFW_KEY_SPACE) || engine->pad.getClicked().Cross)) rise = 5.4F, onFloor = false;
    if (onFloor) {
      y = floor;
    } else {
      rise -= 14 * dt;
      y += rise * dt;
      if (y <= floor) y = floor, rise = 0, onFloor = true;
    }

    // The stride keeps up with the ground.
    stride += dt * std::max(speed, 0.0F) / 1.45F * (run ? 0.72F : 1.0F);
    M::Draw d;
    d.mesh = hero.mesh;
    d.texture = hero.texture;
    d.instances = heroAt;
    d.around = false;
    if (hero.loaded) {
      const auto j = hero.pose(stride, std::clamp(speed / 1.8F, 0.0F, 1.0F));
      d.skin = M::addSkin(j.data(), static_cast<int>(j.size() / 16));
    }
    if (const char* v = std::getenv("WANDER_WORN")) std::sscanf(v, "%f,%f", &d.mud, &d.wet);
    M::moveInstance(heroAt, 0, place(x, y, z, face, hero.loaded ? hero.scale : 1));
    M::add(d);
    if (hero.hair >= 0 && d.skin >= 0) {
      static const int fur = [&] {
        M::Surface f = M::surfaceType("fur");
        int thin = 0;
        f.color = hero.texture, std::sscanf(std::getenv("WANDER_FUR"), "%f,%d", &f.fur, &thin), f.fine = thin != 0;
        return M::makeSurface(f);
      }();
      d.mesh = hero.hair, d.surface = fur, d.material = M::Material::Fur, d.shadow = false, d.gone = 9;
      M::add(d);
    }
    for (const M::Draw& q : scenery) M::add(q);
    if (std::getenv("WANDER_CARDS")) cards(y);
    if (std::getenv("WANDER_BALLS")) {  // polished, brushed and dull: what lies round shows in them
      static int ball = -1;
      if (ball < 0) {
        Shape b;
        const float white[3] = {1, 1, 1};
        for (int j = 0; j <= 24; j++)
          for (int i = 0; i <= 48; i++) {
            const float up = static_cast<float>(j) / 24 * 3.14159F, round = static_cast<float>(i) / 48 * 6.28319F;
            const V3 n{std::sin(up) * std::cos(round), std::cos(up), std::sin(up) * std::sin(round)};
            b.vert({n.x * 0.45F, n.y * 0.45F, n.z * 0.45F}, n, 0, 0, white);
            if (const auto k = static_cast<uint32_t>(j * 49 + i); j < 24 && i < 48)
              for (const uint32_t q : {k, k + 1, k + 49, k + 1, k + 50, k + 49}) b.i.push_back(q);
          }
        ball = M::makeMesh(b.v, b.i);
      }
      static const int bright[3] = {[] { M::Surface f; f.roughness = 0.05F, f.metal = 1; return M::makeSurface(f); }(), [] { M::Surface f; f.roughness = 0.35F, f.metal = 1; return M::makeSurface(f); }(),
                                    [] { M::Surface f; f.roughness = 0.6F, f.metal = 1; return M::makeSurface(f); }()};
      static const int places[3] = {M::makeInstances({place(0, 0, 0, 0, 1)}), M::makeInstances({place(0, 0, 0, 0, 1)}), M::makeInstances({place(0, 0, 0, 0, 1)})};
      for (int k = 0; k < 3; k++) {
        const float away = 1.6F, turn = camYaw + 0.55F * static_cast<float>(k - 1);
        M::Draw q;
        q.around = false;  // or they show the inside of themselves
        q.mesh = ball, q.surface = bright[k], q.instances = places[k];
        M::moveInstance(places[k], 0, place(x + std::sin(turn) * away, y + 1.1F, z + std::cos(turn) * away, 0, 1));
        M::add(q);
      }
    }

    // Camera: over the shoulder, a little back, never under the ground.
    M::Scene s;
    const float dist = 4.6F, side = 0.45F;
    const float lx = x - std::cos(camYaw) * side, lz = z + std::sin(camYaw) * side, ly = y + 1.45F;
    float far = dist;
    for (float q = 0.6F; q <= dist; q += 0.2F) {
      const float ex = lx - std::sin(camYaw) * std::cos(camPitch) * q, ez = lz - std::cos(camYaw) * std::cos(camPitch) * q;
      const float ey = ly + std::sin(camPitch) * q;
      if (ey < floorAt(ex, ez) + 0.25F || inHouse(ex, ez, 0.15F)) {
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
    s.time = time;
    s.grassBlades = cull ? static_cast<int>(static_cast<float>(blades) * std::min(detail, 1.25F)) : blades;
    s.hour = hour;
    s.lamps = lamps;
    s.renderScale = scale;
    s.detail = detail;
    s.cull = cull;
    s.around = std::getenv("WANDER_BALLS") ? 128 : 0;
    s.snow = snow, s.wet = wet, s.mud = mud, s.parched = parched;
    if (const char* v = std::getenv("WANDER_STORM")) {  // torn clouds, rain, fog in banks, lightning
      std::sscanf(v, "%f,%f,%f,%f", &s.storm, &s.rain, &s.banks, &s.flash[3]);
      s.clouds = std::max(s.storm, s.rain);
    }
    if (const char* v = std::getenv("WANDER_OTHER")) {  // the sky of another world: bands, whirls, plates, pillars, a ring and its width, a planet
      M::OtherSky& o = s.other;
      o.part = 1, o.ringWide = 0.3F;
      std::sscanf(v, "%f,%f,%f,%f,%f,%f,%f", &o.veins, &o.spirals, &o.plates, &o.towers, &o.ring, &o.ringWide, &o.planet);
      const float top[3] = {0.12F, 0.10F, 0.48F}, low[3] = {0.95F, 0.60F, 0.55F}, mid[3] = {0.45F, 0.35F, 0.75F};
      for (int c = 0; c < 3; c++) o.top[c] = top[c], o.low[c] = low[c], o.mid[c] = mid[c];
      o.charged = 0.8F, o.water = 0.8F, o.glow = 0.8F, o.sandy = 0.8F, o.leafy = 0.8F;
    }
    if (const char* v = std::getenv("WANDER_LENS")) {
      std::sscanf(v, "%f,%f,%f,%f,%f,%f,%f", &s.blur, &s.focus, &s.motion, &s.flare, &s.heat, &s.bounce, &s.adjust);
      if (s.heat > 0) s.hot = {s.player[0] + std::sin(camYaw) * 3, s.player[1], s.player[2] + std::cos(camYaw) * 3, 1.0F};
    }
    if (const char* v = std::getenv("WANDER_DRY")) {  // a boat's opening without the boat, at x, height, z
      M::Hull h;
      h.at = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}, {1, 1, 1, 1}};
      std::sscanf(v, "%f,%f,%f", &h.at.rows[3], &h.at.rows[7], &h.at.rows[11]);
      const float wide[8] = {0.5F, 0.9F, 1.1F, 1.2F, 1.2F, 1.0F, 0.6F, 0.05F};
      for (int k = 0; k < 8; k++) h.wide[k] = wide[k], h.rim[k] = 0.4F;
      s.hulls = {h};
    }
    if (const char* v = std::getenv("WANDER_STIR")) {  // something swims in a small circle at x, z
      float at[2] = {};
      std::sscanf(v, "%f,%f", &at[0], &at[1]);
      M::Scene::Stir w;
      w.x = at[0] + std::sin(s.time) * 0.8F, w.z = at[1] + std::cos(s.time) * 0.8F, w.size = 0.4F, w.push = 0.03F, w.falls = false;
      s.stirs.push_back(w);
      s.shore = [](float px, float pz) { return land.at(px, pz) > 0.35F; };
    }
    if (const char* v = std::getenv("WANDER_LAMPS")) std::sscanf(v, "%d,%f", &s.lampShadows, &s.mist);
    if (shut > 0) {  // the first house is a room without daylight, with a lamp of its own
      const Solid& h = houses.front();
      const float middle = floorAt(h.x, h.z) + 1.5F, reach = std::max(h.hx, h.hz) + shut;
      s.dark = {h.x, middle, h.z, reach, 1};
      s.lamps.insert(s.lamps.end(), {h.x + std::sin(camYaw) * -(reach - 1), middle, h.z - std::cos(camYaw) * (reach - 1), 7});
    }
    if (snow > 0 || wet > 0)
      for (const Solid& h : houses) s.roofs.insert(s.roofs.end(), {h.x, h.z, h.hx, h.hz, h.turn, floorAt(h.x, h.z) + 2.6F});
    if (readout || bench) showReadout(now);

    static Tyra::Vec4 eye(0, 0, 10), at(0, 0, 0);
    engine->renderer.beginFrame(Tyra::CameraInfo3D(&eye, &at));
    M::render(s);
    engine->renderer.endFrame();

    if (++frames >= 60) {
      char t[96];
      std::snprintf(t, sizeof(t), "Wander (Vulkan) - %.0f frames a second", frames / std::max(now - fpsFrom, 0.001));
      if (fpsFrom > 0) glfwSetWindowTitle(win, t);
      if (std::getenv("WANDER_LOG")) std::printf("%s\n", t), std::fflush(stdout);
      fpsFrom = now;
      frames = 0;
    }
  }

 private:
  Tyra::Engine* engine;
  Hero hero;
  int heroAt = -1;
  std::vector<M::Draw> scenery;
  std::vector<Solid> houses;
  std::vector<V3> trunks;  // x, radius, z
  float x = 12, y = 0, z = 9, face = 1.4F, speed = 0, rise = 0, stride = 0;
  float camYaw = 1.4F, camPitch = 0.16F, camDist = 4.6F, time = 0;
  bool onFloor = true, mouseHeld = false, demo = false;
  int mouseSettle = 15;
  double mx = 0, my = 0, last = 0, fpsFrom = 0;
  static constexpr float kDaySeconds = 24 * 60;  // a day lasts 24 minutes
  float hour = 15, scale = 0, detail = 1, snow = 0, wet = 0, mud = 0, parched = 0, shut = 0;
  bool cull = true, readout = false;
  std::map<int, bool> held;
  std::vector<float> lamps;
  // The speed test.
  struct Sample {
    float all, card, busy;  // milliseconds: the whole picture, the card, this thread at work
  };
  int bench = 0, stage = 0;
  float stageTime = 0, startX = 0, startZ = 0, startFace = 0, startYaw = 0;
  std::vector<Sample> took;
  double stepSum[M::Stats::kSteps] = {};
  double busyBefore = 0, scaleSum = 0, triSum = 0;
  std::string report, frameList;
  double readFrom = 0;
  int readFrames = 0;
  float readFps = 0;

  /** WANDER_CARDS=1: a fire out of a moving picture, the same one blue, embers
   * lit by the sun, a bolt of lightning and two veils of mist (M::Card). */
  void cards(float y) {
    static const int cards = M::makeInstances({}), flames = [] {
      constexpr int kAcross = 8, kDown = 4, kSide = 128;
      std::vector<unsigned char> dots(static_cast<size_t>(kAcross * kDown * kSide * kSide) * 4, 255);
      for (int k = 0; k < kAcross * kDown; k++)
        for (int j = 0; j < kSide; j++)
          for (int i = 0; i < kSide; i++) {
            const float t = static_cast<float>(k) / (kAcross * kDown) * 6.28319F, v = 1 - (static_cast<float>(j) + 0.5F) / kSide;
            const float u = (static_cast<float>(i) + 0.5F) / kSide * 2 - 1 + 0.16F * v * std::sin(v * 7 - t * 2) + 0.07F * v * std::sin(v * 17 - t * 3);
            const float wide = 0.62F * std::sqrt(std::min(v * 6, 1.0F)) * std::pow(1 - v, 0.7F) * (1 + 0.2F * std::sin(t + v * 5));
            const float hot = std::clamp((1 - std::fabs(u) / std::max(wide, 0.001F)) * 1.6F, 0.0F, 1.0F) * std::min(v * 12, 1.0F);
            unsigned char* q = &dots[(static_cast<size_t>(k / kAcross * kSide + j) * kAcross * kSide + static_cast<size_t>(k % kAcross * kSide + i)) * 4];
            q[0] = static_cast<unsigned char>(255 * std::min(hot * 1.8F, 1.0F)), q[1] = static_cast<unsigned char>(235 * hot * hot), q[2] = static_cast<unsigned char>(130 * hot * hot * hot * hot), q[3] = static_cast<unsigned char>(255 * std::min(hot * 3, 1.0F));
          }
      return M::makeTexture(kAcross * kSide, kDown * kSide, dots.data());
    }();
    const V3 right{-std::cos(camYaw), 0, std::sin(camYaw)}, ahead{std::sin(camYaw), 0, std::cos(camYaw)};
    const auto put = [&](M::Card c, float aside, float high, float away, float wide, float tall) {
      const V3 at{x + right.x * aside + ahead.x * away, y + high, z + right.z * aside + ahead.z * away};
      const float a[3] = {at.x, at.y, at.z}, r[3] = {right.x * wide, 0, right.z * wide}, u[3] = {0, tall, 0};
      for (int k = 0; k < 3; k++) c.at[k] = a[k], c.right[k] = r[k], c.up[k] = u[k];
      return M::card(c);
    };
    std::vector<M::Instance> all;  // the furthest first
    M::Card veil, bolt, fire;
    veil.look = M::Card::Wisp, veil.opacity = 1;
    for (int k = 0; k < 2; k++) veil.seed = 0.3F + 0.4F * static_cast<float>(k), all.push_back(put(veil, 1.5F - 3 * static_cast<float>(k), 2.0F + static_cast<float>(k), 3.5F, 2.6F, 0.8F));
    bolt.look = M::Card::Beam, bolt.shining = true, bolt.color[0] = 0.55F, bolt.color[1] = 0.70F;
    const float way[6] = {0, 0.25F, -0.1F, 0.3F, 0.05F, 0.2F};
    for (int k = 0; k < 5; k++) {
      M::Card c = bolt;
      const float lean = (way[k + 1] - way[k]) / 2, thin = 0.16F;
      const V3 at{x + right.x * (2.6F + way[k] + lean) + ahead.x * 5, y + 0.35F + 0.7F * static_cast<float>(k), z + right.z * (2.6F + way[k] + lean) + ahead.z * 5};
      const float a[3] = {at.x, at.y, at.z}, r[3] = {right.x * thin, -lean / 0.4F * thin, right.z * thin}, u[3] = {right.x * lean, 0.4F, right.z * lean};
      for (int q = 0; q < 3; q++) c.at[q] = a[q], c.right[q] = r[q], c.up[q] = u[q];
      all.push_back(M::card(c));
    }
    fire.look = M::Card::Sheet, fire.across = 8, fire.down = 4, fire.shining = true;
    fire.frame = std::fmod(time * 16, 32.0F);
    all.push_back(put(fire, -2.0F, 0.7F, 3, 0.5F, 0.75F));
    fire.recoloured = true, fire.color[0] = 0.25F, fire.color[1] = 0.45F;
    all.push_back(put(fire, -0.9F, 0.7F, 3, 0.5F, 0.75F));
    fire.recoloured = fire.shining = false, fire.color[0] = fire.color[1] = 1;
    all.push_back(put(fire, 1.2F, 0.7F, 3, 0.5F, 0.75F));
    M::setInstances(cards, all);
    static const int card = M::makeCard();
    M::Draw d;
    d.mesh = card, d.instances = cards, d.texture = flames, d.material = M::Material::Haze, d.shadow = false;
    M::add(d);
  }

  void showReadout(double now) {
    readFrames++;
    if (now - readFrom > 0.5) {
      readFps = static_cast<float>(readFrames / (now - readFrom));
      readFrames = 0, readFrom = now;
    }
    const M::Stats& q = M::stats();
    char t[400];
    std::snprintf(t, sizeof(t),
                  "%.0f frames a second    graphics card %.1f ms\n"
                  "Drawn at %d x %d (%.0f%%)%s\n"
                  "%.2f million triangles, %d things drawn, %d skipped\n"
                  "Time %02d:%02d    Detail %s%s",
                  readFps, q.cardMs, q.width, q.height, q.scale * 100, scale == 0 ? " automatic" : "",
                  static_cast<double>(q.triangles) / 1e6, q.drawn, q.skipped, static_cast<int>(hour),
                  static_cast<int>(hour * 60) % 60, detail > 1.2F ? "high" : detail > 0.8F ? "medium" : "low",
                  cull ? "" : "    Culling off");
    std::string all = t;
    if (bench) all = std::string("Speed test, part ") + std::to_string(stage + 1) + " of " + std::to_string(kParts) + "\n" + all;
    int w = 1280, h = 720;
    glfwGetFramebufferSize(Tyra::Platform::Pc::window(), &w, &h);
    M::label(all, 20, 20, std::max(1.5F, static_cast<float>(h) / 480.0F));
  }

  // The same walk six times: everything off, the savers one by one, the
  // lightest it can be, and the third part once more to see what heat does.
  static constexpr int kParts = 6;
  static double busyNow() {
    timespec t{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return static_cast<double>(t.tv_sec) * 1e3 + static_cast<double>(t.tv_nsec) / 1e6;
  }
  void benchStep(float real) {
    static const struct {
      const char* name;
      bool cull;
      float scale, detail;
    } parts[kParts] = {{"Everything drawn, full size", false, 1.0F, 1.0F},
                       {"Culling on, full size", true, 1.0F, 1.0F},
                       {"Culling on, automatic size with FSR", true, 0.0F, 1.0F},
                       {"Low detail, automatic size with FSR", true, 0.0F, 0.6F},
                       {"Low detail, half size with FSR", true, 0.5F, 0.6F},
                       {"Part 3 again, now the computer is warm", true, 0.0F, 1.0F}};
    const float each = std::getenv("WANDER_BENCH_SECONDS") ? std::strtof(std::getenv("WANDER_BENCH_SECONDS"), nullptr) : 14.0F;
    const double busy = busyNow();
    if (stageTime > 3) {  // the first seconds settle
      took.push_back({real * 1000, M::stats().cardMs, static_cast<float>(busy - busyBefore)});
      for (int k = 0; k < M::Stats::kSteps; k++) stepSum[k] += M::stats().steps[k];
      scaleSum += M::stats().scale, triSum += static_cast<double>(M::stats().triangles);
    }
    busyBefore = busy;
    stageTime += real;
    if (stageTime >= each && !took.empty()) {
      partReport(parts[stage].name);
      took.clear();
      scaleSum = triSum = 0, stageTime = 0;
      std::fill(stepSum, stepSum + M::Stats::kSteps, 0.0);
      if (++stage == kParts) {
        glfwSetWindowShouldClose(Tyra::Platform::Pc::window(), 1);
        stage = kParts - 1;
      }
      x = startX, z = startZ, face = startFace, camYaw = startYaw, time = 0;
    }
    cull = parts[stage].cull, scale = parts[stage].scale, detail = parts[stage].detail;
    hour = 15;
  }
  void partReport(const char* name) {
    const size_t n = took.size();
    const auto dn = static_cast<double>(n);
    std::vector<float> by[3];
    double sum[3] = {0, 0, 0};
    for (const Sample& q : took) {
      const float v[3] = {q.all, q.card, q.busy};
      for (int k = 0; k < 3; k++) by[k].push_back(v[k]), sum[k] += v[k];
    }
    for (auto& v : by) std::sort(v.begin(), v.end());
    const auto at = [&](int k, double part) { return by[k][std::min(n - 1, static_cast<size_t>(dn * part))]; };
    int smooth60 = 0, smooth30 = 0, stutters = 0;
    for (const Sample& q : took) {
      smooth60 += q.all < 18.5F, smooth30 += q.all < 35;
      stutters += q.all > 25 && q.all > at(0, 0.5) * 2;
    }
    float memory = -1, most = -1;
    Tyra::Platform::Pc::graphicsMemory(&memory, &most);
    char t[1100], m[80] = "can't be read";
    if (memory >= 0) std::snprintf(m, sizeof m, "%.0f of %.0f MB", memory, most);
    std::snprintf(t, sizeof t,
                  "Part %d: %s\n"
                  "  %.0f frames a second, slowest moments %.0f\n"
                  "  each frame: usually %.1f ms, slowest in a hundred %.1f, slowest of all %.1f\n"
                  "  %.0f%% of frames good for 60 a second, %.0f%% good for 30, %d stutters\n"
                  "  graphics card %.1f ms (up to %.1f), processor %.1f ms (up to %.1f)\n"
                  "  the card's time: shadows %.1f, things and land %.1f, grass %.1f, sky and water %.1f, finishing %.1f\n"
                  "  drawn at %.0f%% size, %.2f million triangles, graphics memory %s\n",
                  stage + 1, name, 1000 * dn / sum[0], 1000 / at(0, 0.99), at(0, 0.5), at(0, 0.99), by[0].back(), 100 * smooth60 / dn,
                  100 * smooth30 / dn, stutters, sum[1] / dn, at(1, 0.99), sum[2] / dn, at(2, 0.99),
                  stepSum[0] / dn, stepSum[1] / dn, stepSum[2] / dn, stepSum[3] / dn, stepSum[4] / dn, scaleSum / dn * 100, triSum / dn / 1e6, m);
    report += t;
    // Every frame's three numbers, for whoever wants to look closer.
    char row[60];
    frameList += "part " + std::to_string(stage + 1) + "\n";
    for (const Sample& q : took) std::snprintf(row, sizeof row, "%.1f,%.1f,%.1f\n", q.all, q.card, q.busy), frameList += row;
    // Written after every part, so stopping early keeps what is done.
    int w = 0, h = 0;
    glfwGetFramebufferSize(Tyra::Platform::Pc::window(), &w, &h);
    if (FILE* f = std::fopen("speed-report.txt", "w")) {
      std::fprintf(f, "%sWindow %d x %d, never more than 60 frames a second\n", report.c_str(), w, h);
      std::fclose(f);
    }
    if (FILE* f = std::fopen("speed-frames.csv", "w"))
      std::fprintf(f, "whole frame ms,graphics card ms,processor ms\n%s", frameList.c_str()), std::fclose(f);
    std::printf("%s", t);
    std::fflush(stdout);
  }
  int frames = 0, blades = 160000;

  float floorAt(float px, float pz) const {
    float h = land.at(px, pz);
    if (std::fabs(pz - kBridgeZ) < 1.85F) h = std::max(h, bridgeDeck(px));
    return std::max(h, dockDeck(px, pz));
  }
  bool inHouse(float px, float pz, float pad) const {
    for (const Solid& s : houses) {
      const float dx = px - s.x, dz = pz - s.z, c = std::cos(s.turn), n = std::sin(s.turn);
      if (std::fabs(dx * c - dz * n) < s.hx + pad && std::fabs(dx * n + dz * c) < s.hz + pad) return true;
    }
    return false;
  }
  bool canStand(float px, float pz) const {
    if (std::fabs(px) > 440 || std::fabs(pz) > 440 || inHouse(px, pz, 0.35F)) return false;
    for (const V3& t : trunks)
      if (std::fabs(t.x - px) < 1 && std::hypot(t.x - px, t.z - pz) < t.y + 0.3F) return false;
    const float to = floorAt(px, pz);
    return to > -0.65F && to - floorAt(x, z) < 0.45F;  // no deep water, no walls
  }
  void move(float dx, float dz) {
    if (canStand(x + dx, z + dz)) x += dx, z += dz;
    else if (canStand(x + dx, z)) x += dx;
    else if (canStand(x, z + dz)) z += dz;
    else speed *= 0.5F;
  }

  void addMesh(const Shape& s, const std::vector<M::Instance>& at, M::Material m, float wind = 0, bool shadow = true) {
    M::Draw d;
    d.mesh = M::makeMesh(s.v, s.i);
    d.instances = M::makeInstances(at);
    d.material = m;
    d.wind = wind;
    d.shadow = shadow;
    scenery.push_back(d);
    triangles += s.i.size() / 3 * at.size();
  }
  size_t triangles = 0;

  // Gives the last mesh added, made of leaf cards, far stand-ins.
  struct Thin {
    size_t keep;
    float grow, from;
  };
  void thinner(const Shape& leaves, const std::vector<Thin>& how) {
    int k = 0;
    for (const Thin& t : how) {
      const Shape o = fewerCards(leaves, t.keep, t.grow);
      scenery.back().lod[k].mesh = M::makeMesh(o.v, o.i);
      scenery.back().lod[k++].from = t.from;
    }
  }

  void makeLand() {
    std::vector<float> map(kGround * kGround * 4);
    for (int j = 0; j < kGround; j++)
      for (int i = 0; i < kGround; i++)
        land.h[j * kGround + i] = landHeight(((i + 0.5F) / kGround - 0.5F) * kWorld, ((j + 0.5F) / kGround - 0.5F) * kWorld);
    placeHouses();
    Shape s;
    for (int j = 0; j < kGround; j++)
      for (int i = 0; i < kGround; i++) {
        const float px = ((i + 0.5F) / kGround - 0.5F) * kWorld, pz = ((j + 0.5F) / kGround - 0.5F) * kWorld;
        const float h = land.h[j * kGround + i];
        const auto at = [&](int a, int b) { return land.h[std::clamp(b, 0, kGround - 1) * kGround + std::clamp(a, 0, kGround - 1)]; };
        V3 n{at(i - 1, j) - at(i + 1, j), 2.0F, at(i, j - 1) - at(i, j + 1)};
        const float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
        const float white[3] = {1, 1, 1};
        s.vert({px, h, pz}, {n.x / len, n.y / len, n.z / len}, 0, 0, white);
        const float path = 1 - smooth(1.0F, 2.3F, pathDistance(px, pz));
        float grass = smooth(0.8F, 1.35F, h) * smooth(0.72F, 0.86F, n.y / len) * (1 - smooth(0.1F, 0.6F, path));
        if (inHouse(px, pz, 0.7F)) grass = 0;
        float* m = &map[(j * kGround + i) * 4];
        m[0] = h, m[1] = grass, m[2] = path * smooth(0.6F, 1.0F, h), m[3] = 0;
      }
    M::setGround(kGround, kWorld, map);
    // In tiles, so the renderer can leave out the ones nobody sees.
    const int tile = 64;
    for (int tj = 0; tj + 1 < kGround; tj += tile)
      for (int ti = 0; ti + 1 < kGround; ti += tile) {
        const int w = std::min(tile, kGround - 1 - ti), h = std::min(tile, kGround - 1 - tj);
        Shape t;
        for (int j = 0; j <= h; j++)
          for (int i = 0; i <= w; i++) t.v.push_back(s.v[(tj + j) * kGround + ti + i]);
        for (int j = 0; j < h; j++)
          for (int i = 0; i < w; i++) {
            const uint32_t a = j * (w + 1) + i, b = a + 1, c = a + w + 1, e = c + 1;
            for (uint32_t k : {a, c, b, b, c, e}) t.i.push_back(k);
          }
        // No cast shadow: hills are lit by their slope, and this is most of
        // the world's triangles.
        addMesh(t, {place(0, 0, 0, 0, 1)}, M::Material::Terrain, 0, false);
        // Coarser copies for far away. A skirt hangs from their edges, so no
        // gap shows where two kinds of tile meet.
        int k = 0;
        for (int step : {2, 4, 8}) {
          Shape c;
          std::vector<int> ci, cj;
          for (int i = 0; i < w; i += step) ci.push_back(i);
          for (int j = 0; j < h; j += step) cj.push_back(j);
          ci.push_back(w), cj.push_back(h);
          const int nx = static_cast<int>(ci.size()), nz = static_cast<int>(cj.size());
          for (int j = -1; j <= nz; j++)
            for (int i = -1; i <= nx; i++) {
              M::Vertex q = s.v[(tj + cj[std::clamp(j, 0, nz - 1)]) * kGround + ti + ci[std::clamp(i, 0, nx - 1)]];
              if (i < 0 || j < 0 || i == nx || j == nz) q.pos[1] -= 1.5F * static_cast<float>(step);
              c.v.push_back(q);
            }
          for (int j = 0; j <= nz; j++)
            for (int i = 0; i <= nx; i++) {
              const uint32_t a = j * (nx + 2) + i, b = a + 1, d = a + nx + 2, e = d + 1;
              for (uint32_t q : {a, d, b, b, d, e}) c.i.push_back(q);
            }
          M::Draw& far = scenery.back();
          far.lod[k].mesh = M::makeMesh(c.v, c.i);
          far.lod[k].from = k == 0 ? 90.0F : k == 1 ? 190.0F : 380.0F;
          k++;
        }
      }
    Shape w;
    const float deep[3] = {1, 0, 0};  // red: how deep; green would be a dark patch under it (pc_modern.hpp)
    // In pieces of 32 metres: a console works out the air for each corner.
    constexpr uint32_t kSide = 32;
    for (uint32_t k = 0; k < (kSide + 1) * (kSide + 1); k++)
      w.vert({static_cast<float>(k % (kSide + 1)) * 32 - 512, 0.35F, static_cast<float>(k / (kSide + 1)) * 32 - 512}, {0, 1, 0}, 0, 0, deep);
    for (uint32_t z = 0; z < kSide; z++)
      for (uint32_t x = 0; x < kSide; x++)
        for (uint32_t q : {0u, 1u, kSide + 2, 0u, kSide + 2, kSide + 1}) w.i.push_back(z * (kSide + 1) + x + q);
    addMesh(w, {place(0, 0, 0, 0, 1)}, M::Material::Water, 0, false);
  }

  void placeHouses() {
    // x, z, turn, half width, half length
    houses = {{4, -5, 0.15F, 2.6F, 3.3F},   {16, -7, -0.35F, 2.4F, 3.0F}, {-8, -3, 0.35F, 2.9F, 3.8F},
              {2, 21, 2.95F, 2.5F, 3.2F},   {14, 23, 3.45F, 2.8F, 3.4F},  {-11, 21, 2.6F, 2.3F, 2.9F},
              {27, -9, -0.6F, 2.4F, 2.9F}};
  }

  void makeVillage() {
    Shape s, glow, leaves;
    Dice d{77};
    for (const Solid& h : houses) {  // each on its own, so it can be left out
      s = glow = leaves = Shape{};
      s.ox = h.x, s.oz = h.z, s.turn = h.turn, s.oy = land.at(h.x, h.z);
      cottage(s, glow, leaves, d, h.hx * 2, h.hz * 2, d(2.5F, 3.0F));
      const std::vector<M::Instance> here = {place(0, 0, 0, 0, 1)};
      addMesh(s, here, M::Material::Plain);
      addMesh(leaves, here, M::Material::Leaves, 0.12F);
      thinner(leaves, {{3, 1.6F, 25.0F}, {8, 2.4F, 60.0F}});
      addMesh(glow, here, M::Material::Glow, 0, false);
      // Lamps: the lantern by the door, and the windows of the long side.
      const float c = std::cos(h.turn), n = std::sin(h.turn);
      auto lamp = [&](float lx, float ly, float lz, float reach) {
        for (float q : {h.x + lx * c + lz * n, s.oy + ly, h.z - lx * n + lz * c, reach}) lamps.push_back(q);
      };
      lamp(-0.86F, 1.78F, h.hz + 0.75F, 9);
      lamp(h.hx + 0.7F, 1.7F, 0, 7);
    }
    s = Shape{};
    bridge(s, d, riverX(kBridgeZ), kBridgeZ);
    dock(s, d, 27, 43.3F);
    // Fences along the lane, with gaps.
    for (float a = -18; a < 27; a += 2.0F) {
      const float line = kBridgeZ + 7.0F * std::sin((a - 46.0F) * 0.045F) * smooth(8, 40, std::fabs(a - 46.0F));
      if (std::fmod(a + 100, 12.0F) < 4) continue;
      const float fz = line + 3.4F, fy = land.at(a, fz);
      if (inHouse(a, fz, 0.6F)) continue;
      s.box({a, fy + 0.45F, fz}, {0.07F, 0.55F, 0.07F}, kBeam);
      for (float q : {0.45F, 0.8F}) s.box({a + 1, fy + q, fz}, {1.02F, 0.05F, 0.035F}, kPlank, 0, d(-0.03F, 0.03F));
    }
    addMesh(s, {place(0, 0, 0, 0, 1)}, M::Material::Plain);
    // Boulders.
    Shape rock;
    boulder(rock);
    std::vector<M::Instance> at;
    for (int k = 0; k < 420; k++) {
      const float px = d(-230, 230), pz = d(-230, 230), size = d(0.25F, 1.3F);
      if (pathDistance(px, pz) < 3 || inHouse(px, pz, 2)) continue;
      const float g = d(0.75F, 1.05F);
      at.push_back(place(px, land.at(px, pz) + 0.05F, pz, d(0, 6.28F), size, g, g, g));
    }
    addMesh(rock, at, M::Material::Plain);
    scenery.back().gone = 170;
  }

  void makeTrees() {
    Dice d{4242};
    const float tints[3][3] = {{0.36F, 0.50F, 0.16F}, {0.27F, 0.43F, 0.17F}, {0.72F, 0.46F, 0.15F}};
    for (int kind = 0; kind < 3; kind++) {
      Shape wood, leaves;
      tree(wood, leaves, d, tints[kind]);
      std::vector<M::Instance> at;
      const int want = kind == 2 ? 60 : 330;
      for (int k = 0; k < want * 6 && static_cast<int>(at.size()) < want; k++) {
        const float r = 24 + 290 * std::sqrt(d()), a = d(0, 2 * kPi);
        const float px = 8 + r * std::cos(a), pz = 8 + r * std::sin(a), h = land.at(px, pz);
        const float slope = std::fabs(land.at(px + 1, pz) - h) + std::fabs(land.at(px, pz + 1) - h);
        const float grove = fbm2(px * 0.022F + 50, pz * 0.022F, 3);
        if (h < 1.3F || h > 75 || slope > 0.9F || pathDistance(px, pz) < 5 || inHouse(px, pz, 4) ||
            grove < 0.40F + 0.12F * d() || std::fabs(px - riverX(pz)) < 12)
          continue;
        const float size = d(0.85F, 1.6F), g = d(0.85F, 1.1F);
        at.push_back(place(px, h, pz, d(0, 6.28F), size, g, g, g));
        trunks.push_back({px, 0.35F * size, pz});
      }
      addMesh(wood, at, M::Material::Plain, 0.35F);
      Shape trunk;  // far away: no branches
      trunk.v = wood.v;
      trunk.i.assign(wood.i.begin(), wood.i.begin() + 3 * 9 * 6);
      scenery.back().lod[0].mesh = M::makeMesh(trunk.v, trunk.i);
      scenery.back().lod[0].from = 55;
      addMesh(leaves, at, M::Material::Leaves, 1.0F);
      thinner(leaves, {{3, 1.55F, 45.0F}, {8, 2.35F, 95.0F}, {20, 3.4F, 190.0F}});
    }
    std::printf("wander: %zu triangles in the world, plus grass\n", triangles);
  }
};

}  // namespace

int main() {
  Tyra::EngineOptions options;
  options.showBanner = false;
  Tyra::Engine engine(options);
  Wander game(&engine);
  engine.run(&game);
  return 0;
}
