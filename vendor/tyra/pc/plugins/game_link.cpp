/*
# TyraX Omni PC target - plugins in a game the editor made
# (docs/plugins-for-games.md). Compiled into tyra-pc-game next to the game's
# own sources, as one more global script: the generated code, the PS2 and the
# Xbox build know nothing of it. Without a plugins folder it does nothing.
# Licensed under Apache License 2.0
*/

#include "scripts/script.hpp"

#if defined(TYRAX_SCRIPT_API) && TYRAX_SCRIPT_API >= 5

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "../src/pc_internal.hpp"
#include "game_runtime.gen.hpp"  // shadeOf: the scene's light
#include "omni_names.gen.hpp"  // made by CMake from inc/tyrax/names.gen.hpp
#include "platform/pc.hpp"
#include "plugins.hpp"

TYRAX_NAMESPACE_BEGIN

namespace {

namespace op = omni::plugins;
using op::Place;

const char kMine = 0;  // its address says that the camera is ours

// script.hpp's own, under names that a World's calls don't hide.
void talkFor(ScriptContext& ctx, int thing, float seconds) { talk(ctx, thing, seconds); }
void faceFor(ScriptContext& ctx, int thing, int which, float seconds) { emote(ctx, thing, which, seconds); }

int find(const omni_names::Name* all, const std::string& name) {
  for (; all->name; ++all)
    if (name == all->name) return all->a;
  return -1;
}
std::vector<std::string> every(const omni_names::Name* all) {
  std::vector<std::string> out;
  for (; all->name; ++all) out.emplace_back(all->name);
  return out;
}

tyrax::Vec3 vec(const Place& p) { return {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)}; }
Place place(const tyrax::Vec3& v) { return {v.x, v.y, v.z}; }

struct KeyName {
  int key;
  const char* name;
};
const KeyName kKeys[] = {
    {GLFW_KEY_ENTER, "enter"}, {GLFW_KEY_KP_ENTER, "enter"}, {GLFW_KEY_ESCAPE, "escape"}, {GLFW_KEY_BACKSPACE, "backspace"}, {GLFW_KEY_DELETE, "delete"},
    {GLFW_KEY_TAB, "tab"}, {GLFW_KEY_SPACE, "space"}, {GLFW_KEY_UP, "up"}, {GLFW_KEY_DOWN, "down"}, {GLFW_KEY_LEFT, "left"}, {GLFW_KEY_RIGHT, "right"},
    {GLFW_KEY_HOME, "home"}, {GLFW_KEY_END, "end"}, {GLFW_KEY_PAGE_UP, "page_up"}, {GLFW_KEY_PAGE_DOWN, "page_down"},
    {GLFW_KEY_LEFT_SHIFT, "shift"}, {GLFW_KEY_RIGHT_SHIFT, "shift"}, {GLFW_KEY_LEFT_CONTROL, "ctrl"}, {GLFW_KEY_RIGHT_CONTROL, "ctrl"},
    {GLFW_KEY_LEFT_ALT, "alt"}, {GLFW_KEY_GRAVE_ACCENT, "`"}, {GLFW_KEY_MINUS, "-"}, {GLFW_KEY_EQUAL, "="}, {GLFW_KEY_COMMA, ","}, {GLFW_KEY_PERIOD, "."}};

std::string keyName(int key) {
  if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) return std::string(1, static_cast<char>('a' + key - GLFW_KEY_A));
  if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9) return std::string(1, static_cast<char>('0' + key - GLFW_KEY_0));
  if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F12) return "f" + std::to_string(key - GLFW_KEY_F1 + 1);
  for (const KeyName& k : kKeys)
    if (k.key == key) return k.name;
  return "";
}

/** Dots to an engine texture; it takes 128 for opaque. */
void dots(Tyra::Texture* t, const std::vector<uint8_t>& from) {
  unsigned char* to = t->core->data;
  for (size_t i = 0; i < from.size(); i++) to[i] = i % 4 == 3 ? static_cast<unsigned char>((from[i] + 1) / 2) : from[i];
}
std::unique_ptr<Tyra::Texture> texture(int w, int h, Tyra::TextureWrap wrap) {
  Tyra::TextureBuilderData d;
  d.name = "plugins";
  d.width = w, d.height = h;
  d.data = static_cast<unsigned char*>(std::malloc(static_cast<size_t>(w) * static_cast<size_t>(h) * 4));  // the texture frees it
  d.bpp = Tyra::bpp32;
  d.gsComponents = TEXTURE_COMPONENTS_RGBA;
  d.clut = nullptr, d.clutWidth = d.clutHeight = 0;
  auto t = std::make_unique<Tyra::Texture>(&d);
  t->setWrapSettings(wrap, wrap);
  return t;
}

