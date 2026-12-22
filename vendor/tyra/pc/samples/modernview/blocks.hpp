// The scene's logic blocks, facts and rules (rpg/logic) in the walking window:
// what the player sees and does goes in, and what the blocks change comes out.
// Included by main.cpp after World.
#pragma once

#include <deque>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "logic/runner.hpp"

class Blocks : public rpg::logic::Stage {
 public:
  using Spot = rpg::logic::Spot;
  using Ref = rpg::logic::Ref;

  explicit Blocks(World& w) : world(w) {}

  Spot me;                         // the feet; moved by TeleportPlayer
  bool moved = false;
  double lookYaw = 0;
  std::function<bool(const std::string&, bool)> button;  // a pad button: down, or just pressed
  std::string note;                // what the player should know about all this
  std::string canUse;              // the thing E would use

  bool start(const std::string& folder) {
    std::string scene;
    if (std::ifstream f(folder + "/scene.txt"); f) std::getline(f, scene);
    if (!project.load(folder)) return false;
    for (const auto& p : project.problems) std::printf("blocks: %s\n", p.c_str());
    bool any = !project.rules.empty();
    for (const auto& t : project.things) {
      if (t.scene != scene) continue;
      any = any || !t.nodes.empty();
      Actor a;
      a.of = &t, a.at = spot(t.at), a.turn = spot(t.turn), a.size = spot(t.scale);
      for (const auto& n : t.nodes)
        if (n.type == "OnUsed") (n.str.empty() ? a.useful : pointed[n.str]) = true;
      cast.push_back(a);
    }
    for (auto& a : cast)
      if (pointed.contains(a.of->name)) a.useful = true;
    if (!any) return false;
    runner.emplace(project, facts, *this, static_cast<unsigned>(std::time(nullptr)));
    runner->start(scene);
    return true;
  }

  // The keyboard, looked at once a picture: a quick tap is only told once.
  bool listen(int asked) {
    GLFWwindow* win = Tyra::Platform::Pc::window();
    for (int k = GLFW_KEY_SPACE; k <= GLFW_KEY_LAST; k++) was[k] = now[k], now[k] = glfwGetKey(win, k) == GLFW_PRESS;
    return now[asked];
  }

  // One step. `use`: E went down.
  void step(double dt, bool use) {
    using_ = -1;
    canUse.clear();
    double least = 1e9;
    Ref near = -1;
    for (std::size_t k = 0; k < cast.size(); k++) {
      const Actor& a = cast[k];
      if (!a.useful || !a.here || !a.shown) continue;
      const double wide = std::max({std::fabs(a.size.x), std::fabs(a.size.z), 0.5}) / 2;
      const double dx = a.at.x - me.x, dz = a.at.z - me.z, far = std::hypot(dx, dz) - wide;
      // In front of the character, or right beside them.
      const double ahead = dx * std::sin(lookYaw) + dz * std::cos(lookYaw);
      if (far < 2.2 && far < least && (ahead > 0 || far < 0.8) && std::fabs(a.at.y - me.y) < std::fabs(a.size.y) + 2.5) least = far, near = static_cast<Ref>(k);
    }
    if (near >= 0) canUse = cast[static_cast<std::size_t>(near)].of->name;
    if (use) using_ = near;
    fall(dt);
    runner->step(dt);
    if (dirty) send();
  }

  // What the blocks say on the screen, where they want it.
  void draw(float w, float h) const {
    const float size = std::max(1.5F, h / 480.0F);
    for (const auto& [slot, t] : words) M::label(t.text, at(t.x, w, t.text, size * scale(t)), static_cast<float>(t.y) * h, size * scale(t));
    if (!canUse.empty()) {
      const std::string s = "E  use " + canUse;
      M::label(s, at(0.5, w, s, size * 1.2F), h * 0.72F, size * 1.2F);
    }
    if (!note.empty()) M::label(note, 20, h - 30 * size, size);
  }

  // Said once each, for the log.
  void report() const {
    if (!runner) return;
    for (const auto& [type, times] : runner->missing()) std::printf("blocks: \"%s\" does nothing here yet (%d times)\n", type.c_str(), times);
    for (const auto& p : runner->problems) std::printf("blocks: %s\n", p.c_str());
  }
  double fact(const std::string& n) const { return runner ? runner->fact(n) : 0; }
  bool missing() const { return runner && !runner->missing().empty(); }
  std::string missingNames() const {
    std::string s;
    for (const auto& [type, times] : runner->missing()) s += (s.empty() ? "" : ", ") + type;
    return s;
  }

