// Licensed under Apache License 2.0
#include "script.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <cstdio>
#include <cstdlib>

// Built as C++, so an error unwinds and nothing on the way is left behind.
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"

namespace omni::plugins {

namespace {

using Type = Value::Type;

constexpr size_t kMemory = 32 << 20;
constexpr long long kSteps = 3'000'000;  // some 20 ms
constexpr int kLook = 10'000;            // steps between two looks at that
constexpr int kDeep = 16;                // tables in tables
constexpr size_t kMarks = 4000;          // on the screen, for one plugin

void push(lua_State* L, const Value& v) {
  luaL_checkstack(L, 4, "too many tables in tables");
  switch (v.type) {
    case Type::Null: lua_pushnil(L); break;
    case Type::Bool: lua_pushboolean(L, v.boolean); break;
    case Type::Number:
      if (v.number == std::floor(v.number) && std::fabs(v.number) < 1e15) lua_pushinteger(L, static_cast<lua_Integer>(v.number));
      else lua_pushnumber(L, v.number);
      break;
    case Type::String: lua_pushlstring(L, v.str.data(), v.str.size()); break;
    case Type::Array: {
      lua_newtable(L);
      lua_Integer k = 1;
      for (const Value& i : v.arr) push(L, i), lua_rawseti(L, -2, k++);
      break;
    }
    case Type::Object:
      lua_newtable(L);
      for (const auto& [k, i] : v.obj) {
        lua_pushlstring(L, k.data(), k.size());
        push(L, i);
        lua_rawset(L, -3);
      }
  }
}

Value pull(lua_State* L, int at, int depth = 0) {
  at = lua_absindex(L, at);
  luaL_checkstack(L, 4, "too many tables in tables");
  switch (lua_type(L, at)) {
    case LUA_TNIL: return {};
    case LUA_TBOOLEAN: return yes(lua_toboolean(L, at) != 0);
    case LUA_TNUMBER: {
      const double n = lua_tonumber(L, at);
      if (!std::isfinite(n)) luaL_error(L, "a number that has no end can't be kept or told");
      return number(n);
    }
    case LUA_TSTRING: {
      size_t n = 0;
      const char* s = lua_tolstring(L, at, &n);
      return words({s, n});
    }
    case LUA_TTABLE: break;
    default: luaL_error(L, "only numbers, words, true, false and tables of them can be kept or told, not a %s", luaL_typename(L, at));
  }
  if (depth >= kDeep) luaL_error(L, "too many tables in tables, or one inside itself");
  const lua_Unsigned n = lua_rawlen(L, at);
  lua_Unsigned count = 0;
  bool named = true;
  for (lua_pushnil(L); lua_next(L, at); lua_pop(L, 1)) count++, named = named && lua_type(L, -2) == LUA_TSTRING;
  if (count && count == n) {
    Value out;
    out.type = Type::Array;
    for (lua_Unsigned k = 1; k <= n; k++) {
      lua_rawgeti(L, at, static_cast<lua_Integer>(k));
      out.arr.push_back(pull(L, -1, depth + 1));
      lua_pop(L, 1);
    }
    return out;
  }
  if (!named) luaL_error(L, "a table that is kept or told is either a list 1, 2, 3... without gaps, or has only words as names");
  // In order of name, so the same things make the same file.
  std::vector<std::string> names;
  for (lua_pushnil(L); lua_next(L, at); lua_pop(L, 1)) {
    size_t len = 0;
    const char* s = lua_tolstring(L, -2, &len);
    names.emplace_back(s, len);
  }
  std::sort(names.begin(), names.end());
  Value out = table();
  for (const std::string& k : names) {
    lua_pushlstring(L, k.data(), k.size());
    lua_rawget(L, at);
    out.obj.emplace_back(k, pull(L, -1, depth + 1));
    lua_pop(L, 1);
  }
  return out;
}

std::string word(lua_State* L, int at) {
  size_t n = 0;
  const char* s = luaL_checklstring(L, at, &n);
  return {s, n};
}

double num(lua_State* L, int at) {
  const double n = luaL_checknumber(L, at);
  if (!std::isfinite(n)) luaL_argerror(L, at, "a number that has no end");
  return n;
}

Place place(lua_State* L, int at) { return {num(L, at), num(L, at + 1), num(L, at + 2)}; }

int give(lua_State* L, const Place& p) { return lua_pushnumber(L, p.x), lua_pushnumber(L, p.y), lua_pushnumber(L, p.z), 3; }

int give(lua_State* L, const std::vector<std::string>& all) {
  lua_createtable(L, static_cast<int>(all.size()), 0);
  lua_Integer k = 1;
  for (const auto& s : all) lua_pushlstring(L, s.data(), s.size()), lua_rawseti(L, -2, k++);
  return 1;
}

bool truth(lua_State* L, int at) {
  luaL_checkany(L, at);
  return lua_toboolean(L, at) != 0;
}

}  // namespace

const std::vector<std::string>& Script::events() {
  static const std::vector<std::string> all = {"start", "frame", "draw", "used", "event", "key", "typed", "printed"};
  return all;
}

// What a script finds in `game`.
struct Script::Calls {
  static Script& me(lua_State* L) { return **static_cast<Script**>(lua_getextraspace(L)); }
  static World& world(lua_State* L) { return me(L).all_.world_; }
  [[noreturn]] static void wrong(lua_State* L, const std::string& why) {
    luaL_error(L, "%s", why.c_str());
    std::abort();  // luaL_error does not come back
  }
  static int function(lua_State* L, int at) {
    luaL_checktype(L, at, LUA_TFUNCTION);
    lua_pushvalue(L, at);
    return luaL_ref(L, LUA_REGISTRYINDEX);
  }