/** What plugins put into the scene with their own models. */
class Props {
 public:
  struct Prop {
    std::shared_ptr<const op::Model> model;
    Place at;
    double yaw = 0, size = 1;
    bool shown = true, usable = false;
    Place color{1, 1, 1};
    op::Model::Moment was, is;
    bool loop = true;
    double speed = 1, mix = 1, fade = 0;

    // Drawn from here; made again when something above changes.
    bool posed = false, lit = false, moved = true;
    std::vector<op::Model::Shape> shape;
    std::vector<std::vector<Tyra::Vec4>> corners, uv;
    std::vector<std::vector<Tyra::Color>> shade;
    double floor = 0;

    /** A point of the world, in the numbers of its model. */
    Place inside(const Place& p, bool way = false) const {
      const double x = way ? p.x : p.x - at.x, y = way ? p.y : p.y - at.y, z = way ? p.z : p.z - at.z;
      const double a = yaw * kTurn, c = std::cos(a), s = std::sin(a);
      return {(c * x - s * z) / size, y / size, (s * x + c * z) / size};
    }
    double around() const {  // how far it reaches from its place
      double r = 0;
      for (size_t k = 0; k < 3; k++) r += std::pow(std::max(std::fabs(model->low[k]), std::fabs(model->high[k])), 2);
      return std::sqrt(r) * size;
    }
  };
  std::map<std::string, Prop> all;

  Prop* find(const std::string& n) {
    const auto p = all.find(n);
    return p == all.end() ? nullptr : &p->second;
  }

  void step(double dt) {
    for (auto& [n, p] : all) {
      if (p.is.clip < 0 && p.mix >= 1) continue;
      if (p.is.clip >= 0) {
        const double long_ = p.model->length(p.is.clip), t = p.is.time + dt * p.speed;
        const double next = p.loop && long_ > 0 ? t - std::floor(t / long_) * long_ : std::clamp(t, 0.0, long_);
        if (next == p.is.time && p.mix >= 1) continue;  // it has come to rest
        p.is.time = next;
      }
      p.mix = p.fade > 0 ? std::min(1.0, p.mix + dt / p.fade) : 1;
      p.posed = false;
    }
  }

  /** The first one a ray meets nearer than `far`. */
  std::string ray(const Place& from, const Place& way, double& far, double radius, const std::string& skip) const {
    const double len = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
    std::string hit;
    if (len < 1e-9) return hit;
    for (const auto& [n, p] : all) {
      if (!p.shown || n == skip) continue;
      const Place a = p.inside(from), d = p.inside({way.x / len, way.y / len, way.z / len}, true);
      const double at[3] = {a.x, a.y, a.z}, go[3] = {d.x, d.y, d.z}, wide = radius / p.size;
      double in = 0, out = far;
      for (size_t k = 0; k < 3; k++) {
        const double lo = p.model->low[k] - wide, hi = p.model->high[k] + wide;
        if (std::fabs(go[k]) < 1e-12) {
          if (at[k] < lo || at[k] > hi) out = -1;
          continue;
        }
        const double t0 = (lo - at[k]) / go[k], t1 = (hi - at[k]) / go[k];
        in = std::max(in, std::min(t0, t1)), out = std::min(out, std::max(t0, t1));
      }
      if (in <= out && in < far) far = in, hit = n;
    }
    return hit;
  }

  void draw(Tyra::RendererCore* core, ScriptContext& ctx) {
    if (!core->renderer3D.has3D()) return;
    // A scene's light may change while it runs.
    std::array<float, 18> light{};
    for (size_t k = 0; k < 6; k++) {
      const float s = k % 2 ? -1.0F : 1.0F;
      const V3 v = shadeOf({k / 2 == 0 ? s : 0, k / 2 == 1 ? s : 0, k / 2 == 2 ? s : 0});
      light[k * 3] = v.x, light[k * 3 + 1] = v.y, light[k * 3 + 2] = v.z;
    }
    const bool same = light == light_;
    light_ = light;
    std::vector<Prop*> seen;
    const float* m = core->renderer3D.getViewProj().data;
    for (auto& [n, p] : all) {
      if (!same) p.lit = false;
      const double w = m[3] * p.at.x + m[7] * p.at.y + m[11] * p.at.z + m[15];
      if (p.shown && w > -p.around()) seen.push_back(&p);
    }
    for (Prop* p : seen) ready(*p, ctx);
    for (Prop* p : seen) shadow(core, *p);
    for (const bool glass : {false, true})
      for (Prop* p : seen)
        for (size_t k = 0; k < p->model->parts.size(); k++)
          if (p->model->parts[k].glass == glass) part(core, *p, k);
  }

