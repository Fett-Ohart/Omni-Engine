// Licensed under Apache License 2.0
#include "plugins.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "script.hpp"

namespace fs = std::filesystem;

namespace omni::plugins {

namespace {

constexpr size_t kFile = 1 << 20, kFiles = 500, kBrought = 64 << 20;
constexpr int kDeep = 8;  // commands that run commands

std::string whole(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

bool goodId(const std::string& id) {
  return !id.empty() && std::all_of(id.begin(), id.end(), [](unsigned char c) { return c < 128 && (std::isalnum(c) || c == '_'); });
}

std::string shownValue(const Value& v) { return v.type == Value::Type::String ? v.str : json::write(v); }

}  // namespace

Value number(double n) {
  Value v;
  v.type = Value::Type::Number, v.number = n;
  return v;
}
Value words(const std::string& s) {
  Value v;
  v.type = Value::Type::String, v.str = s;
  return v;
}
Value yes(bool b) {
  Value v;
  v.type = Value::Type::Bool, v.boolean = b;
  return v;
}
Value table(std::vector<std::pair<std::string, Value>> of) {
  Value v;
  v.type = Value::Type::Object, v.obj = std::move(of);
  return v;
}

Plugins::Plugins(World& world) : world_(world) {}
Plugins::~Plugins() = default;

Plugin* Plugins::named(const std::string& id) const {
  for (const auto& p : all_)
    if (p->info.folder == id) return p.get();
  return nullptr;
}

// ----------------------------------------------------------------- finding

// What the editor's list leaves out: the script, its texts, needs and api.
void Plugins::read(Plugin& p) {
  p.trouble = p.info.problem;
  p.needs.clear(), p.files.clear();
  if (!p.trouble.empty()) return;
  if (!goodId(p.info.folder)) return void(p.trouble = "its folder's name may only have letters, digits and _");
  const fs::path at = fs::path(folder_) / p.info.folder;
  std::error_code no;
  for (fs::recursive_directory_iterator i(at, no), end; !no && i != end; i.increment(no)) {
    std::error_code bad;
    if (!i->is_regular_file(bad)) continue;
    const std::string kind = i->path().extension().string();
    if (kind != ".lua" && kind != ".txt" && kind != ".json") continue;
    const std::string name = i->path().lexically_relative(at).generic_string();
    if (i->file_size(bad) > kFile) return void(p.trouble = name + " is larger than 1 MB");
    if (p.files.size() >= kFiles) return void(p.trouble = "it has more than " + std::to_string(kFiles) + " files");
    p.files[name] = whole(i->path());
  }
  Value j;
  json::parse(gameplugins::plainJson(p.files["plugin.json"]), j);
  const Value* api = j.find("api");
  if (!api || api->type != Value::Type::Number) return void(p.trouble = "plugin.json: \"api\" is missing; it is " + std::to_string(kApi) + " now");
  if (api->number > kApi || api->number < 1) return void(p.trouble = "it was made for another version of Omni");
  if (const Value* needs = j.find("needs"))
    for (const Value& n : needs->arr) p.needs.push_back(n.str);
  if (!p.files.count("main.lua")) p.trouble = "there is no main.lua in it";
}

std::string Plugins::where(const Plugin& p, const std::string& path) const {
  const fs::path in = fs::path(path);
  if (path.empty() || path.find_first_of("\\:") != std::string::npos || in.is_absolute()) return "";
  for (const auto& step : in)
    if (step == "..") return "";
  std::error_code no;
  const fs::path at = fs::path(folder_) / p.info.folder / in;
  return fs::is_regular_file(at, no) ? at.string() : "";
}

std::string Plugins::bring(const Plugin& p, const std::string& path, std::string& why) const {
  const std::string at = where(p, path);
  if (at.empty()) return why = "there is no " + path + " in the plugin's folder", "";
  std::error_code no;
  if (fs::file_size(at, no) > kBrought || no) return why = path + " is larger than 64 MB", "";
  return whole(at);
}

std::string Plugins::lacks(const Plugin& p) const {
  for (const std::string& n : p.needs)
    if (const Plugin* q = named(n); !q || !q->info.on || !q->trouble.empty()) return "it needs the plugin " + n;
  return "";
}

void Plugins::start(const std::string& folder, const std::string& keep) {
  folder_ = folder, keepAt_ = keep;
  Value kept;
  if (!keep.empty()) kept_ = whole(keep), json::parse(kept_, kept);
  for (gameplugins::Info& i : gameplugins::list(folder)) {
    all_.push_back(std::make_unique<Plugin>());
    Plugin& p = *all_.back();
    p.info = std::move(i);
    p.saved = table();
    if (const Value* s = kept.find(p.info.folder)) p.saved = *s;
    read(p);
  }
  // One that is needed may itself lack another: again until nothing changes.
  for (bool more = true; more;) {
    more = false;
    for (const auto& p : all_)
      if (p->info.on && p->trouble.empty())
        if (std::string why = lacks(*p); !why.empty()) p->trouble = why, more = true;
  }
  for (const auto& p : all_) {
    if (p->info.on && !p->trouble.empty()) say("The plugin " + p->info.name + " can't be used: " + p->trouble, 10);
    run(*p);
  }
}

void Plugins::run(Plugin& p) {
  if (!p.info.on || !p.trouble.empty() || p.script) return;
  p.script = std::make_shared<Script>(*this, p);
  if (std::string why; !p.script->begin(why)) failed(p, why);
}

/** Its script may be running right now, so it goes when all are done. */
void Plugins::failed(Plugin& p, const std::string& why) {
  if (!p.trouble.empty()) return;
  p.trouble = why;
  std::printf("plugin %s: turned off, %s\n", p.info.folder.c_str(), why.c_str());
  say("The plugin " + p.info.name + " made a mistake and was turned off: " + why, 10);
  later_.push_back([this, &p] { stopped(p); });
}

void Plugins::stopped(Plugin& p) {
  if (p.script && p.trouble.empty()) {
    std::string why;
    p.script->keep(p.saved, why);
  }
  p.script.reset();
  for (const std::string& t : p.things) world_.remove(t);
  p.things.clear(), p.models.clear(), p.pictures.clear(), p.sounds.clear();
  shots_.erase(std::remove_if(shots_.begin(), shots_.end(), [&](const Shot& s) { return s.of == &p; }), shots_.end());
}

// ----------------------------------------------------------------- playing

void Plugins::happened(const std::string& event, const Value& details) {
  // What is typed is only for the one that asked for it.
  const bool keys = (event == "key" || event == "typed") && typing();
  if (event == "start")  // a new scene has none of theirs
    for (const auto& p : all_) p->things.clear();
  for (const auto& p : all_)
    if (std::string why; p->script && p->trouble.empty() && (!keys || p->script->typing) && !p->script->tell(event, details, why)) failed(*p, why);
}

void Plugins::step(double seconds) {
  if (all_.empty()) return;
  if (seconds > 0) fps_ += (1 / seconds - fps_) * std::min(1.0, seconds * 2);
  for (const auto& p : all_)
    if (std::string why; p->script && p->trouble.empty() && !p->script->step(seconds, why)) failed(*p, why);
  happened("frame", table({{"seconds", number(seconds)}, {"fps", number(fps_)}}));
  // What is told while telling waits for the next frame, so two plugins that
  // answer each other can't go on for ever.
  for (const auto& [name, details] : std::exchange(post_, {})) happened(name, details);
  for (const auto& p : all_)
    if (p->script) p->script->marks.clear();
  happened("draw", table({{"seconds", number(seconds)}}));
  for (Toast& t : toasts_) t.left -= seconds;
  toasts_.erase(std::remove_if(toasts_.begin(), toasts_.end(), [](const Toast& t) { return t.left <= 0; }), toasts_.end());
  settle();
  if ((sinceKept_ += seconds) > 10) keep();
}

/** Does what scripts asked to be done to scripts, then tells the world what
 * all of them together want. */
void Plugins::settle() {
  while (!later_.empty())
    for (const auto& f : std::exchange(later_, {})) f();
  bool hold = false, hide = false;
  double fade = 0;
  for (const auto& p : all_) {
    if (!p->script) continue;
    hold = hold || p->script->holding || p->script->typing;
    hide = hide || p->script->hudOff;
    fade = std::max(fade, p->script->fade);
  }
  if (hold != held_) world_.hold(held_ = hold);
  if (hide != hidden_) world_.hud(!(hidden_ = hide));
  // Again and again while it is dark: the game's own fades write it too.
  if (fade > 0 || faded_) world_.fade(fade), faded_ = fade > 0;
  if (!shots_.empty()) framed_ = world_.camera(shots_.back().eye, shots_.back().at) || framed_;
  else if (framed_) world_.freeCamera(), framed_ = false;
}

void Plugins::keep() {
  sinceKept_ = 0;
  if (keepAt_.empty() || all_.empty()) return;
  std::vector<std::pair<std::string, Value>> all;
  Value before;
  json::parse(kept_, before);
  for (const auto& [id, v] : before.obj)
    if (!named(id)) all.emplace_back(id, v);  // of plugins that aren't there just now
  for (const auto& p : all_) {
    if (std::string why; p->script && p->trouble.empty() && !p->script->keep(p->saved, why)) failed(*p, why);
    if (!p->saved.obj.empty() || !p->saved.arr.empty()) all.emplace_back(p->info.folder, p->saved);
  }
  const std::string now = json::write(table(std::move(all)));
  if (now == kept_ || (kept_.empty() && now == "{}")) return;
  std::error_code no;
  if (const fs::path in = fs::path(keepAt_).parent_path(); !in.empty()) fs::create_directories(in, no);
  {
    std::ofstream out(keepAt_ + ".new", std::ios::binary);
    if (!(out << now).flush()) return;
  }
  fs::rename(keepAt_ + ".new", keepAt_, no);
  if (!no) kept_ = now;
}

bool Plugins::typing() const {
  return std::any_of(all_.begin(), all_.end(), [](const auto& p) { return p->script && p->script->typing; });
}

void Plugins::say(const std::string& text, double seconds) {
  for (Toast& t : toasts_)
    if (t.text == text) return void(t.left = seconds);
  if (toasts_.size() >= 5) toasts_.erase(toasts_.begin());
  toasts_.push_back({text, seconds});
}

std::vector<Mark> Plugins::marks() {
  std::vector<Mark> out;
  const auto add = [&](const Plugin& p) { out.insert(out.end(), p.script->marks.begin(), p.script->marks.end()); };
  float y = 16;
  for (const auto& p : all_) {
    if (!p->script || p->script->shown.empty()) continue;
    Mark m{.kind = Mark::Kind::Text, .x = 28, .y = y + 8, .w = 360, .size = 20, .text = p->script->shown};
    float w = 0, h = 0;
    screen_.measure(m, w, h);
    out.push_back({.x = 16, .y = y, .w = w + 24, .h = h + 16, .size = 0, .round = 8, .alpha = 0.6F, .color = 0x101820});
    out.push_back(m);
    y += h + 24;
  }
  for (const auto& p : all_)
    if (p->script && !p->script->typing) add(*p);
  // The one that is typed into lies on top.
  for (const auto& p : all_)
    if (p->script && p->script->typing) add(*p);
  y = kTall - 40;
  for (auto t = toasts_.rbegin(); t != toasts_.rend(); ++t) {
    Mark m{.kind = Mark::Kind::Text, .w = 720, .size = 22, .text = t->text};
    float w = 0, h = 0;
    screen_.measure(m, w, h);
    m.w = w + 1, m.x = (width_ - w) / 2, m.y = y - h, m.align = 1;
    m.alpha = static_cast<float>(std::clamp(t->left * 2, 0.0, 1.0));
    out.push_back({.x = m.x - 18, .y = m.y - 8, .w = w + 36, .h = h + 16, .size = 0, .round = 10, .alpha = 0.75F * m.alpha, .color = 0x101820});
    out.push_back(m);
    y -= h + 26;
  }
  return out;
}

// ---------------------------------------------------------------- choosing

std::string Plugins::turn(const std::string& id, bool on) {
  Plugin* p = named(id);
  if (!p) return "There is no plugin called " + id + ".";
  if (p->info.on == on && (!on || p->trouble.empty())) return p->info.name + " is " + (on ? "on" : "off") + " already.";
  const std::string unsaved = gameplugins::setOn(folder_, p->info, on).empty() ? "" : " It could not be written down, so only until you quit.";
  p->info.on = on;
  if (on) return again(id) + unsaved;
  later_.push_back([this, p] { stopped(*p); });
  for (const auto& q : all_)
    if (q->script && std::find(q->needs.begin(), q->needs.end(), id) != q->needs.end()) failed(*q, "it needs the plugin " + id);
  return p->info.name + " is off." + unsaved;
}

std::string Plugins::again(const std::string& id) {
  Plugin* p = named(id);
  if (!p) return "There is no plugin called " + id + ".";
  if (!p->info.on) return p->info.name + " is off.";
  later_.push_back([this, p] {
    stopped(*p);
    for (gameplugins::Info& i : gameplugins::list(folder_))
      if (i.folder == p->info.folder) p->info = std::move(i);
    read(*p);
    if (p->trouble.empty()) p->trouble = lacks(*p);
    if (!p->trouble.empty()) return say("The plugin " + p->info.name + " can't be used: " + p->trouble, 10);
    run(*p);
    if (p->script && p->trouble.empty())
      if (std::string why; !p->script->tell("start", table({{"scene", words(world_.scene())}}), why)) failed(*p, why);
  });
  return "Starting " + p->info.name + " anew.";
}

std::string Plugins::set(const std::string& id, const std::string& setting, const std::string& value) {
  Plugin* p = named(id);
  if (!p) return "There is no plugin called " + id + ".";
  for (auto& s : p->info.settings) {
    if (s.id != setting) continue;
    if (value.empty()) return setting + " is " + shownValue(s.is) + ". " + s.what;
    Value v = words(value);
    if (s.is.type != Value::Type::String && (!json::parse(value == "yes" ? "true" : value == "no" ? "false" : value, v) || v.type != s.is.type))
      return setting + (s.is.type == Value::Type::Number ? " is a number." : " is yes or no.");
    s.is = v;
    return setting + " is " + shownValue(v) + " now." + (gameplugins::set(folder_, p->info, setting, v).empty() ? "" : " It could not be written down, so only until you quit.");
  }
  std::string all;
  for (const auto& s : p->info.settings) all += (all.empty() ? "" : ", ") + s.id;
  return p->info.name + " has no setting called " + setting + (all.empty() ? "." : ". It has: " + all);
}

std::vector<Command> Plugins::commands() const {
  std::vector<Command> out = {{"plugins", "the plugins there are", ""}, {"plugin", "<plugin> [on, off, again, or a setting and its value]", ""}};
  for (const auto& p : all_)
    if (p->script)
      for (const auto& [name, help] : p->script->helps) out.push_back({name, help, p->info.folder});
  return out;
}

std::string Plugins::command(const std::string& line) {
  static int deep = 0;
  struct Deeper {
    Deeper() { deep++; }
    ~Deeper() { deep--; }
  } deeper;
  if (deep > kDeep) return "That command runs itself.";
  std::istringstream in(line);
  std::vector<std::string> w;
  for (std::string s; in >> s;) w.push_back(s);
  if (w.empty()) return "";
  const std::string name = w[0];
  w.erase(w.begin());
  if (name == "plugins") {
    std::string out;
    for (const auto& p : all_)
      out += (out.empty() ? "" : "\n") + p->info.folder + ": " + (!p->info.on ? "off" : p->trouble.empty() ? "on" : "can't be used, " + p->trouble) + ". " + p->info.about;
    return out;
  }
  if (name == "plugin") {
    const Plugin* p = w.empty() ? nullptr : named(w[0]);
    if (!p) return w.empty() ? "Which plugin?" : "There is no plugin called " + w[0] + ".";
    if (w.size() == 1) {
      std::string out = p->info.name + " is " + (p->info.on ? "on" : "off") + (p->trouble.empty() ? "." : ", but can't be used: " + p->trouble);
      for (const auto& s : p->info.settings) out += "\n  " + s.id + " = " + shownValue(s.is) + "  -  " + s.what;
      return out;
    }
    if (w[1] == "on" || w[1] == "off") return turn(w[0], w[1] == "on");
    if (w[1] == "again") return again(w[0]);
    std::string value;
    for (size_t k = 2; k < w.size(); k++) value += (k > 2 ? " " : "") + w[k];
    return set(w[0], w[1], value);
  }
  for (const auto& p : all_) {
    if (!p->script || !p->trouble.empty() || !p->script->helps.count(name)) continue;
    std::string answer, why;
    if (p->script->command(name, w, answer, why)) return answer;
    failed(*p, why);
    return p->info.name + " made a mistake and was turned off: " + why;
  }
  return "There is no command called " + name + ".";
}

}  // namespace omni::plugins