  // ------------------------------------------------------- when, and telling

  static int on(lua_State* L) {
    const std::string event = word(L, 1);
    const auto& known = events();
    // Messages of plugins to each other have a : in them, like talk:over.
    if (event.find(':') == std::string::npos && std::find(known.begin(), known.end(), event) == known.end()) {
      std::string all;
      for (const auto& e : known) all += (all.empty() ? "" : ", ") + e;
      wrong(L, "nothing called \"" + event + "\" ever happens. There are: " + all + ", and what plugins tell each other, with a : in it");
    }
    me(L).on_[event].push_back(function(L, 2));
    return 0;
  }
  static int timer(lua_State* L, bool once) {
    const double s = num(L, 1);
    if (!once && s < 0.05) wrong(L, "every needs at least 0.05 seconds");
    if (me(L).timers_.size() > 1000) wrong(L, "more than 1000 timers at once");
    me(L).timers_.push_back({s, s, function(L, 2), once});
    return 0;
  }
  static int every(lua_State* L) { return timer(L, false); }
  static int after(lua_State* L) { return timer(L, true); }
  static int tell(lua_State* L) {
    const std::string name = word(L, 1);
    if (name.find(':') == std::string::npos) wrong(L, "what plugins tell each other has a : in its name, like " + me(L).plugin_.info.folder + ":" + name);
    if (me(L).all_.post_.size() > 1000) wrong(L, "more than 1000 messages at once");
    me(L).all_.post_.emplace_back(name, lua_isnoneornil(L, 2) ? table() : pull(L, 2));
    return 0;
  }
  static int time(lua_State* L) { return lua_pushnumber(L, me(L).time_), 1; }

  // ------------------------------------------------------ the plugin's own

