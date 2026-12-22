/*
# TyraX Omni PC target - plugins: folders that add to a finished game without
# building it again (docs/plugins-for-games.md). Each has a plugin.json and a
# Lua script that is told what happens and may act through a short list of
# calls. One that makes a mistake is turned off and says why; the game goes on
# without it. Which are on and how they are set is in plugins.json, the file
# the editor's Plugins tab writes (src/gameplugins.hpp reads it for both).
# Knows nothing of the engine: the game is a World.
# Licensed under Apache License 2.0
*/

#pragma once

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "gameplugins.hpp"
#include "screen.hpp"
#include "world.hpp"

namespace omni::plugins {

using Value = json::Value;

/** What a plugin is written against ("api" in plugin.json). Raised when a call
 * changes its meaning; plugins that ask for a newer one are refused. */
constexpr int kApi = 1;

class Script;

struct Plugin {
  gameplugins::Info info;  // info.folder is its id
  std::vector<std::string> needs;
  std::map<std::string, std::string> files;  // its texts, by path in the folder
  std::string trouble;                       // why it can't run, "" = fine
  Value saved;
  std::shared_ptr<Script> script;  // while it runs
  // What it brought and used so far, by path in the folder.
  std::map<std::string, std::shared_ptr<const Model>> models;
  std::map<std::string, std::shared_ptr<const Picture>> pictures;
  std::map<std::string, std::shared_ptr<const Sound>> sounds;
  std::set<std::string> things;  // it has in the world
};

struct Command {
  std::string name, help, plugin;  // plugin "" = the host's own
};

class Plugins {
 public:
  explicit Plugins(World& world);
  ~Plugins();
  Plugins(const Plugins&) = delete;
  Plugins& operator=(const Plugins&) = delete;

  /** Reads the plugins in `folder` and starts those that are on. What scripts
   * keep in `saved` goes into the file `keep` ("" = nowhere). */
  void start(const std::string& folder, const std::string& keep);
  bool any() const { return !all_.empty(); }

  /** Once a frame. */
  void step(double seconds);
  /** Tells the scripts, now. */
  void happened(const std::string& event, const Value& details);
  /** Writes `saved` down if it changed. */
  void keep();

  /** A line for the command window; the answer to show. */
  std::string command(const std::string& line);
  std::vector<Command> commands() const;

  /** What is on the screen now, the lowest first. */
  std::vector<Mark> marks();
  void size(float width) { width_ = width; }  // the screen's, kTall high
  /** A plugin reads what is typed: keys are not for the game now. */
  bool typing() const;
  /** A plugin makes the player stand still, or reads what is typed. */
  bool busy() const { return held_; }

  const std::vector<std::unique_ptr<Plugin>>& all() const { return all_; }
  Plugin* named(const std::string& id) const;
  std::string turn(const std::string& id, bool on);
  std::string again(const std::string& id);
  std::string set(const std::string& id, const std::string& setting, const std::string& value);

 private:
  friend class Script;
  struct Shot {
    Plugin* of;
    Place eye, at;
  };
  struct Toast {
    std::string text;
    double left;
  };
  void read(Plugin& p);
  /** A file in its folder, whole. */
  std::string bring(const Plugin& p, const std::string& path, std::string& why) const;
  std::string where(const Plugin& p, const std::string& path) const;  // "" = not one of its own
  void run(Plugin& p);
  void failed(Plugin& p, const std::string& why);
  void stopped(Plugin& p);
  std::string lacks(const Plugin& p) const;
  void say(const std::string& text, double seconds = 4);
  void settle();

  World& world_;
  Screen screen_;  // for measuring
  std::string folder_, keepAt_, kept_;
  std::vector<std::unique_ptr<Plugin>> all_;
  std::vector<std::function<void()>> later_;  // after the scripts had their turn
  std::vector<std::pair<std::string, Value>> post_;  // game.tell
  std::vector<Shot> shots_;                          // the last one taken counts
  std::vector<Toast> toasts_;
  float width_ = kTall * 16 / 9;
  double sinceKept_ = 0, fps_ = 60;
  bool held_ = false, faded_ = false, hidden_ = false, framed_ = false;
};

Value number(double n);
Value words(const std::string& s);
Value yes(bool b);
Value table(std::vector<std::pair<std::string, Value>> of = {});

}  // namespace omni::plugins