 private:
  static constexpr double kTurn = 3.14159265358979 / 180;

  void ready(Prop& p, ScriptContext& ctx) {
    const auto& parts = p.model->parts;
    if (!p.posed) {
      p.model->pose(p.was, p.is, p.mix, p.shape);
      p.corners.resize(parts.size()), p.uv.resize(parts.size()), p.shade.resize(parts.size());
      for (size_t k = 0; k < parts.size(); k++) {
        const auto& at = p.shape[k].at;
        p.corners[k].resize(parts[k].corners);
        for (size_t i = 0; i < parts[k].corners; i++) p.corners[k][i] = Tyra::Vec4(at[i * 3], at[i * 3 + 1], at[i * 3 + 2], 1.0F);
        if (!p.uv[k].empty()) continue;
        for (size_t i = 0; i < parts[k].corners; i++) p.uv[k].emplace_back(parts[k].uv[i * 2], parts[k].uv[i * 2 + 1], 1.0F, 0.0F);
      }
      p.posed = true, p.lit = false;
    }
    if (!p.lit) {
      const float c = static_cast<float>(std::cos(p.yaw * kTurn)), s = static_cast<float>(std::sin(p.yaw * kTurn));
      for (size_t k = 0; k < parts.size(); k++) {
        const auto& n = p.shape[k].normal;
        const auto& own = parts[k].color;
        const float full = parts[k].picture >= 0 ? 128.0F : 255.0F;
        const float r = own[0] * static_cast<float>(p.color.x) * full, g = own[1] * static_cast<float>(p.color.y) * full, b = own[2] * static_cast<float>(p.color.z) * full;
        p.shade[k].resize(parts[k].corners);
        for (size_t i = 0; i < parts[k].corners; i++) {
          const float x = n[i * 3], z = n[i * 3 + 2];
          const V3 v = shadeOf({c * x + s * z, n[i * 3 + 1], c * z - s * x});
          p.shade[k][i] = Tyra::Color(v.x * r, v.y * g, v.z * b, parts[k].glass ? own[3] * 128.0F : 128.0F);
        }
      }
      p.lit = true;
    }
    if (p.moved) {  // what it stands on, for its shadow
      const auto r = tyrax::raycast(ctx, vec({p.at.x, p.at.y + 0.3, p.at.z}), {0, -1, 0}, 30.0F);
      p.floor = r.hit ? r.point.y : -1e9;
      p.moved = false;
    }
  }

  /** The lights that reach it, strongest first: the engine draws up to five. */
  static std::vector<const Tyra::RendererCoreSpotLight*> lights(const Tyra::RendererCore* core, const Prop& p) {
    std::vector<const Tyra::RendererCoreSpotLight*> out;
    if (core->spot.enabled) out.push_back(&core->spot);
    for (u32 k = 0; k < core->dynLightCount && out.size() < 5; k++) {
      const auto& l = core->dynLights[k];
      const double far = std::hypot(l.position.x - p.at.x, l.position.y - p.at.y, l.position.z - p.at.z);
      if (l.enabled && far < l.range + p.around()) out.push_back(&l);
    }
    return out;
  }

  static void put(Tyra::RendererCore* core, Tyra::StaPipBag& bag, Tyra::StaPipInfoBag& info, Tyra::M4x4& at, const Prop* lit) {
    info.model = &at;
    bag.info = &info;
    const auto all = lit ? lights(core, *lit) : std::vector<const Tyra::RendererCoreSpotLight*>();
    Tyra::Platform::Pc::drawStaticBag(core, &bag, all.data(), static_cast<unsigned int>(all.size()));
    bag.info = nullptr, bag.color = nullptr, bag.texture = nullptr;  // on the stack, like it
  }

  void part(Tyra::RendererCore* core, Prop& p, size_t k) {
    const op::Model::Part& of = p.model->parts[k];
    const float c = static_cast<float>(std::cos(p.yaw * kTurn) * p.size), s = static_cast<float>(std::sin(p.yaw * kTurn) * p.size);
    const float whole[16] = {c, 0, -s, 0, 0, static_cast<float>(p.size), 0, 0, s, 0, c, 0, static_cast<float>(p.at.x), static_cast<float>(p.at.y), static_cast<float>(p.at.z), 1};
    Tyra::M4x4 at(whole);
    Tyra::StaPipInfoBag info;
    Tyra::StaPipColorBag color;
    Tyra::StaPipTextureBag picture;
    Tyra::StaPipBag bag;
    info.blendingEnabled = of.glass;
    color.many = p.shade[k].data();
    bag.color = &color;
    bag.count = static_cast<u32>(of.corners);
    bag.vertices = p.corners[k].data();
    if (of.picture >= 0) {
      const auto& from = p.model->pictures[static_cast<size_t>(of.picture)];
      auto& t = pictures_[from];
      if (!t) t = texture(from->w, from->h, Tyra::Repeat), dots(t.get(), from->rgba);
      picture.texture = t.get(), picture.coordinates = p.uv[k].data();
      bag.texture = &picture;
    }
    put(core, bag, info, at, &p);
  }