  static int setting(lua_State* L) {
    const std::string id = word(L, 1);
    for (const auto& s : me(L).plugin_.info.settings)
      if (s.id == id) return push(L, s.is), 1;
    wrong(L, "plugin.json has no setting called " + id);
  }
  static int read(lua_State* L) {
    const auto& files = me(L).plugin_.files;
    const auto f = files.find(word(L, 1));
    if (f == files.end()) return lua_pushnil(L), 1;
    lua_pushlstring(L, f->second.data(), f->second.size());
    return 1;
  }
  static int files(lua_State* L) {
    const std::string in = lua_isnoneornil(L, 1) ? "" : word(L, 1);
    std::vector<std::string> all;
    for (const auto& [path, text] : me(L).plugin_.files)
      if (path.rfind(in, 0) == 0) all.push_back(path);
    return give(L, all);
  }
  static int command(lua_State* L) {
    Script& s = me(L);
    const std::string name = word(L, 1), help = word(L, 2);
    if (name.empty() || name.find_first_of(" \t\n") != std::string::npos) wrong(L, "a command's name is one word");
    for (const Command& c : s.all_.commands())
      if (c.name == name && c.plugin != s.plugin_.info.folder) wrong(L, "there is already a command called " + name);
    s.commands_[name] = function(L, 3);
    s.helps[name] = help;
    return 0;
  }
  static int commands(lua_State* L) {
    lua_newtable(L);
    lua_Integer k = 1;
    for (const Command& c : me(L).all_.commands()) {
      push(L, table({{"name", words(c.name)}, {"help", words(c.help)}, {"plugin", words(c.plugin)}}));
      lua_rawseti(L, -2, k++);
    }
    return 1;
  }
  static int run_command(lua_State* L) {
    const std::string answer = me(L).all_.command(word(L, 1));
    lua_pushlstring(L, answer.data(), answer.size());
    return 1;
  }

  // ------------------------------------------------------------- the things

  static int thing(lua_State* L) {
    std::string name = word(L, 1);
    if (!world(L).has(name)) {
      // One it brought itself may go by its short name.
      name = me(L).plugin_.info.folder + ":" + name;
      if (!world(L).has(name)) return lua_pushnil(L), 1;
    }
    return handle(L, name);
  }
  static int handle(lua_State* L, const std::string& name) {
    lua_createtable(L, 0, 1);
    lua_pushlstring(L, name.data(), name.size());
    lua_setfield(L, -2, "name");
    luaL_setmetatable(L, "thing");
    return 1;
  }
  static std::string which(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    lua_pushliteral(L, "name");
    lua_rawget(L, 1);
    if (lua_type(L, -1) != LUA_TSTRING) wrong(L, "a thing's calls want a : before them, like guard:where()");
    std::string s = lua_tostring(L, -1);
    lua_pop(L, 1);
    return s;
  }
  template <class T>
  static std::shared_ptr<const T> brought(lua_State* L, std::map<std::string, std::shared_ptr<const T>>& all, const std::string& file) {
    auto& one = all[file];
    if (one) return one;
    std::string why;
    const std::string bytes = me(L).all_.bring(me(L).plugin_, file, why);
    if (why.empty() && !(one = T::read(bytes, why))) why = file + ": " + why;
    if (!one) wrong(L, why);
    return one;
  }
  static int add(lua_State* L) {
    Plugin& p = me(L).plugin_;
    const auto model = brought(L, p.models, word(L, 1));
    const std::string name = word(L, 2);
    if (name.empty() || name.find(':') != std::string::npos) wrong(L, "a thing needs a name, without a :");
    const std::string full = p.info.folder + ":" + name;
    if (p.things.size() >= 1000 && !p.things.count(full)) wrong(L, "more than 1000 things of its own");
    if (!world(L).add(full, model, place(L, 3))) wrong(L, "this game can't show models of plugins");
    p.things.insert(full);
    return handle(L, full);
  }
  /** Of a call that only works for what plugins brought. */
  static std::string own(lua_State* L) {
    const std::string n = which(L);
    if (n.rfind(me(L).plugin_.info.folder + ":", 0) != 0) wrong(L, "only what this plugin added with game.add can do that, not " + n);
    return n;
  }
  static int thing_remove(lua_State* L) {
    const std::string n = own(L);
    return world(L).remove(n), me(L).plugin_.things.erase(n), 0;
  }
  static int thing_size(lua_State* L) { return world(L).size(own(L), std::clamp(num(L, 2), 0.001, 1000.0)), 0; }
  static int thing_usable(lua_State* L) { return world(L).usable(own(L), truth(L, 2)), 0; }
  static int thing_clips(lua_State* L) { return give(L, world(L).clips(which(L))); }
  static int things(lua_State* L) { return give(L, world(L).things()); }
  static int thing_there(lua_State* L) { return lua_pushboolean(L, world(L).has(which(L))), 1; }
  static int thing_where(lua_State* L) {
    Place p;
    return world(L).where(which(L), p) ? give(L, p) : 0;
  }
  static int thing_move_to(lua_State* L) { return world(L).move(which(L), place(L, 2)), 0; }
  static int thing_facing(lua_State* L) { return lua_pushnumber(L, world(L).facing(which(L))), 1; }
  static int thing_turn_to(lua_State* L) { return world(L).turn(which(L), num(L, 2)), 0; }
  static int thing_seen(lua_State* L) { return lua_pushboolean(L, world(L).seen(which(L))), 1; }
  static int thing_show(lua_State* L) { return world(L).show(which(L), truth(L, 2)), 0; }
  static int thing_color(lua_State* L) {
    const uint32_t c = hue(L, 2);
    return world(L).color(which(L), (c >> 16) / 255.0, (c >> 8 & 255) / 255.0, (c & 255) / 255.0), 0;
  }
  static int thing_animate(lua_State* L) {
    const bool loop = lua_isnoneornil(L, 3) || lua_toboolean(L, 3);
    return world(L).animate(which(L), luaL_optstring(L, 2, ""), loop, luaL_optnumber(L, 4, 1), luaL_optnumber(L, 5, 0.2)), 0;
  }
  static int thing_talk(lua_State* L) { return world(L).talk(which(L), num(L, 2)), 0; }
  static int thing_mood(lua_State* L) {
    static const char* const all[] = {"calm", "smile", "angry", "surprised", "sad", nullptr};
    return world(L).emote(which(L), luaL_checkoption(L, 2, "calm", all), luaL_optnumber(L, 3, 0)), 0;
  }