  // --- Stage
  Ref find(const std::string& n) override {
    for (std::size_t k = 0; k < cast.size(); k++)
      if (cast[k].here && cast[k].of->name == n) return static_cast<Ref>(k);
    return -1;
  }
  std::vector<Ref> named(const std::string& n) override {
    std::vector<Ref> v;
    for (std::size_t k = 0; k < cast.size(); k++)
      if (cast[k].here && cast[k].of->name.starts_with(n)) v.push_back(static_cast<Ref>(k));
    return v;
  }
  bool here(Ref r) override { return a(r).here; }
  Spot where(Ref r) override { return a(r).at; }
  void place(Ref r, const Spot& s) override { a(r).at = s, touch(r); }
  Spot player() override { return {me.x, me.y + 0.9, me.z}; }
  Spot playerLook() override { return {std::sin(lookYaw), 0, std::cos(lookYaw)}; }
  void movePlayer(const Spot& s) override { me = s, moved = true; }
  Spot turn(Ref r) override { return a(r).turn; }
  void setTurn(Ref r, const Spot& s) override { a(r).turn = s, touch(r); }
  Spot size(Ref r) override { return a(r).size; }
  void setSize(Ref r, const Spot& s) override { a(r).size = s, touch(r); }
  bool visible(Ref r) override { return a(r).shown; }
  void show(Ref r, bool on) override {
    if (a(r).shown != on) a(r).shown = on, touch(r);
  }
  void colour(Ref r, double x, double y, double z) override { a(r).tint = {x, y, z}, a(r).tinted = true, touch(r); }
  Spot speed(Ref r) override { return a(r).speed; }
  void setSpeed(Ref r, const Spot& s) override { a(r).speed = s; }
  void usable(Ref r, bool on) override { a(r).useful = on; }
  Ref copy(Ref r, const Spot& s, double seconds) override {
    if (cast.size() > 2000) return -1;
    Actor n = a(r);
    n.at = s, n.copied = true, n.changed = true, n.shown = n.here = true, n.left = seconds, dirty = true;
    cast.push_back(n);
    return static_cast<Ref>(cast.size() - 1);
  }
  void remove(Ref r) override { a(r).here = false, touch(r); }
  double land(double x, double z) override { return world.land.at(static_cast<float>(x), static_cast<float>(z)); }
  bool used(Ref r) override { return r == using_; }
  bool pressed(const std::string& kind, const std::string& name) override { return keys(kind, name, true); }
  bool holding(const std::string& kind, const std::string& name) override { return keys(kind, name, false); }
  void say(const Words& w) override {
    // Two at the same spot can't be read: the newer one takes it.
    std::erase_if(words, [&](const auto& o) { return o.first != w.slot && std::fabs(o.second.x - w.x) < 0.02 && std::fabs(o.second.y - w.y) < 0.02; });
    words[w.slot] = w;
  }
  void hush(const std::string& slot) override { words.erase(slot); }
  void log(const std::string& s) override { std::printf("blocks: %s\n", s.c_str()); }
  void go(const std::string& s) override { note = "Here the blocks would go to the scene \"" + s + "\". This window stays in this one."; }

 private:
  struct Actor {
    const rpg::logic::Thing* of = nullptr;
    Spot at, turn, size, speed, tint;
    bool here = true, shown = true, useful = false, tinted = false, copied = false, changed = false;
    double left = 0;  // a copy's seconds to live, 0 = for good
  };
  World& world;
  rpg::logic::Project project;
  rpg::Facts facts;
  std::optional<rpg::logic::Runner> runner;
  std::deque<Actor> cast;
  std::map<std::string, bool> pointed;
  std::map<std::string, Words> words;
  Ref using_ = -1;
  bool dirty = false;
  bool was[GLFW_KEY_LAST + 1] = {}, now[GLFW_KEY_LAST + 1] = {};

  static Spot spot(const double* v) { return {v[0], v[1], v[2]}; }
  static float scale(const Words& w) { return std::clamp(static_cast<float>(w.size) / 16.0F, 0.5F, 4.0F); }
  static float at(double x, float w, const std::string& s, float size) {
    return std::max(8.0F, static_cast<float>(x) * w - static_cast<float>(s.size()) * 4 * size);
  }
  Actor& a(Ref r) { return cast[static_cast<std::size_t>(r)]; }
  void touch(Ref r) { a(r).changed = dirty = true; }

