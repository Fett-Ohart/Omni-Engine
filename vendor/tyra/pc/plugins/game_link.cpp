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
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "../src/pc_internal.hpp"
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

class Game final : public op::World {
 public:
  ScriptContext* ctx = nullptr;
  bool holds = false, hides = false;

  /** A scene was loaded: which things there are. */
  void look_around() {
    index_.clear(), names_.clear();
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
    return out;
  }
  bool has(const std::string& n) override { return static_cast<bool>(thing(n)); }
  bool where(const std::string& n, Place& p) override {
    const auto t = thing(n);
    if (t) p = place(t.position());
    return static_cast<bool>(t);
  }
  void move(const std::string& n, const Place& p) override { thing(n).setPosition(vec(p)); }
  double facing(const std::string& n) override { return thing(n).yaw(); }
  void turn(const std::string& n, double degrees) override { thing(n).setYaw(tyrax::wrapDeg(static_cast<float>(degrees))); }
  bool seen(const std::string& n) override { return thing(n).visible(); }
  void show(const std::string& n, bool on) override { thing(n).setVisible(on); }
  void color(const std::string& n, double r, double g, double b) override { thing(n).setColor(vec({r, g, b})); }
  void animate(const std::string& n, const std::string& clip, bool loop, double speed, double fade) override {
    thing(n).playAnimation(clip.c_str(), loop, static_cast<float>(speed), static_cast<float>(fade));
  }
  void talk(const std::string& n, double seconds) override { talkFor(*ctx, thing(n).index(), static_cast<float>(seconds)); }
  void emote(const std::string& n, int which, double seconds) override { faceFor(*ctx, thing(n).index(), which, static_cast<float>(seconds)); }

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
    constexpr size_t bytes = op::Screen::kTile * op::Screen::kTile * 4;
    if (!textures_[k]) {
      Tyra::TextureBuilderData d;
      d.name = "plugins";
      d.width = d.height = op::Screen::kTile;
      d.data = static_cast<unsigned char*>(std::malloc(bytes));  // the texture frees it
      d.bpp = Tyra::bpp32;
      d.gsComponents = TEXTURE_COMPONENTS_RGBA;
      d.clut = nullptr, d.clutWidth = d.clutHeight = 0;
      textures_[k] = std::make_unique<Tyra::Texture>(&d);
      textures_[k]->setWrapSettings(Tyra::Clamp, Tyra::Clamp);
    }
    unsigned char* to = textures_[k]->core->data;
    const std::vector<uint8_t>& from = screen_.tiles()[k].rgba;
    for (size_t i = 0; i < bytes; i++) to[i] = i % 4 == 3 ? static_cast<unsigned char>((from[i] + 1) / 2) : from[i];  // 128 = opaque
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
    if (const int used = ctx.usedObject >= 0 ? ctx.usedObject : beside(ctx); used >= 0)
      if (const std::string n = game.nameOf(used); !n.empty()) all.happened("used", op::table({{"thing", op::words(n)}}));
    for (const omni_names::Name* n = omni_names::Events; n->name; ++n)
      if (float v = 0; tyrax::eventReceived({n->a}, &v)) all.happened("event", op::table({{"name", op::words(n->name)}, {"value", op::number(v)}}));
    all.step(std::clamp(static_cast<double>(tyrax::dt()), 0.0, 0.25));
    // Asked for every frame: a scene that loads, or the game itself, forgets.
    if (game.holds) tyrax::setPlayerInput(ctx, false);
    if (game.hides) ctx.hudSuppressed = true;
  }

 private:
  /** The game looks for what is used from its camera, which in third person
   * stands too far back to reach anything small. For plugins it is also what
   * the player's figure stands next to: the nearest usable thing, or -1. */
  static int beside(ScriptContext& ctx) {
    const auto p = tyrax::playerObject(ctx);
    if (!p || running->plugins.busy() || tyrax::distance(p.position(), tyrax::playerPosition(ctx)) < 2.5F || !running->game.pressed("use")) return -1;
    int best = -1;
    float near = 2.2F;
    for (int i = 0; i < ctx.objectCount; i++) {
      const auto o = tyrax::object(ctx, i);
      if (!o.active() || !o.visible() || !o.usable()) continue;
      if (const float d = tyrax::distanceXZ(o.position(), p.position()); d < near) near = d, best = i;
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