  // -------------------------------------------------- the player, the camera

  static int player(lua_State* L) { return give(L, world(L).player()); }
  static int eye(lua_State* L) { return give(L, world(L).eye()); }
  static int look(lua_State* L) { return give(L, world(L).look()); }
  static int put_player(lua_State* L) { return world(L).putPlayer(place(L, 1), luaL_optnumber(L, 4, 0)), 0; }
  static int hold_player(lua_State* L) { return me(L).holding = truth(L, 1), 0; }
  static int camera(lua_State* L) {
    Script& s = me(L);
    auto& shots = s.all_.shots_;
    const auto mine = std::find_if(shots.begin(), shots.end(), [&](const auto& c) { return c.of == &s.plugin_; });
    if (lua_isnoneornil(L, 1)) {
      if (mine != shots.end()) shots.erase(mine);
      return 0;
    }
    const Place from = place(L, 1), at = place(L, 4);
    if (mine != shots.end()) mine->eye = from, mine->at = at;
    else shots.push_back({&s.plugin_, from, at});
    return 0;
  }
  static int shake(lua_State* L) { return world(L).shake(std::clamp(num(L, 1), 0.0, 100.0), std::clamp(luaL_optnumber(L, 2, 0.4), 0.0, 60.0)), 0; }
  static int fade(lua_State* L) { return me(L).fade = std::clamp(num(L, 1), 0.0, 1.0), 0; }
  static int hud(lua_State* L) { return me(L).hudOff = !truth(L, 1), 0; }
  static int on_screen(lua_State* L) {
    double x = 0, y = 0;
    if (!world(L).onScreen(place(L, 1), x, y)) return 0;
    lua_pushnumber(L, x * me(L).all_.width_), lua_pushnumber(L, y * kTall);
    return 2;
  }

  // --------------------------------------------------------------- the world

