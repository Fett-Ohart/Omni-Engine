// The plugin core against a small made-up world, and the plugins of
// examples/plugin-lab in it: omni-plugins-test <that plugins folder>
// Licensed under Apache License 2.0
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>

#include "plugins.hpp"

namespace fs = std::filesystem;
using namespace omni::plugins;

static int wrong = 0, right = 0;
#define CHECK(what) ((what) ? void(right++) : void((wrong++, std::printf("WRONG %s:%d  %s\n", __FILE__, __LINE__, #what))))

namespace {

/** Flat ground, balls for things, one wall along x at z = 0 from -4 to 4. */
struct Toy : World {
  struct Thing {
    Place at;
    double yaw = 0;
    bool shown = true;
    std::string clip, color;
    std::shared_ptr<const Model> model;
    double size = 1;
    bool usable = false;
  };
  std::map<std::string, Thing> all;
  std::map<std::string, double> saves = {{"coins", 3}};
  std::vector<std::string> log;
  std::set<std::string> down;  // actions, for one frame
  Place me, shotEye;
  bool held_ = false, shot = false, hudOn = true, wall = false;
  double dark = 0;

  std::vector<std::string> things() override {
    std::vector<std::string> out;
    for (const auto& t : all) out.push_back(t.first);
    return out;
  }
  bool has(const std::string& n) override { return all.count(n); }
  bool where(const std::string& n, Place& p) override { return has(n) ? p = all[n].at, true : false; }
  void move(const std::string& n, const Place& p) override {
    if (has(n)) all[n].at = p;
  }
  double facing(const std::string& n) override { return has(n) ? all[n].yaw : 0; }
  void turn(const std::string& n, double d) override {
    if (has(n)) all[n].yaw = d;
  }
  bool seen(const std::string& n) override { return has(n) && all[n].shown; }
  void show(const std::string& n, bool on) override {
    if (has(n)) all[n].shown = on;
  }
  void animate(const std::string& n, const std::string& c, bool, double, double) override {
    if (has(n)) all[n].clip = c;
  }
  Place player() override { return me; }
  Place eye() override { return {me.x, 1.7, me.z}; }
  void putPlayer(const Place& p, double) override { me = p; }
  void hold(bool on) override { held_ = on; }
  bool camera(const Place& e, const Place&) override { return shot = true, shotEye = e, true; }
  void freeCamera() override { shot = false; }
  void fade(double d) override { dark = d; }
  void hud(bool on) override { hudOn = on; }
  bool onScreen(const Place&, double& x, double& y) override { return x = y = 0.5, true; }
  bool ray(const Place& a, const Place& w, double far, double radius, const std::string& skip, Hit& h) override {
    const double len = std::hypot(w.x, w.y, w.z);
    bool hit = false;
    for (double t = 0; t <= far && !hit; t += 0.02) {
      const Place p{a.x + w.x / len * t, a.y + w.y / len * t, a.z + w.z / len * t};
      std::string what;
      if (wall && std::fabs(p.z) < 0.2 + radius && std::fabs(p.x) < 4 + radius && p.y < 2) hit = true;
      for (const auto& [n, o] : all)
        if (n.rfind("solid", 0) == 0 && n != skip && std::hypot(p.x - o.at.x, p.z - o.at.z) < 0.5 + radius) hit = true, what = n;
      if (hit) h = {t, p, what};
    }
    return hit;
  }
  std::string scene() override { return "main"; }
  std::vector<std::string> scenes() override { return {"main", "cellar"}; }
  bool go(const std::string& s) override { return log.push_back("go " + s), s == "cellar"; }
  std::vector<std::string> values() override { return {"coins"}; }
  bool value(const std::string& n, double& v) override { return saves.count(n) ? v = saves[n], true : false; }
  bool setValue(const std::string& n, double v) override { return saves.count(n) ? saves[n] = v, true : false; }
  bool send(const std::string& n, double) override { return log.push_back("send " + n), n == "alarm"; }
  bool pressed(const std::string& n) override { return down.count(n); }
  bool add(const std::string& n, std::shared_ptr<const Model> m, const Place& p) override {
    all[n] = {};
    all[n].at = p, all[n].model = std::move(m);
    return true;
  }
  void remove(const std::string& n) override { all.erase(n); }
  void size(const std::string& n, double s) override { all[n].size = s; }
  void usable(const std::string& n, bool on) override { all[n].usable = on; }
  std::vector<std::string> clips(const std::string& n) override { return has(n) && all[n].model ? all[n].model->clips : std::vector<std::string>(); }
  bool play(const std::shared_ptr<const Sound>& s, int v) override { return log.push_back("play " + std::to_string(s->rate) + " " + std::to_string(v)), true; }
  bool playFile(const std::string& f) override { return log.push_back("song " + fs::path(f).filename().string()), true; }
};

fs::path temp;

void put(const std::string& path, const std::string& text) {
  fs::create_directories((temp / path).parent_path());
  std::ofstream(temp / path, std::ios::binary) << text;
}
std::string get(const std::string& path) {
  std::ifstream f(temp / path);
  return {std::istreambuf_iterator<char>(f), {}};
}
void fresh() {
  fs::remove_all(temp);
  fs::create_directories(temp);
}
/** A plugin called p with this script, on. */
void script(const std::string& code, const std::string& settings = "{}") {
  fresh();
  put("p/plugin.json", "{ \"api\": 1, \"name\": \"P\", \"settings\": " + settings + " }");
  put("p/main.lua", code);
  put("plugins.json", R"({ "p": { "on": true } })");
}
bool shows(Plugins& all, const std::string& text) {
  for (const Mark& m : all.marks())
    if (m.text.find(text) != std::string::npos) return true;
  return false;
}
void key(Plugins& all, const std::string& k) { all.happened("key", table({{"key", words(k)}})); }
void type(Plugins& all, const std::string& s) {
  for (const char c : s) all.happened("typed", table({{"text", words(std::string(1, c))}}));
}
void run(Plugins& all, double seconds, double step = 1.0 / 60) {
  for (double t = 0; t < seconds; t += step) all.step(step);
}

std::string trouble(const std::string& code) {
  script(code);
  Toy toy;
  Plugins all(toy);
  all.start(temp.string(), "");
  all.happened("start", table());
  run(all, 0.2);
  CHECK(!all.named("p")->script == !all.named("p")->trouble.empty());
  return all.named("p")->trouble;
}
bool says(const std::string& trouble, const std::string& part) {
  if (trouble.find(part) != std::string::npos) return true;
  std::printf("  it says: %s\n", trouble.c_str());
  return false;
}

void guards() {
  CHECK(trouble("game.say('hello')").empty());
  CHECK(says(trouble("x ="), "main.lua:1"));
  CHECK(says(trouble("while true do end"), "ran for too long"));
  CHECK(says(trouble("game.on('frame', function() while true do end end)"), "ran for too long"));
  CHECK(says(trouble("local t = {} for i = 1, 1e9 do t[i] = ('x'):rep(100000) .. i end"), "memory"));
  CHECK(says(trouble("game.on('nonsense', print)"), "nothing called \"nonsense\""));
  CHECK(says(trouble("game.setting('nope')"), "no setting called nope"));
  CHECK(says(trouble("game.box(0, 0, 9, 9, { color = 'red' })"), "a colour looks like"));
  CHECK(says(trouble("game.box(0, 0/0, 9, 9)"), "no end"));
  CHECK(says(trouble("setmetatable({}, { __gc = print })"), "__gc"));
  CHECK(says(trouble("saved = 5 game.on('frame', function() error('stop') end)"), "stop"));
  CHECK(says(trouble("game.command('two words', 'x', print)"), "one word"));
  CHECK(says(trouble("game.command('plugins', 'x', print)"), "already a command"));
  CHECK(says(trouble("game.on('draw', function() for i = 1, 5000 do game.box(1, 1, 1, 1) end end)"), "4000"));
  CHECK(says(trouble("local t = game.thing('x') t.where()"), "main.lua:1"));
  CHECK(trouble("assert(not (io or os or load or require or dofile or pcall or debug or string.dump))").empty());
  // Every call with nothing, and with nonsense: a mistake, never a crash.
  CHECK(trouble("local names = {} for k in pairs(game) do names[#names + 1] = k end assert(#names > 35)").empty());
  Toy toy;
  toy.all["a"] = {};
  for (const std::string with : {"", "nil, nil", "-1, 1e300, 'x', {}, print", "'a', 'b', 'c'", "{}, {}, {}", "1e18, 1e18, 1e18, 1e18, 1e18, 1e18, 1e18"}) {
    script("local names = {} for k in pairs(game) do names[#names + 1] = k end table.sort(names)\nlocal i = 0\ngame.command('next', '', function() i = i + 1 if not names[i] then return 'over' end game[names[i]](" + with + ") end)");
    for (int k = 1, over = 0; !over && k < 100; k++) {
      Plugins all(toy);
      all.start(temp.string(), "");
      for (int j = 1; j < k; j++) over = over || !all.named("p")->script;
      // Skip to the k-th by starting anew each time one of them failed.
      put("p/main.lua", get("p/main.lua").replace(get("p/main.lua").find("local i = "), get("p/main.lua").find("\n", get("p/main.lua").find("local i = ")) - get("p/main.lua").find("local i = "), "local i = " + std::to_string(k - 1)));
      all.again("p");
      run(all, 0.05);
      over = all.command("next") == "over";
      run(all, 0.05);
    }
    right++;
  }
}

void calls() {
  script(R"(
    n, late = 0, 0
    game.every(0.1, function() n = n + 1 end)
    game.after(0.25, function() late = late + 1 end)
    game.on('p:hello', function(e) saved.heard = e.list[2] end)
    game.tell('p:hello', { list = { 1, 'two' } })
    game.command('count', 'how often', function(a) return n .. ' ' .. late .. ' ' .. (a or '-') end)
    game.command('self', 'runs itself', function() return game.run_command('self') end)
    game.command('nested', 'runs another', function() return 'and ' .. game.run_command('count x') end)
    game.command('fall', 'fails', function() error('oh no') end)
    game.command('set', '', function() saved.size = game.setting('size') return saved.size end)
    game.on('draw', function() game.box(1, 2, 30, 40, { round = 5 }) game.text(5, 5, 'häll\xc3 wörld', { size = 30, bold = true }) end)
  )", R"({ "size": { "is": 5, "what": "how big" }, "loud": { "is": true } })");
  Toy toy;
  {
    Plugins all(toy);
    all.start(temp.string(), (temp / "kept/plugins.json").string());
    run(all, 1.02);
    const std::string c = all.command("count y");
    CHECK(c == "10 1 y" || c == "9 1 y");
    CHECK(all.command("nested").rfind("and ", 0) == 0);
    CHECK(says(all.command("self"), "runs itself"));
    CHECK(all.command("set") == "5");
    CHECK(says(all.set("p", "size", "big"), "is a number"));
    CHECK(says(all.set("p", "size", "7"), "7 now"));
    CHECK(says(all.command("plugin p loud no"), "false now"));
    CHECK(all.command("set") == "7");
    CHECK(says(get("plugins.json"), "\"size\":7"));
    CHECK(all.marks().size() == 2);
    Screen s;
    s.draw(all.marks(), 640, 360);
    size_t used = 0;
    for (const auto& t : s.tiles()) used += t.used;
    CHECK(used == 1);
    CHECK(s.tiles()[0].rgba[(20 * 256 + 10) * 4 + 3] > 0);
    s.draw({}, 640, 360);
    CHECK(!s.tiles()[0].used && s.tiles()[0].fresh);
    all.keep();
    CHECK(says(get("kept/plugins.json"), "\"heard\":\"two\""));
    CHECK(says(all.command("fall"), "oh no"));
    CHECK(shows(all, "turned off"));
    run(all, 0.1);
    CHECK(!all.named("p")->script && all.marks().size() == 2);  // the message about it
    CHECK(says(all.command("count"), "no command"));
    all.again("p");
    run(all, 0.1);
    CHECK(all.command("count").rfind("0 0", 0) == 0 || all.command("count").rfind("1 0", 0) == 0);
    CHECK(says(all.command("plugin p off"), "is off"));
    run(all, 0.1);
    CHECK(!all.named("p")->script);
    CHECK(says(get("plugins.json"), "\"on\":false"));
  }
  Plugins again(toy);
  again.start(temp.string(), (temp / "kept/plugins.json").string());
  CHECK(again.turn("p", true).find("anew") != std::string::npos);
  run(again, 0.05);
  CHECK(json::write(again.named("p")->saved).find("two") != std::string::npos);

  // A plugin that others need; a camera two want; what goes when one stops.
  fresh();
  put("a/plugin.json", R"({ "api": 1 })");
  put("a/main.lua", "game.camera(1, 1, 1, 0, 0, 0) game.hud(false) game.fade(0.5)");
  put("b/plugin.json", R"({ "api": 1, "needs": ["a"] })");
  put("b/main.lua", "game.camera(2, 2, 2, 0, 0, 0) game.hold_player(true)");
  put("c/plugin.json", R"({ "api": 99 })");
  put("d/plugin.json", "{ nonsense");
  put("e/main.lua", "");
  put("plugins.json", R"({ "a": { "on": true }, "b": { "on": true }, "c": { "on": true }, "d": { "on": true }, "e": { "on": true }, })");
  Toy t;
  Plugins two(t);
  two.start(temp.string(), "");
  CHECK(says(two.named("c")->trouble, "another version") && says(two.named("d")->trouble, "mistake") && says(two.named("e")->trouble, "missing"));
  run(two, 0.05);
  CHECK(t.shot && t.shotEye.x == 2 && t.held_ && !t.hudOn && t.dark == 0.5);
  two.turn("a", false);
  run(two, 0.05);
  CHECK(says(two.named("b")->trouble, "needs the plugin a"));
  CHECK(!t.shot && !t.held_ && t.hudOn && t.dark == 0);
}

/** The four of the example, all together. */
void examples(const fs::path& from) {
  fresh();
  fs::copy(from, temp, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
  Toy toy;
  for (const char* n : {"guard", "pip", "mara", "odd-tom", "round-1", "round-2", "round-3", "round-4"}) toy.all[n] = {};
  toy.all["solid-bell"].at = {9, 0, 9};
  toy.all["guard"].at = {-20, 0, -20};
  toy.all["round-1"].at = {-20, 0, -14}, toy.all["round-2"].at = {-14, 0, -14}, toy.all["round-3"].at = {-14, 0, -20}, toy.all["round-4"].at = {-20, 0, -20};
  toy.all["pip"].at = {20, 0, -20};
  toy.me = {0, 0, 5}, toy.all["mara"].at = {0, 0, 6.2}, toy.all["odd-tom"].at = {30, 0, 30};
  put("minds/minds.txt", "guard\n  speed 2\n  first\n    all\n      hears solid-bell\n      go solid-bell 8\n      say \"Here.\"\n      wait 1\n    patrol round-1 round-2 round-3 round-4\npip\n  flee player 8\n");
  Plugins all(toy);
  all.start(temp.string(), (temp / "kept.json").string());
  for (const auto& p : all.all())
    if (!p->script) wrong++, std::printf("WRONG %s: %s\n", p->info.folder.c_str(), p->trouble.c_str());
  all.happened("start", table({{"scene", words("main")}}));
  CHECK((run(all, 0.1), toy.shot));  // the opening shot
  run(all, 8);
  CHECK(!toy.shot);

  // Mara: a line, an answer, a coin less.
  all.happened("used", table({{"thing", words("mara")}}));
  run(all, 2);
  CHECK(toy.held_ && toy.shot && shows(all, "You're new here"));
  CHECK(std::fabs(std::fabs(toy.all["mara"].yaw) - 180) < 1);  // turned to the player
  const auto confirm = [&] { toy.down = {"confirm"}, all.step(1.0 / 60), toy.down.clear(), run(all, 2); };
  confirm();
  CHECK(shows(all, "1  I just arrived.") && shows(all, "2  What do you sell?") && !shows(all, "secret"));
  key(all, "2");
  run(all, 1);
  CHECK(shows(all, "One apple is one coin."));
  confirm();
  key(all, "1");
  run(all, 2);
  CHECK(toy.saves["coins"] == 2 && shows(all, "That leaves you 2."));
  confirm();
  toy.down = {"menu-down"}, all.step(1.0 / 60), toy.down.clear();
  confirm();
  CHECK(shows(all, "Take care!"));
  confirm();
  run(all, 0.1);
  CHECK(!toy.held_ && !toy.shot);
  all.happened("used", table({{"thing", words("mara")}}));
  run(all, 2);
  CHECK(shows(all, "You have 2 coins"));  // she remembers
  all.happened("start", table());         // another scene: over
  run(all, 9);
  CHECK(!toy.held_);
  all.keep();
  CHECK(says(get("kept.json"), "\"met\":true"));

  // Minds: the round; the bell; round the wall; away from the player.
  bool there[4] = {};
  for (int i = 0; i < 2400; i++) {
    all.step(1.0 / 60);
    for (int k = 0; k < 4; k++) {
      const Place &g = toy.all["guard"].at, &r = toy.all["round-" + std::to_string(k + 1)].at;
      there[k] = there[k] || std::hypot(g.x - r.x, g.z - r.z) < 0.5;
    }
  }
  CHECK(there[0] && there[1] && there[2] && there[3]);
  toy.wall = true, toy.all["guard"].at = {0, 0, -5}, toy.all["solid-bell"].at = {0, 0, 9}, toy.me = {40, 0, 40};
  all.happened("start", table());
  all.happened("used", table({{"thing", words("solid-bell")}}));
  bool through = false, said = false;
  for (int i = 0; i < 600; i++) {
    all.step(1.0 / 60);
    const Place& g = toy.all["guard"].at;
    through = through || (std::fabs(g.z) < 0.2 && std::fabs(g.x) < 4);
    said = said || shows(all, "Here.");
  }
  CHECK(said && !through);
  toy.me = {20, 0, -22}, toy.all["pip"].at = {20, 0, -20};
  all.happened("start", table());
  run(all, 4);
  CHECK(std::hypot(toy.all["pip"].at.x - 20, toy.all["pip"].at.z + 22) > 7.5);

  // The command window, by its keys.
  const std::string open = "`";
  key(all, open);
  CHECK(all.typing());
  type(all, open + "val");
  key(all, "tab");
  type(all, "coi");
  key(all, "tab");
  type(all, "49x");
  key(all, "backspace");
  key(all, "enter");
  run(all, 0.1);
  CHECK(toy.saves["coins"] == 49 && shows(all, "coins = 49"));
  key(all, "up");
  run(all, 0.1);
  CHECK(shows(all, "> value coins 49"));
  for (const char* line : {"help", "things", "where", "go mara", "go 1 2", "go x", "bring guard", "move guard 1 2 3", "hide guard", "scene", "scene cellar", "value", "value coins q", "send alarm", "send", "sound", "names", "numbers", "talk",
                           "talk nobody", "shot", "shot nope", "shot house 2", "shake", "thoughts", "plugins", "plugin minds", "forget", "nonsense", "clear", "photo", "photo"}) {
    CHECK(!all.command(line).empty() || std::string(line) == "clear");
    run(all, 0.1);
  }
  type(all, "g");  // only for the window: the guard's shot has g as its key
  key(all, "g");
  key(all, open);
  run(all, 3);
  CHECK(!all.typing() && !toy.shot);
  key(all, "g");
  run(all, 0.1);
  CHECK(toy.shot);
  key(all, "p");
  run(all, 0.1);
  CHECK(all.typing() && !toy.hudOn && shows(all, "WASD"));
  key(all, "escape");
  run(all, 0.1);
  CHECK(!all.typing() && toy.hudOn);
  for (const auto& p : all.all())
    if (!p->script) wrong++, std::printf("WRONG %s: %s\n", p->info.folder.c_str(), p->trouble.c_str());

  // Mistakes in the text files name the line.
  const auto broken = [&](const char* plugin, const std::string& file, const std::string& text) {
    const std::string before = get(plugin + ("/" + file));
    put(plugin + ("/" + file), text);
    all.again(plugin);
    run(all, 0.1);
    const std::string t = all.named(plugin)->trouble;
    put(plugin + ("/" + file), before);
    all.again(plugin);
    run(all, 0.1);
    CHECK(all.named(plugin)->trouble.empty());
    return t;
  };
  CHECK(says(broken("conversations", "talks/mara.txt", ": start\nMara: Hi\n? Yes -> nowhere\n"), "talks/mara.txt, line 3: there is no part called nowhere"));
  CHECK(says(broken("conversations", "talks/mara.txt", ": start\n* dance\n"), "line 2: there is no order called dance"));
  CHECK(says(broken("conversations", "talks/mara.txt", "Mara: Hi\n"), "line 1"));
  CHECK(says(broken("conversations", "talks/mara.txt", ""), "is empty"));
  CHECK(says(broken("conversations", "talks/mara.txt", ": a\nMara (happy): Hi\n"), "not happy"));
  CHECK(says(broken("cameras", "cameras.txt", "[a]\nstand = 1 2 3\nspeed = 5\n"), "line 3"));
  CHECK(says(broken("cameras", "cameras.txt", "[a]\nlook = player\n"), "needs one of stand"));
  CHECK(says(broken("cameras", "cameras.txt", "[a]\nstand = 1 2 3\nwhen = near bell\n"), "line 3: when is"));
  CHECK(says(broken("minds", "minds.txt", "guard\n  dance\n"), "line 2: I don't know the word dance"));
  CHECK(says(broken("minds", "minds.txt", "guard\n  first\n"), "nothing under first"));
  CHECK(says(broken("minds", "minds.txt", "guard\n  first\n    wait 1\n   wait 2\n"), "line 4"));
  // One that goes round for ever stops, and says so.
  put("conversations/talks/mara.txt", ": a\n-> b\n: b\n-> a\n");
  all.again("conversations");
  run(all, 0.1);
  CHECK(says(all.command("talk mara"), "round and round"));
  // A thing that is gone, a scene without any of them.
  toy.all.clear();
  all.again("conversations");
  run(all, 1);
  all.happened("start", table());
  run(all, 1);
  CHECK(all.named("minds")->script && all.named("cameras")->script);
}

std::string number_(uint32_t v, int n) {
  std::string s;
  for (; n--; v >>= 8) s += static_cast<char>(v & 255);
  return s;
}
std::string wav(int rate, int channels, int bits, const std::string& data) {
  const std::string f = number_(1, 2) + number_(static_cast<uint32_t>(channels), 2) + number_(static_cast<uint32_t>(rate), 4) + number_(static_cast<uint32_t>(rate * channels * bits / 8), 4) + number_(static_cast<uint32_t>(channels * bits / 8), 2) + number_(static_cast<uint32_t>(bits), 2);
  return "RIFF" + number_(static_cast<uint32_t>(36 + data.size()), 4) + "WAVEfmt " + number_(16, 4) + f + "data" + number_(static_cast<uint32_t>(data.size()), 4) + data;
}

/** Models, pictures and sounds of a plugin's own. */
void brought(const std::string& folder) {
  const fs::path from = fs::path(folder) / "treasures";
  const auto whole = [&](const char* name) {
    std::ifstream f(from / name, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
  };
  std::string why;

  // A model: its lid opens, and the rest stays where it is.
  const std::string glb = whole("chest.glb");
  const auto chest = Model::read(glb, why);
  CHECK(chest && chest->parts.size() == 7 && chest->clips.size() == 2);
  if (!chest) return void(std::printf("  %s\n", why.c_str()));
  CHECK(chest->clip("open") == 0 && chest->clip("nope") == -1 && std::fabs(chest->length(0) - 0.9) < 1e-5);
  const auto top = [&](const Model::Moment& was, const Model::Moment& is, double mix) {
    std::vector<Model::Shape> out;
    chest->pose(was, is, mix, out);
    float y = -1e9F;
    for (const auto& s : out)
      for (size_t i = 0; i < s.at.size(); i += 3) y = std::max(y, s.at[i + 1]);
    for (const auto& s : out)
      for (size_t i = 0; i < s.normal.size(); i += 3)
        if (std::fabs(std::hypot(s.normal[i], s.normal[i + 1], s.normal[i + 2]) - 1) > 1e-3) return -1.0F;
    return y;
  };
  const float shut = top({}, {}, 1), open = top({}, {0, 0.9}, 1);
  CHECK(std::fabs(shut - chest->high[1]) < 1e-5 && open > shut + 0.2F);
  CHECK(std::fabs(top({}, {0, 0.9}, 0) - shut) < 1e-4 && top({}, {0, 0.9}, 0.5) > shut);
  CHECK(std::fabs(top({}, {0, 99}, 1) - open) < 1e-5);

  // Cut short or scrambled it is refused, or read; never a crash.
  for (size_t k = 0; k < 60; k++) (void)Model::read(glb.substr(0, glb.size() * k / 60), why);
  unsigned int dice = 7;
  int refused = 0;
  const size_t head = 20 + (static_cast<unsigned char>(glb[12]) | static_cast<unsigned char>(glb[13]) << 8);
  for (int k = 0; k < 400; k++) {
    std::string bad = glb;
    for (int j = 0; j < 3; j++) {
      dice = dice * 1103515245 + 12345;
      const size_t at = 20 + (dice >> 8) % (head - 20);
      bad[at] = static_cast<char>('0' + (dice >> 4) % 10);
    }
    const auto m = Model::read(bad, why);
    refused += !m;
    std::vector<Model::Shape> out;
    if (m) m->pose({}, {0, 0.4}, 0.5, out);
  }
  CHECK(refused > 50);

  // A sound comes back out of its packing as it went in.
  std::string data;
  for (int i = 0; i < 4000; i++) data += number_(static_cast<uint32_t>(static_cast<int>(9000 * std::sin(i * 0.11) + 4000 * std::sin(i * 0.031))), 2);
  const auto s = Sound::read(wav(32000, 1, 16, data), why);
  CHECK(s && s->pcm.size() == 4000);
  const auto packed = s->packed();
  CHECK(packed.size() == 16 + 143 * 16 && packed[16 + 142 * 16 + 1] == 1 && packed[17] == 0);
  static const int kFilter[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};
  double off = 0, loud = 0;
  int a = 0, b = 0;
  for (size_t i = 0; i < 4000; i++) {
    const uint8_t* block = &packed[16 + i / 28 * 16];
    const int nib = block[2 + i % 28 / 2] >> (i % 28 % 2 * 4) & 15, *f = kFilter[block[0] >> 4];
    const int got = (nib > 7 ? nib - 16 : nib) * (1 << (12 - (block[0] & 15))) + (a * f[0] + b * f[1] + 32) / 64;
    b = a, a = std::clamp(got, -32768, 32767);
    off += std::pow(a - s->pcm[i], 2), loud += std::pow(s->pcm[i], 2);
  }
  CHECK(off < loud * 1e-3);
  CHECK(Sound::read(wav(8000, 2, 8, std::string(200, static_cast<char>(200))), why)->pcm.size() == 100);
  CHECK(!Sound::read(wav(32000, 1, 24, data), why) && !Sound::read("RIFF", why) && !Sound::read(wav(32000, 0, 16, data), why));
  CHECK(Sound::streams(wav(44100, 2, 16, data)) && !Sound::streams(wav(44100, 2, 24, data)) && !Sound::streams(wav(96000, 2, 16, data)) && !Sound::streams("x"));

  // A picture, made smaller, on the screen.
  const auto coin = Picture::read(whole("coin.png"), why);
  CHECK(coin && coin->w == 96 && coin->h == 96 && !Picture::read("not one", why));
  Screen screen;
  screen.draw({{.kind = Mark::Kind::Picture, .x = 100, .y = 100, .w = 48, .h = 48, .picture = coin}}, 1280, 720);
  const auto dot = [&](int x, int y) {
    const auto& t = screen.tiles()[static_cast<size_t>(y / Screen::kTile * screen.across() + x / Screen::kTile)];
    return t.used ? &t.rgba[static_cast<size_t>((y % Screen::kTile * Screen::kTile + x % Screen::kTile) * 4)] : nullptr;
  };
  CHECK(dot(124, 124) && dot(124, 124)[0] > 200 && dot(124, 124)[3] == 255 && dot(100, 100)[3] == 0 && dot(150, 124)[3] == 0);

  // From a script.
  const auto with = [&](const std::string& code) {
    script(code);
    for (const char* f : {"chest.glb", "coin.png", "coin.wav"}) fs::copy_file(from / f, temp / "p" / f);
    put("song.wav", "outside");
    put("p/bad.glb", "glTF");
  };
  const auto fails = [&](const std::string& code) {
    with(code);
    Toy toy;
    Plugins all(toy);
    all.start(temp.string(), "");
    all.happened("start", table());
    run(all, 0.1);
    return all.named("p")->trouble;
  };
  CHECK(says(fails("game.add('../song.wav', 'a', 0, 0, 0)"), "there is no"));
  CHECK(says(fails("game.add('/etc/passwd', 'a', 0, 0, 0)"), "there is no"));
  CHECK(says(fails("game.sound('../song.wav')"), "there is no"));
  CHECK(says(fails("game.music('../song.wav')"), "there is no"));
  CHECK(says(fails("game.add('bad.glb', 'a', 0, 0, 0)"), "bad.glb: it is not"));
  CHECK(says(fails("game.add('coin.png', 'a', 0, 0, 0)"), "not a .glb"));
  CHECK(says(fails("game.add('chest.glb', 'a:b', 0, 0, 0)"), "without a :"));
  CHECK(says(fails("game.picture('chest.glb', 0, 0, 9, 9)"), "not a PNG"));
  CHECK(says(fails("game.sound('coin.png')").empty() ? "no such sound is not a mistake" : "", "mistake"));
  with(R"(
game.on('start', function()
  local t = game.add('chest.glb', 'box', 1, 2, 3)
  t:size(2) t:usable(true) t:turn_to(90) t:animate('open', false)
  assert(#t:clips() == 2 and game.thing('box').name == 'p:box' and game.thing('p:box'))
  assert(game.sound('coin.wav', 50) and game.music('coin.wav'))
  local w, h = game.picture_size('coin.png')
  assert(w == 96 and h == 96)
end)
game.on('draw', function() game.picture('coin.png', 1, 2, 3, 4, { alpha = 0.5 }) end)
game.command('gone', '', function() game.thing('box'):remove() end)
game.command('bell', '', function() game.thing('bell'):remove() end)
)");
  Toy toy;
  toy.all["bell"] = {};
  Plugins all(toy);
  all.start(temp.string(), "");
  all.happened("start", table());
  run(all, 0.1);
  CHECK(all.named("p")->trouble.empty());
  if (!all.named("p")->trouble.empty()) std::printf("  %s\n", all.named("p")->trouble.c_str());
  CHECK(toy.all.count("p:box") && toy.all["p:box"].size == 2 && toy.all["p:box"].usable && toy.all["p:box"].clip == "open");
  CHECK(toy.log == std::vector<std::string>({"play 32000 50", "song coin.wav"}));
  CHECK(!all.marks().empty() && all.marks().back().picture);
  all.command("gone");
  CHECK(!toy.all.count("p:box"));
  all.again("p");
  run(all, 0.1);
  CHECK(toy.all.count("p:box"));
  all.command("bell");
  run(all, 0.1);
  CHECK(says(all.named("p")->trouble, "only what this plugin added"));
  CHECK(!toy.all.count("p:box") && toy.all.count("bell"));  // it left, with its things
}

/** The ready-made Treasures. */
void treasures(const std::string& folder) {
  fresh();
  fs::copy(fs::path(folder) / "treasures", temp / "treasures", fs::copy_options::recursive);
  put("plugins.json", R"({ "treasures": { "on": true } })");
  const std::string keep = (temp / "kept.json").string();
  Toy toy;
  toy.me = {50, 0, 50};
  const auto many = [&](const std::string& part) {
    int n = 0;
    for (const auto& t : toy.all) n += t.first.find(part) != std::string::npos;
    return n;
  };
  {
    Plugins all(toy);
    all.start(temp.string(), keep);
    all.happened("start", table({{"scene", words("main")}}));
    run(all, 0.1);
    if (!all.named("treasures")->script) std::printf("  %s\n", all.named("treasures")->trouble.c_str());
    CHECK(many("coin_") == 12 && many("chest_") == 2);
    toy.me = {7, 0, 1.5};
    run(all, 0.2);
    CHECK(many("coin_") == 11 && toy.saves["coins"] == 4 && shows(all, "+1"));
    std::string box;
    for (const auto& t : toy.all)
      if (t.second.usable) box = t.first;
    all.happened("used", table({{"thing", words(box)}}));
    all.happened("used", table({{"thing", words(box)}}));
    run(all, 1);
    CHECK(toy.all[box].clip == "open" && !toy.all[box].usable && toy.saves["coins"] > 13);
    all.keep();
  }
  const double had = toy.saves["coins"];
  toy = Toy();
  toy.me = {50, 0, 50};
  Plugins all(toy);
  all.start(temp.string(), keep);
  all.happened("start", table({{"scene", words("main")}}));
  run(all, 0.1);
  CHECK(many("coin_") == 11 && toy.saves["coins"] == had);
  all.command("treasures again");
  run(all, 0.1);
  CHECK(many("coin_") == 12);
  put("treasures/treasures.txt", "[main]\nchest at 3\n");
  all.again("treasures");
  run(all, 0.1);
  CHECK(says(all.named("treasures")->trouble, "treasures.txt, line 2: at wants 2 numbers"));
}

}  // namespace

int main(int n, char** a) {
  temp = fs::temp_directory_path() / ("omni-plugins-test-" + std::to_string(std::hash<std::string>()(fs::current_path().string()) % 100000));
  guards();
  calls();
  if (n > 1) examples(a[1]), brought(a[1]), treasures(a[1]);
  fs::remove_all(temp);
  std::printf("plugins: right %d, wrong %d\n", right, wrong);
  return wrong != 0;
}
