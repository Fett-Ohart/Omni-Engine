/*
# TyraX Omni PC target - one plugin's Lua script, in a Lua of its own. It can
# reach the calls in script.cpp and nothing else: no files but the plugin's own
# texts, no network, no other plugin's insides. A call that runs too long or
# takes too much memory is stopped. That guards against mistakes, not against
# someone who means harm.
# Licensed under Apache License 2.0
*/

#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "plugins.hpp"

struct lua_State;

namespace omni::plugins {

class Script {
 public:
  Script(Plugins& all, Plugin& plugin);
  ~Script();
  Script(const Script&) = delete;
  Script& operator=(const Script&) = delete;

  /** Each gives false and `why` when the script failed. */
  bool begin(std::string& why);
  bool step(double seconds, std::string& why);  // its timers
  bool tell(const std::string& event, const Value& details, std::string& why);
  bool keep(Value& saved, std::string& why);
  bool command(const std::string& name, const std::vector<std::string>& words, std::string& answer, std::string& why);

  static const std::vector<std::string>& events();

  // What it asks for as long as it runs.
  std::string shown;
  std::vector<Mark> marks;
  bool typing = false, holding = false, hudOff = false;
  double fade = 0;
  std::map<std::string, std::string> helps;  // its commands

 private:
  struct Calls;
  bool guarded(const std::function<void(lua_State*)>& what, std::string& why);

  Plugins& all_;
  Plugin& plugin_;
  lua_State* lua_ = nullptr;
  size_t used_ = 0;      // bytes
  long long steps_ = 0;  // left for this call
  std::map<std::string, std::vector<int>> on_;
  struct Timer {
    double every, left;
    int what;
    bool once;
  };
  std::vector<Timer> timers_;
  std::map<std::string, int> commands_;
  double time_ = 0;
};

}  // namespace omni::plugins