  static int ground(lua_State* L) { return lua_pushnumber(L, world(L).ground(num(L, 1), num(L, 2))), 1; }
  static int ray(lua_State* L) {
    const Place from = place(L, 1), way = place(L, 4);
    Hit h;
    if (std::hypot(way.x, way.y, way.z) < 1e-6 || !world(L).ray(from, way, std::clamp(num(L, 7), 0.0, 10000.0), luaL_optnumber(L, 8, 0), luaL_optstring(L, 9, ""), h)) return 0;
    lua_pushnumber(L, h.far);
    give(L, h.at);
    if (h.thing.empty()) lua_pushnil(L);
    else lua_pushlstring(L, h.thing.data(), h.thing.size());
    return 5;
  }
  static int scene(lua_State* L) { return lua_pushstring(L, world(L).scene().c_str()), 1; }
  static int scenes(lua_State* L) { return give(L, world(L).scenes()); }
  static int go(lua_State* L) { return lua_pushboolean(L, world(L).go(word(L, 1))), 1; }
  static int values(lua_State* L) { return give(L, world(L).values()); }
  static int value(lua_State* L) {
    const std::string name = word(L, 1);
    if (!lua_isnoneornil(L, 2)) return lua_pushboolean(L, world(L).setValue(name, num(L, 2))), 1;
    double v = 0;
    if (!world(L).value(name, v)) return lua_pushnil(L), 1;
    push(L, omni::plugins::number(v));
    return 1;
  }
  static int send(lua_State* L) { return lua_pushboolean(L, world(L).send(word(L, 1), luaL_optnumber(L, 2, 0))), 1; }
  static bool wav(const std::string& name) { return name.size() > 4 && name.compare(name.size() - 4, 4, ".wav") == 0; }
  static int sound(lua_State* L) {
    const std::string name = word(L, 1);
    const int loud = static_cast<int>(std::clamp(luaL_optnumber(L, 2, 100), 0.0, 100.0));
    if (wav(name)) return lua_pushboolean(L, world(L).play(brought(L, me(L).plugin_.sounds, name), loud)), 1;
    return lua_pushboolean(L, world(L).sound(name, loud)), 1;
  }
  static int music(lua_State* L) {
    const std::string name = luaL_optstring(L, 1, "");
    if (!wav(name)) return lua_pushboolean(L, world(L).music(name)), 1;
    const std::string at = me(L).all_.where(me(L).plugin_, name);
    if (at.empty()) wrong(L, "there is no " + name + " in the plugin's folder");
    std::string head(4096, 0);
    std::ifstream f(at, std::ios::binary);
    f.read(head.data(), static_cast<std::streamsize>(head.size()));
    head.resize(static_cast<size_t>(f.gcount()));
    if (!Sound::streams(head)) wrong(L, name + ": save music as a plain WAV, 8 or 16 bit, up to 48000 Hz");
    return lua_pushboolean(L, world(L).playFile(at)), 1;
  }

  // ------------------------------------------------------------------- keys

  static int pressed(lua_State* L) { return lua_pushboolean(L, world(L).pressed(word(L, 1))), 1; }
  static int held(lua_State* L) { return lua_pushboolean(L, world(L).held(word(L, 1))), 1; }
  static int key(lua_State* L) { return lua_pushboolean(L, world(L).key(word(L, 1))), 1; }
  static int typing(lua_State* L) { return me(L).typing = truth(L, 1), 0; }

  // ------------------------------------------------------------- the screen