  bool key(int k, bool fresh) const { return k >= 0 && k <= GLFW_KEY_LAST && now[k] && !(fresh && was[k]); }
  bool keys(const std::string& kind, const std::string& name, bool fresh) {
    if (kind == "button") return button && button(name, fresh);
    if (kind == "key") return key(byName(name), fresh);
    const auto a = project.actions.find(name);
    if (a == project.actions.end()) return false;
    for (const auto& t : a->second)
      if ((t.key && key(byCode(t.key), fresh)) || (!t.button.empty() && button && button(t.button, fresh))) return true;
    return false;
  }
  // The number a USB keyboard sends -> GLFW's.
  static int byCode(int c) {
    if (c >= 4 && c <= 29) return GLFW_KEY_A + c - 4;
    if (c >= 30 && c <= 38) return GLFW_KEY_1 + c - 30;
    if (c >= 58 && c <= 69) return GLFW_KEY_F1 + c - 58;
    static const std::map<int, int> k = {{39, GLFW_KEY_0}, {40, GLFW_KEY_ENTER}, {41, GLFW_KEY_ESCAPE}, {42, GLFW_KEY_BACKSPACE},
                                         {43, GLFW_KEY_TAB}, {44, GLFW_KEY_SPACE}, {79, GLFW_KEY_RIGHT}, {80, GLFW_KEY_LEFT},
                                         {81, GLFW_KEY_DOWN}, {82, GLFW_KEY_UP}, {224, GLFW_KEY_LEFT_CONTROL}, {225, GLFW_KEY_LEFT_SHIFT},
                                         {226, GLFW_KEY_LEFT_ALT}, {228, GLFW_KEY_RIGHT_CONTROL}, {229, GLFW_KEY_RIGHT_SHIFT}};
    const auto f = k.find(c);
    return f == k.end() ? -1 : f->second;
  }
  static int byName(std::string n) {
    for (char& c : n) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (n.size() == 1 && ((n[0] >= 'A' && n[0] <= 'Z') || (n[0] >= '0' && n[0] <= '9'))) return n[0];
    if (n.size() > 1 && n[0] == 'F' && std::atoi(n.c_str() + 1) > 0) return GLFW_KEY_F1 + std::atoi(n.c_str() + 1) - 1;
    static const std::map<std::string, int> k = {{"SPACE", GLFW_KEY_SPACE}, {"ENTER", GLFW_KEY_ENTER}, {"TAB", GLFW_KEY_TAB},
                                                 {"UP", GLFW_KEY_UP}, {"DOWN", GLFW_KEY_DOWN}, {"LEFT", GLFW_KEY_LEFT}, {"RIGHT", GLFW_KEY_RIGHT},
                                                 {"BACKSPACE", GLFW_KEY_BACKSPACE}};
    const auto f = k.find(n);
    return f == k.end() ? -1 : f->second;
  }

  // Things that were pushed fly, fall and come to rest. Simple on purpose:
  // the walking window is for trying blocks, not for physics.
  void fall(double dt) {
    for (std::size_t k = 0; k < cast.size(); k++) {
      Actor& q = cast[k];
      if (!q.here) continue;
      if (q.copied && q.left > 0 && (q.left -= dt) <= 0) {
        remove(static_cast<Ref>(k));
        continue;
      }
      if (q.speed.x == 0 && q.speed.y == 0 && q.speed.z == 0) continue;
      const double floor = land(q.at.x, q.at.z) + std::fabs(q.size.y) / 2;
      if (q.of->physics) q.speed.y -= 9.81 * dt;
      q.at.x += q.speed.x * dt, q.at.y += q.speed.y * dt, q.at.z += q.speed.z * dt;
      if (q.of->physics && q.at.y <= floor) {
        q.at.y = floor, q.speed.y = q.speed.y < -1.5 ? -q.speed.y * 0.35 : 0;
        const double slow = std::max(0.0, 1 - 4 * dt);
        q.speed.x *= slow, q.speed.z *= slow;
        if (std::hypot(q.speed.x, q.speed.z) < 0.05 && q.speed.y == 0) q.speed = {};
      }
      touch(static_cast<Ref>(k));
    }
  }

  void send() {
    dirty = false;
    world.changes.clear(), world.copies.clear();
    for (const Actor& q : cast) {
      if (!q.changed || (q.copied && !q.here)) continue;
      World::Change c;
      c.shown = q.here && q.shown, c.tinted = q.tinted;
      c.tint[0] = static_cast<float>(q.tint.x), c.tint[1] = static_cast<float>(q.tint.y), c.tint[2] = static_cast<float>(q.tint.z);
      matrix(q, c.m);
      if (q.copied) world.copies.push_back({q.of->name, c});
      else world.changes[q.of->name] = c;
    }
    world.placeThings();
  }
  // As modernObjectMatrix in the editor: scale, turn about x, y, z, move.
  static void matrix(const Actor& q, float m[16]) {
    const double r = 3.14159265358979 / 180;
    const double cx = std::cos(q.turn.x * r), sx = std::sin(q.turn.x * r), cy = std::cos(q.turn.y * r), sy = std::sin(q.turn.y * r);
    const double cz = std::cos(q.turn.z * r), sz = std::sin(q.turn.z * r);
    const double t[3][3] = {{cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx}, {sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx}, {-sy, cy * sx, cy * cx}};
    const double s[3] = {q.size.x, q.size.y, q.size.z}, p[3] = {q.at.x, q.at.y, q.at.z};
    for (int c = 0; c < 3; c++) {
      for (int k = 0; k < 3; k++) m[c * 4 + k] = static_cast<float>(t[k][c] * s[c]);
      m[c * 4 + 3] = 0, m[12 + c] = static_cast<float>(p[c]);
    }
    m[15] = 1;
  }
};