  /** A soft dark disc under it, fainter the higher it hangs. */
  void shadow(Tyra::RendererCore* core, const Prop& p) {
    const double wide = std::max({p.model->high[0] - p.model->low[0], p.model->high[2] - p.model->low[2], 0.0F}) * p.size * 0.6;
    const double up = p.at.y + p.model->low[1] * p.size - p.floor;
    const float dark = static_cast<float>(60 * (1 - up / (1.5 + 2 * wide)));
    if (wide < 0.02 || dark < 1 || up < -1) return;
    constexpr int kSides = 20;
    static std::vector<Tyra::Vec4> disc;
    if (disc.empty())
      for (int i = 0; i < kSides; i++) {
        const auto rim = [](int k) {
          const float a = static_cast<float>(k) * 6.2831853F / kSides;
          return Tyra::Vec4(std::cos(a), 0, std::sin(a), 1);
        };
        disc.emplace_back(0.0F, 0.0F, 0.0F, 1.0F), disc.push_back(rim(i)), disc.push_back(rim(i + 1));
      }
    std::vector<Tyra::Color> many;
    for (int i = 0; i < kSides; i++) many.emplace_back(0.0F, 0.0F, 0.0F, dark), many.emplace_back(0.0F, 0.0F, 0.0F, 0.0F), many.emplace_back(0.0F, 0.0F, 0.0F, 0.0F);
    const float w = static_cast<float>(wide);
    const float whole[16] = {w, 0, 0, 0, 0, 1, 0, 0, 0, 0, w, 0, static_cast<float>(p.at.x), static_cast<float>(p.floor) + 0.02F, static_cast<float>(p.at.z), 1};
    Tyra::M4x4 at(whole);
    Tyra::StaPipInfoBag info;
    Tyra::StaPipColorBag color;
    Tyra::StaPipBag bag;
    info.blendingEnabled = true;
    info.zTestType = Tyra::PipelineZTest_TestOnly;
    color.many = many.data();
    bag.color = &color;
    bag.count = static_cast<u32>(disc.size());
    bag.vertices = disc.data();
    put(core, bag, info, at, nullptr);
  }

  std::map<std::shared_ptr<const op::Picture>, std::unique_ptr<Tyra::Texture>> pictures_;
  std::array<float, 18> light_{};
};

class Game final : public op::World {
 public:
  ScriptContext* ctx = nullptr;
  bool holds = false, hides = false;
  Props props;
  unsigned int generation = 0;  // of the scene the props are in

  /** A scene was loaded: which things there are. */
  void look_around() {
    index_.clear(), names_.clear(), props.all.clear();
    generation = ctx->sceneGeneration;
    for (const omni_names::Name* n = omni_names::Objects; n->name; ++n)
      if (n->a == ctx->scene && index_.emplace(n->name, n->b).second) names_[n->b] = n->name;
  }
  std::string nameOf(int index) const {
    const auto n = names_.find(index);
    return n == names_.end() ? "" : n->second;
  }