  static uint32_t hue(lua_State* L, int at) {
    const std::string s = word(L, at);
    char* end = nullptr;
    const unsigned long c = s.size() == 7 && s[0] == '#' && std::isxdigit(static_cast<unsigned char>(s[1])) ? std::strtoul(s.c_str() + 1, &end, 16) : 0;
    if (!end || *end) wrong(L, "a colour looks like \"#ffcc00\", not \"" + s + "\"");
    return static_cast<uint32_t>(c);
  }
  static float option(lua_State* L, int at, const char* name, double other, double low, double high) {
    if (lua_isnoneornil(L, at)) return static_cast<float>(other);
    luaL_checktype(L, at, LUA_TTABLE);
    if (lua_getfield(L, at, name) != LUA_TNIL) other = num(L, -1);
    lua_pop(L, 1);
    return static_cast<float>(std::clamp(other, low, high));
  }
  static void options(lua_State* L, int at, Mark& m, double size) {
    m.size = option(L, at, "size", size, 0, 400);
    m.alpha = option(L, at, "alpha", 1, 0, 1);
    m.round = option(L, at, "round", 0, 0, 1000);
    if (lua_isnoneornil(L, at)) return;
    if (lua_getfield(L, at, "color") != LUA_TNIL) m.color = hue(L, -1);
    m.bold = lua_getfield(L, at, "bold") != LUA_TNIL && lua_toboolean(L, -1);
    if (lua_getfield(L, at, "align") != LUA_TNIL) {
      const std::string a = word(L, -1);
      if (a != "left" && a != "middle" && a != "right") wrong(L, "align is left, middle or right");
      m.align = a == "middle" ? 1 : a == "right" ? 2 : 0;
    }
    lua_pop(L, 3);
  }
  static float at(lua_State* L, int k) { return static_cast<float>(std::clamp(num(L, k), -1e5, 1e5)); }
  static void put(lua_State* L, Mark m) {
    if (me(L).marks.size() >= kMarks) wrong(L, "more than " + std::to_string(kMarks) + " things on the screen");
    me(L).marks.push_back(std::move(m));
  }
  static int screen(lua_State* L) { return lua_pushnumber(L, me(L).all_.width_), lua_pushnumber(L, kTall), 2; }
  static int box(lua_State* L) {
    Mark m{.x = at(L, 1), .y = at(L, 2), .w = at(L, 3), .h = at(L, 4)};
    options(L, 5, m, 0);
    return put(L, std::move(m)), 0;
  }
  static int line(lua_State* L) {
    Mark m{.kind = Mark::Kind::Line, .x = at(L, 1), .y = at(L, 2), .w = at(L, 3), .h = at(L, 4)};
    options(L, 5, m, 2);
    return put(L, std::move(m)), 0;
  }
  static int picture(lua_State* L) {
    Mark m{.kind = Mark::Kind::Picture, .x = at(L, 2), .y = at(L, 3), .w = at(L, 4), .h = at(L, 5)};
    m.picture = brought(L, me(L).plugin_.pictures, word(L, 1));
    options(L, 6, m, 0);
    return put(L, std::move(m)), 0;
  }
  static int picture_size(lua_State* L) {
    const auto p = brought(L, me(L).plugin_.pictures, word(L, 1));
    return lua_pushinteger(L, p->w), lua_pushinteger(L, p->h), 2;
  }
  static Mark letters(lua_State* L, int first) {
    Mark m{.kind = Mark::Kind::Text};
    size_t n = 0;
    const char* s = luaL_tolstring(L, first, &n);
    m.text.assign(s, std::min<size_t>(n, 20000));
    lua_pop(L, 1);
    options(L, first + 1, m, 22);
    m.size = std::max(m.size, 4.0F);
    m.w = option(L, first + 1, "width", 0, 0, 1e5);
    return m;
  }
  static int text(lua_State* L) {
    Mark m = letters(L, 3);
    m.x = at(L, 1), m.y = at(L, 2);
    return put(L, std::move(m)), 0;
  }
  static int text_size(lua_State* L) {
    float w = 0, h = 0;
    me(L).all_.screen_.measure(letters(L, 1), w, h);
    return lua_pushnumber(L, w), lua_pushnumber(L, h), 2;
  }
  static int say(lua_State* L) { return me(L).all_.say(word(L, 1), std::clamp(luaL_optnumber(L, 2, 4), 0.5, 60.0)), 0; }
  static int show(lua_State* L) { return me(L).shown = lua_isnoneornil(L, 1) ? "" : word(L, 1), 0; }
  static int print(lua_State* L) {
    std::string line;
    for (int k = 1, n = lua_gettop(L); k <= n; k++) {
      size_t len = 0;
      const char* s = luaL_tolstring(L, k, &len);
      line += (k > 1 ? " " : "") + std::string(s, len);
      lua_pop(L, 1);
    }
    Script& s = me(L);
    std::printf("plugin %s: %s\n", s.plugin_.info.folder.c_str(), line.c_str());
    if (s.all_.post_.size() < 1000) s.all_.post_.emplace_back("printed", table({{"plugin", words(s.plugin_.info.folder)}, {"text", words(line)}}));
    return 0;
  }

  // ------------------------------------------------------------- the guards

