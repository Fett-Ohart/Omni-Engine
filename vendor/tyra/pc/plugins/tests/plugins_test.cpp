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

}  // namespace

int main(int n, char** a) {
  temp = fs::temp_directory_path() / ("omni-plugins-test-" + std::to_string(std::hash<std::string>()(fs::current_path().string()) % 100000));
  guards();
  calls();
  if (n > 1) examples(a[1]);
  fs::remove_all(temp);
  std::printf("plugins: right %d, wrong %d\n", right, wrong);
  return wrong != 0;
}