  std::vector<std::string> things() override {
    std::vector<std::string> out;
    for (const omni_names::Name* n = omni_names::Objects; n->name; ++n)
      if (n->a == ctx->scene && thing(n->name)) out.emplace_back(n->name);
    for (const auto& p : props.all) out.push_back(p.first);
    return out;
  }
  bool has(const std::string& n) override { return props.find(n) || thing(n); }
  bool where(const std::string& n, Place& p) override {
    if (const auto* own = props.find(n)) return p = own->at, true;
    const auto t = thing(n);
    if (t) p = place(t.position());
    return static_cast<bool>(t);
  }
  void move(const std::string& n, const Place& p) override {
    if (auto* own = props.find(n)) own->at = p, own->moved = true;
    else thing(n).setPosition(vec(p));
  }
  double facing(const std::string& n) override {
    const auto* own = props.find(n);
    return own ? own->yaw : thing(n).yaw();
  }
  void turn(const std::string& n, double degrees) override {
    const float yaw = tyrax::wrapDeg(static_cast<float>(degrees));
    if (auto* own = props.find(n)) own->yaw = yaw, own->lit = false;
    else thing(n).setYaw(yaw);
  }
  bool seen(const std::string& n) override {
    const auto* own = props.find(n);
    return own ? own->shown : thing(n).visible();
  }
  void show(const std::string& n, bool on) override {
    if (auto* own = props.find(n)) own->shown = on;
    else thing(n).setVisible(on);
  }
  void color(const std::string& n, double r, double g, double b) override {
    if (auto* own = props.find(n)) own->color = {r, g, b}, own->lit = false;
    else thing(n).setColor(vec({r, g, b}));
  }
  void animate(const std::string& n, const std::string& clip, bool loop, double speed, double fade) override {
    if (auto* own = props.find(n)) {
      const int k = own->model->clip(clip);
      if (k < 0 && !clip.empty()) return;
      if (k == own->is.clip && loop && own->loop) return void(own->speed = speed);  // it goes on
      own->was = own->is, own->is = {k, speed < 0 ? own->model->length(k) : 0};
      own->loop = loop, own->speed = speed, own->fade = fade, own->mix = fade > 0 ? 0 : 1, own->posed = false;
      return;
    }
    thing(n).playAnimation(clip.c_str(), loop, static_cast<float>(speed), static_cast<float>(fade));
  }
  void talk(const std::string& n, double seconds) override {
    if (thing(n)) talkFor(*ctx, thing(n).index(), static_cast<float>(seconds));
  }
  void emote(const std::string& n, int which, double seconds) override {
    if (thing(n)) faceFor(*ctx, thing(n).index(), which, static_cast<float>(seconds));
  }

  bool add(const std::string& n, std::shared_ptr<const op::Model> model, const Place& at) override {
    Props::Prop p;
    p.model = std::move(model), p.at = at;
    props.all[n] = std::move(p);
    return true;
  }
  void remove(const std::string& n) override { props.all.erase(n); }
  void size(const std::string& n, double much) override {
    if (auto* own = props.find(n)) own->size = much;
  }
  void usable(const std::string& n, bool on) override {
    if (auto* own = props.find(n)) own->usable = on;
  }
  std::vector<std::string> clips(const std::string& n) override {
    const auto* own = props.find(n);
    return own ? own->model->clips : std::vector<std::string>();
  }
  bool play(const std::shared_ptr<const op::Sound>& s, int volume) override {
    auto& it = sounds_[s];
    if (!it) {
      it = std::make_unique<Loud>();
      it->bytes = s->packed();
      if (audsrv_load_adpcm(&it->engines, it->bytes.data(), static_cast<int>(it->bytes.size())) != 0) it->bytes.clear();
    }
    if (it->bytes.empty()) return false;
    const int ch = tyrax::detail::pickSfxChannel(*ctx, 0);
    if (ch < 0) return false;
    auto& voices = ctx->engine->audio.adpcm;
    voices.setVolume(static_cast<u8>(volume * ctx->sfxVolume / 100), static_cast<s8>(ch));
    voices.forcePlay(&it->engines, static_cast<s8>(ch));
    return true;
  }
  bool playFile(const std::string& path) override {
    auto& song = ctx->engine->audio.song;
    song.stop();
    song.load(path);
    song.inLoop = true;
    song.setVolume(100);
    song.play();
    return true;
  }

  Place player() override {
    if (const auto p = tyrax::playerObject(*ctx)) return place(p.position());
    const Place e = eye();
    return {e.x, ground(e.x, e.z), e.z};
  }
  Place eye() override { return place(tyrax::playerPosition(*ctx)); }
  Place look() override { return place(tyrax::playerLook(*ctx)); }
  void putPlayer(const Place& p, double yaw) override { tyrax::teleportPlayer(*ctx, vec(p), static_cast<float>(yaw)); }
  void hold(bool on) override {
    holds = on;
    if (!on) tyrax::setPlayerInput(*ctx, true);
  }

  bool camera(const Place& eye, const Place& at) override {
    if (ctx->cameraOverride && ctx->cameraSource != mine()) return false;
    tyrax::setCamera(*ctx, vec(eye), vec(at), mine());
    return true;
  }
  void freeCamera() override {
    if (ctx->cameraSource != mine()) return;
    tyrax::releaseCamera(*ctx);
    ctx->cameraSource = 0;
  }
  void shake(double much, double seconds) override { tyrax::cameraShake(*ctx, static_cast<float>(much), static_cast<float>(seconds)); }
  void fade(double dark) override { tyrax::setFade(*ctx, static_cast<float>(dark)); }
  void hud(bool on) override {
    hides = !on;
    if (on) ctx->hudSuppressed = false;
  }
  bool onScreen(const Place& p, double& x, double& y) override {
    // As pc_platform.cpp's drawStaticBag places a corner.
    auto& core = ctx->engine->renderer.core;
    const auto& s = core.getSettings();
    if (!core.renderer3D.has3D()) return false;  // before the first picture
    const float* m = core.renderer3D.getViewProj().data;
    const auto row = [&](int k) { return static_cast<double>(m[k]) * p.x + m[4 + k] * p.y + m[8 + k] * p.z + m[12 + k]; };
    const double w = row(3);
    if (w < 0.05) return false;
    int wide = 1, tall = 1;
    glfwGetFramebufferSize(Tyra::Platform::Pc::window(), &wide, &tall);
    const double window = static_cast<double>(wide) / std::max(tall, 1);
    x = 0.5 + 0.5 * row(0) / w * s.getProjectionScale() / s.getRasterWidthF() * s.getWindowAspect() / window;
    y = 0.5 + 0.5 * row(1) / w * s.getProjectionScale() / s.getRasterHeightF();
    return true;
  }

