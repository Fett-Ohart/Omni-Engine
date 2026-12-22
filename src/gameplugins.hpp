#pragma once

#include <string>
#include <vector>

#include "json.hpp"

// Plugins of a finished PC game (docs/plugins.md): one folder each in the
// game's plugins/ folder, with a plugin.json, more content and a script. The
// game reads plugins.json there to know which are on and how they are set.
// The editor only lists them and writes that one file; what a plugin does is
// the game's business. No ImGui, no App.
namespace gameplugins {

struct Setting {
    std::string id, what;
    json::Value is;  // a number, words or true/false
};

struct Info {
    std::string folder;  // its folder's name = its id
    std::string name, version, about, author;
    bool on = false;
    std::vector<Setting> settings;
    std::string problem;  // "" = fine
};

/** The plugins folder for what somebody picked: the game's folder, or its
 * plugins folder itself. */
std::string rootFor(const std::string& picked);

std::vector<Info> list(const std::string& root);

// Each returns "" or why not. What the game wrote about other plugins stays.
std::string setOn(const std::string& root, const Info& p, bool on);
std::string set(const std::string& root, const Info& p, const std::string& setting, const json::Value& v);
/** Copies a folder holding plugin.json in; never over one that is there. */
std::string install(const std::string& root, const std::string& source);

/** `//` comments and commas before a } or ] taken out: the game allows both. */
std::string plainJson(const std::string& text);

}  // namespace gameplugins