  // Without __gc: what runs while Lua tidies up can't be stopped.
  static int setmetatable(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    if (!lua_isnoneornil(L, 2)) {
      luaL_checktype(L, 2, LUA_TTABLE);
      lua_pushliteral(L, "__gc");
      if (lua_rawget(L, 2) != LUA_TNIL) wrong(L, "__gc is not for plugins");
      lua_pop(L, 1);
    }
    lua_settop(L, 2);
    if (luaL_getmetafield(L, 1, "__metatable") != LUA_TNIL) wrong(L, "that metatable is protected");
    lua_setmetatable(L, 1);
    return 1;
  }
  static void* memory(void* of, void* was, size_t old, size_t size) {
    Script& s = *static_cast<Script*>(of);
    if (!was) old = 0;  // then it says what kind of thing it is for
    if (!size) return s.used_ -= old, std::free(was), nullptr;
    if (size > old && s.used_ - old + size > kMemory) return nullptr;
    void* p = std::realloc(was, size);
    if (p) s.used_ = s.used_ - old + size;
    return p;
  }
  static void look_at(lua_State* L, lua_Debug*) {
    if ((me(L).steps_ -= kLook) < 0) luaL_error(L, "it ran for too long at one go (a loop that never ends?)");
  }
  static int inside(lua_State* L) {
    const auto* f = static_cast<const std::function<void(lua_State*)>*>(lua_touserdata(L, 1));
    lua_settop(L, 0);
    (*f)(L);
    return 0;
  }
};

Script::Script(Plugins& all, Plugin& plugin) : all_(all), plugin_(plugin) {
  lua_ = lua_newstate(&Calls::memory, this);
  if (!lua_) return;
  *static_cast<Script**>(lua_getextraspace(lua_)) = this;
  lua_sethook(lua_, &Calls::look_at, LUA_MASKCOUNT, kLook);
}

Script::~Script() {
  if (lua_) lua_close(lua_);
}

// May be called from inside itself: a script can run its own command.
bool Script::guarded(const std::function<void(lua_State*)>& what, std::string& why) {
  if (!lua_ || !lua_checkstack(lua_, 4)) return why = "no memory for its script", false;
  const long long left = std::exchange(steps_, kSteps);
  const int top = lua_gettop(lua_);
  lua_pushcfunction(lua_, &Calls::inside);
  lua_pushlightuserdata(lua_, const_cast<std::function<void(lua_State*)>*>(&what));
  const bool fine = lua_pcall(lua_, 1, 0, 0) == LUA_OK;
  if (!fine) {
    const char* s = lua_type(lua_, -1) == LUA_TSTRING ? lua_tostring(lua_, -1) : nullptr;
    why = s ? s : "it stopped without saying why";
  }
  lua_settop(lua_, top);
  steps_ = left;
  return fine;
}

bool Script::begin(std::string& why) {
  return guarded([this](lua_State* L) {
    for (const auto& [name, open] : {std::pair<const char*, lua_CFunction>{LUA_GNAME, luaopen_base}, {LUA_TABLIBNAME, luaopen_table}, {LUA_STRLIBNAME, luaopen_string}, {LUA_MATHLIBNAME, luaopen_math}, {LUA_UTF8LIBNAME, luaopen_utf8}})
      luaL_requiref(L, name, open, 1), lua_pop(L, 1);
    // Files and other code are out of reach; so is catching the two stops.
    for (const char* no : {"dofile", "loadfile", "load", "collectgarbage", "pcall", "xpcall"}) lua_pushnil(L), lua_setglobal(L, no);
    lua_getglobal(L, LUA_STRLIBNAME);
    lua_pushnil(L), lua_setfield(L, -2, "dump");
    lua_pop(L, 1);
    lua_pushcfunction(L, &Calls::print), lua_setglobal(L, "print");
    lua_pushcfunction(L, &Calls::setmetatable), lua_setglobal(L, "setmetatable");
#define CALL(name) {#name, &Calls::name}
#define THING(name) {#name, &Calls::thing_##name}
    static const luaL_Reg calls[] = {
        CALL(on), CALL(every), CALL(after), CALL(tell), CALL(time), CALL(setting), CALL(read), CALL(files), CALL(command), CALL(commands), CALL(run_command),
        CALL(thing), CALL(things), CALL(add), CALL(player), CALL(eye), CALL(look), CALL(put_player), CALL(hold_player), CALL(camera), CALL(shake), CALL(fade), CALL(hud), CALL(on_screen),
        CALL(ground), CALL(ray), CALL(scene), CALL(scenes), CALL(go), CALL(values), CALL(value), CALL(send), CALL(sound), CALL(music),
        CALL(pressed), CALL(held), CALL(key), CALL(typing), CALL(screen), CALL(box), CALL(line), CALL(picture), CALL(picture_size), CALL(text), CALL(text_size), CALL(say), CALL(show), {nullptr, nullptr}};
    static const luaL_Reg of_things[] = {THING(there), THING(where), THING(move_to), THING(facing), THING(turn_to), THING(seen), THING(show), THING(color), THING(animate), THING(talk), THING(mood), THING(remove), THING(size), THING(usable), THING(clips), {nullptr, nullptr}};
#undef CALL
#undef THING
    luaL_newmetatable(L, "thing");
    luaL_newlib(L, of_things);
    lua_setfield(L, -2, "__index");
    lua_pushliteral(L, "a thing"), lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
    luaL_newlib(L, calls);
    lua_setglobal(L, "game");
    push(L, plugin_.saved.type == Type::Object || plugin_.saved.type == Type::Array ? plugin_.saved : table());
    lua_setglobal(L, "saved");
    const std::string& code = plugin_.files.at("main.lua");
    // "t": as text only; ready-made Lua code can break out.
    if (luaL_loadbufferx(L, code.data(), code.size(), "=main.lua", "t") != LUA_OK) lua_error(L);
    lua_call(L, 0, 0);
  }, why);
}

bool Script::step(double seconds, std::string& why) {
  time_ += seconds;
  // Only those there were: one may add another.
  for (size_t k = 0, n = timers_.size(); k < n; k++) {
    if ((timers_[k].left -= seconds) > 0) continue;
    timers_[k].left = std::max(timers_[k].left + timers_[k].every, 0.0);
    if (!guarded([what = timers_[k].what, once = timers_[k].once](lua_State* L) {
          lua_rawgeti(L, LUA_REGISTRYINDEX, what);
          if (once) luaL_unref(L, LUA_REGISTRYINDEX, what);
          lua_call(L, 0, 0);
        }, why)) return false;
    if (timers_[k].once) timers_[k].what = LUA_NOREF, timers_[k].left = 1e300;
  }
  timers_.erase(std::remove_if(timers_.begin(), timers_.end(), [](const Timer& t) { return t.what == LUA_NOREF; }), timers_.end());
  return true;
}

bool Script::tell(const std::string& event, const Value& details, std::string& why) {
  const auto all = on_.find(event);
  if (all == on_.end()) return true;
  for (const int what : std::vector<int>(all->second))
    if (!guarded([&](lua_State* L) { lua_rawgeti(L, LUA_REGISTRYINDEX, what), push(L, details), lua_call(L, 1, 0); }, why)) return false;
  return true;
}

bool Script::keep(Value& saved, std::string& why) {
  Value now;
  if (!guarded([&](lua_State* L) {
        lua_getglobal(L, "saved");
        if (!lua_istable(L, -1)) luaL_error(L, "saved must stay a table");
        now = pull(L, -1);
      }, why)) return false;
  saved = std::move(now);
  return true;
}

bool Script::command(const std::string& name, const std::vector<std::string>& said, std::string& answer, std::string& why) {
  const auto what = commands_.find(name);
  if (what == commands_.end()) return answer = plugin_.info.name + " no longer has that.", true;
  return guarded([&](lua_State* L) {
    lua_rawgeti(L, LUA_REGISTRYINDEX, what->second);
    luaL_checkstack(L, static_cast<int>(said.size()) + 1, "too many words");
    for (const std::string& w : said) lua_pushlstring(L, w.data(), w.size());
    lua_call(L, static_cast<int>(said.size()), 1);
    answer = lua_isnil(L, -1) ? "Done." : luaL_tolstring(L, -1, nullptr);
  }, why);
}

}  // namespace omni::plugins