  double ground(double x, double z) override { return tyrax::terrainHeight(*ctx, static_cast<float>(x), static_cast<float>(z)); }
  bool ray(const Place& from, const Place& way, double far, double radius, const std::string& skip, op::Hit& h) override {
    const auto r = tyrax::raycast(*ctx, vec(from), vec(way), static_cast<float>(far), static_cast<float>(radius), thing(skip).index());
    double near = r.hit ? r.distance : far;
    if (const std::string own = props.ray(from, way, near, radius, skip); !own.empty()) {
      const double len = std::hypot(way.x, way.y, way.z);
      h = {near, {from.x + way.x / len * near, from.y + way.y / len * near, from.z + way.z / len * near}, own};
      return true;
    }
    if (!r.hit) return false;
    h.far = r.distance, h.at = place(r.point), h.thing = r.object ? nameOf(r.object.index()) : "";
    return true;
  }

  std::string scene() override {
    for (const omni_names::Name* n = omni_names::Scenes; n->name; ++n)
      if (n->a == ctx->scene) return n->name;
    return "";
  }
  std::vector<std::string> scenes() override { return every(omni_names::Scenes); }
  bool go(const std::string& n) override {
    const int k = find(omni_names::Scenes, n);
    if (k >= 0) ctx->requestScene = k;
    return k >= 0;
  }
  std::vector<std::string> values() override { return every(omni_names::SaveValues); }
  bool value(const std::string& n, double& v) override {
    const int k = find(omni_names::SaveValues, n);
    if (k < 0 || k >= ctx->saveValueCount) return false;
    v = ctx->saveValues[k];
    return true;
  }
  bool setValue(const std::string& n, double v) override {
    const int k = find(omni_names::SaveValues, n);
    if (k < 0 || k >= ctx->saveValueCount) return false;
    ctx->saveValues[k] = static_cast<float>(v);
    return true;
  }
  bool send(const std::string& n, double v) override {
    const int k = find(omni_names::Events, n);
    if (k >= 0) tyrax::sendEvent({k}, static_cast<float>(v));
    return k >= 0;
  }
  bool sound(const std::string& n, int volume) override {
    const int k = find(omni_names::Sounds, n);
    return k >= 0 && tyrax::playSound(*ctx, {k}, volume) >= 0;
  }
  bool music(const std::string& n) override {
    if (n.empty()) return tyrax::stopMusic(*ctx), true;
    for (const omni_names::Name* m = omni_names::Music; m->name; ++m)
      if (n == m->name) return tyrax::playMusic(*ctx, {m->path}), true;
    return false;
  }

  bool pressed(const std::string& n) override { return tyrax::actionPressed(*ctx, {find(omni_names::Actions, n)}); }
  bool held(const std::string& n) override { return tyrax::actionHeld(*ctx, {find(omni_names::Actions, n)}); }
  bool key(const std::string& n) override {
    GLFWwindow* w = Tyra::Platform::Pc::window();
    for (int k = GLFW_KEY_SPACE; w && k <= GLFW_KEY_LAST; k++)
      if (keyName(k) == n && glfwGetKey(w, k) == GLFW_PRESS) return true;
    return false;
  }

 private:
  static uintptr_t mine() { return reinterpret_cast<uintptr_t>(&kMine); }
  tyrax::ObjectRef thing(const std::string& n) const {
    const auto i = index_.find(n);
    if (i == index_.end()) return {};
    const auto o = tyrax::object(*ctx, i->second);
    return o.active() ? o : tyrax::ObjectRef();
  }
  struct Loud {
    std::vector<uint8_t> bytes;  // the engine reads them for as long as it plays
    audsrv_adpcm_t engines{};
  };
  std::map<std::shared_ptr<const op::Sound>, std::unique_ptr<Loud>> sounds_;
  std::unordered_map<std::string, int> index_;
  std::unordered_map<int, std::string> names_;
};

/** The marks of all plugins over the finished picture, in textures of
 * Screen::kTile, the largest kind the engine takes gladly. */
class Overlay {
 public:
  void draw(Tyra::RendererCore* core, std::vector<op::Mark> marks) {
    int w = 0, h = 0;
    glfwGetFramebufferSize(Tyra::Platform::Pc::window(), &w, &h);
    if (w <= 0 || h <= 0) return;
    if (w != wide_ || h != tall_ || marks != was_) {
      screen_.draw(marks, w, h);
      if (w != wide_ || h != tall_) textures_.clear();
      wide_ = w, tall_ = h, was_ = std::move(marks);
      textures_.resize(screen_.tiles().size());
      for (size_t k = 0; k < textures_.size(); k++)
        if (screen_.tiles()[k].fresh && screen_.tiles()[k].used) fill(k);
    }
    // A sprite is placed in the raster the game draws in, over the window.
    const float sx = core->getSettings().getWidth() / static_cast<float>(w), sy = core->getSettings().getHeight() / static_cast<float>(h);
    const float size = op::Screen::kTile;
    Tyra::Sprite s;
    s.mode = Tyra::MODE_STRETCH;
    s.size = Tyra::Vec2(size, size), s.drawSize = Tyra::Vec2(size * sx, size * sy);
    for (size_t k = 0; k < textures_.size(); k++) {
      if (!screen_.tiles()[k].used) continue;
      s.position = Tyra::Vec2(static_cast<float>(k % screen_.across()) * size * sx, static_cast<float>(k / screen_.across()) * size * sy);
      Tyra::Platform::Pc::drawSprite(core, s, textures_[k].get());
    }
  }

 private:
  void fill(size_t k) {
    if (!textures_[k]) textures_[k] = texture(op::Screen::kTile, op::Screen::kTile, Tyra::Clamp);
    dots(textures_[k].get(), screen_.tiles()[k].rgba);
    Tyra::Platform::Pc::forgetTexture(textures_[k].get());
  }
  op::Screen screen_;
  std::vector<op::Mark> was_;
  std::vector<std::unique_ptr<Tyra::Texture>> textures_;
  int wide_ = 0, tall_ = 0;
};

struct Running {
  Game game;
  op::Plugins plugins{game};
  Overlay overlay;
  std::vector<std::pair<bool, std::string>> keys;  // {typed text?, which}
  int idle = 0;                                    // pictures since the scripts last ran
  GLFWkeyfun keyBefore = nullptr;
  GLFWcharfun charBefore = nullptr;
};
Running* running = nullptr;  // for as long as the program runs

void onKey(GLFWwindow* w, int key, int code, int what, int mods) {
  if (running->keyBefore) running->keyBefore(w, key, code, what, mods);
  // Held keys repeat only for somebody who types.
  if (what == GLFW_PRESS || (what == GLFW_REPEAT && running->plugins.typing()))
    if (const std::string n = keyName(key); !n.empty()) running->keys.emplace_back(false, n);
}
void onChar(GLFWwindow* w, unsigned int c) {
  if (running->charBefore) running->charBefore(w, c);
  if (!running->plugins.typing()) return;
  std::string s;
  if (c < 0x80) s = static_cast<char>(c);
  else if (c < 0x800) s = {static_cast<char>(0xc0 | c >> 6), static_cast<char>(0x80 | (c & 63))};
  else if (c < 0x10000) s = {static_cast<char>(0xe0 | c >> 12), static_cast<char>(0x80 | (c >> 6 & 63)), static_cast<char>(0x80 | (c & 63))};
  else s = {static_cast<char>(0xf0 | c >> 18), static_cast<char>(0x80 | (c >> 12 & 63)), static_cast<char>(0x80 | (c >> 6 & 63)), static_cast<char>(0x80 | (c & 63))};
  running->keys.emplace_back(true, s);
}
void drawScene(Tyra::RendererCore* core) {
  // Also behind a menu; not in the first pictures of another scene.
  Game& game = running->game;
  if (!game.props.all.empty() && game.generation == game.ctx->sceneGeneration) game.props.draw(core, *game.ctx);
}
void drawOverlay(Tyra::RendererCore* core) {
  // A menu, a loading screen: the scripts rest, and so do their boxes and keys.
  const bool rests = ++running->idle > 5;
  Tyra::Platform::Pc::overlay().typing = !rests && running->plugins.typing();
  if (!rests) running->overlay.draw(core, running->plugins.marks());
}

std::string pluginsFolder() {
  if (const char* e = std::getenv("TYRA_PC_PLUGINS")) return e;
  std::error_code no;
  // Next to the game; or in its project, when it is run from bin/.
  for (const char* p : {"plugins", "../plugins"})
    if (std::filesystem::is_directory(p, no)) return p;
  return "";
}

class PluginHost : public Script {
 public:
  void init(ScriptContext& ctx) override {
    const std::string folder = pluginsFolder();
    if (folder.empty() || running) return;
    running = new Running;
    running->game.ctx = &ctx;
    const char* saves = std::getenv("TYRA_PC_SAVE_DIR");
    running->game.look_around();
    running->plugins.size(op::kTall * aspect());
    running->plugins.start(folder, std::string(saves && *saves ? saves : "pc-memcard") + "/plugins.json");
    if (!running->plugins.any()) return;
    GLFWwindow* w = Tyra::Platform::Pc::window();
    running->keyBefore = glfwSetKeyCallback(w, onKey);
    running->charBefore = glfwSetCharCallback(w, onChar);
    Tyra::Platform::Pc::overlay().draw = drawOverlay;
    Tyra::Platform::Pc::overlay().scene = drawScene;
    std::atexit([] { running->plugins.keep(); });
  }

  void update(ScriptContext& ctx) override {
    if (!running || !running->plugins.any()) return;
    Game& game = running->game;
    op::Plugins& all = running->plugins;
    game.ctx = &ctx;
    running->idle = 0;
    all.size(op::kTall * aspect());
    if (first_ || generation_ != ctx.sceneGeneration) {
      first_ = false, generation_ = ctx.sceneGeneration;
      game.look_around();
      all.happened("start", op::table({{"scene", op::words(game.scene())}}));
    }
    for (const auto& [typed, what] : std::exchange(running->keys, {})) {
      if (typed) all.happened("typed", op::table({{"text", op::words(what)}}));
      else all.happened("key", op::table({{"key", op::words(what)}}));
    }
    if (const std::string n = ctx.usedObject >= 0 ? game.nameOf(ctx.usedObject) : beside(ctx); !n.empty())
      all.happened("used", op::table({{"thing", op::words(n)}}));
    for (const omni_names::Name* n = omni_names::Events; n->name; ++n)
      if (float v = 0; tyrax::eventReceived({n->a}, &v)) all.happened("event", op::table({{"name", op::words(n->name)}, {"value", op::number(v)}}));
    const double dt = std::clamp(static_cast<double>(tyrax::dt()), 0.0, 0.25);
    game.props.step(dt);
    all.step(dt);
    // Asked for every frame: a scene that loads, or the game itself, forgets.
    if (game.holds) tyrax::setPlayerInput(ctx, false);
    if (game.hides) ctx.hudSuppressed = true;
  }

 private:
  /** The game looks for what is used from its camera, which in third person
   * stands too far back to reach anything small. For plugins it is also what
   * the player's figure stands next to: the nearest usable thing, or "". */
  static std::string beside(ScriptContext& ctx) {
    Game& game = running->game;
    if (running->plugins.busy() || !game.pressed("use")) return "";
    const auto p = tyrax::playerObject(ctx);
    const auto eye = tyrax::playerPosition(ctx);
    const bool behind = p && tyrax::distance(p.position(), eye) >= 2.5F;
    std::string best;
    double near = behind ? 2.2 : 3;
    for (int i = 0; behind && i < ctx.objectCount; i++) {
      const auto o = tyrax::object(ctx, i);
      if (!o.active() || !o.visible() || !o.usable()) continue;
      if (const double d = tyrax::distanceXZ(o.position(), p.position()); d < near) near = d, best = game.nameOf(i);
    }
    // What plugins brought the game doesn't know: from the eyes too.
    const Place from = behind ? place(p.position()) : place(eye), way = game.look();
    for (const auto& [n, own] : game.props.all) {
      if (!own.shown || !own.usable) continue;
      const double x = own.at.x - from.x, z = own.at.z - from.z, d = std::hypot(x, z);
      const double ahead = behind ? 1 : (x * way.x + z * way.z) / std::max(d * std::hypot(way.x, way.z), 1e-6);
      if (d < near && std::fabs(own.at.y - from.y) < 3 && (ahead > 0.8 || d < 0.6)) near = d, best = n;
    }
    return best;
  }
  static float aspect() {
    int w = 16, h = 9;
    glfwGetFramebufferSize(Tyra::Platform::Pc::window(), &w, &h);
    return h > 0 ? static_cast<float>(w) / static_cast<float>(h) : 16.0F / 9;
  }
  bool first_ = true;
  unsigned int generation_ = 0;
};

}  // namespace

TYRA_SCRIPT(PluginHost);

TYRAX_NAMESPACE_END

#endif
