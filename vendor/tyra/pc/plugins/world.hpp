/*
# TyraX Omni PC target - what a plugin can see and do of the running game
# (docs/plugins-for-games.md). The game fills it in (game_link.cpp); the tests
# have a small made-up one.
# Licensed under Apache License 2.0
*/

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "model.hpp"

namespace omni::plugins {

struct Place {
  double x = 0, y = 0, z = 0;
};

struct Hit {
  double far = 0;
  Place at;
  std::string thing;  // empty: the ground, or a thing without a name
};

/** Things, sounds, events, ... go by the names they have in the editor. The
 * calls that give a bool say whether there is anything of that name. */
class World {
 public:
  virtual ~World() = default;

  virtual std::vector<std::string> things() { return {}; }
  virtual bool has(const std::string&) { return false; }
  virtual bool where(const std::string&, Place&) { return false; }
  virtual void move(const std::string&, const Place&) {}
  virtual double facing(const std::string&) { return 0; }  // degrees, 0 = +Z
  virtual void turn(const std::string&, double) {}
  virtual bool seen(const std::string&) { return false; }
  virtual void show(const std::string&, bool) {}
  virtual void color(const std::string&, double, double, double) {}
  virtual void animate(const std::string&, const std::string&, bool, double, double) {}
  virtual void talk(const std::string&, double) {}
  virtual void emote(const std::string&, int, double) {}

  // What plugins bring. Theirs are named <plugin>:<name>, and go by the calls
  // above like all others.
  virtual bool add(const std::string&, std::shared_ptr<const Model>, const Place&) { return false; }
  virtual void remove(const std::string&) {}
  virtual void size(const std::string&, double) {}
  virtual void usable(const std::string&, bool) {}
  virtual std::vector<std::string> clips(const std::string&) { return {}; }  // only of theirs
  virtual bool play(const std::shared_ptr<const Sound>&, int) { return false; }
  virtual bool playFile(const std::string&) { return false; }  // a WAV, as music

  virtual Place player() { return {}; }  // its feet
  virtual Place eye() { return {}; }     // the game's own camera
  virtual Place look() { return {0, 0, 1}; }
  virtual void putPlayer(const Place&, double) {}
  virtual void hold(bool) {}  // the player stands still

  /** Where the picture is taken from now. Returns false while the game itself
   * (a cutscene) has the camera. */
  virtual bool camera(const Place&, const Place&) { return true; }
  virtual void freeCamera() {}
  virtual void shake(double, double) {}
  virtual void fade(double) {}
  virtual void hud(bool) {}
  /** On the screen, 0..1 from its top left corner; false = behind it. */
  virtual bool onScreen(const Place&, double&, double&) { return false; }

  virtual double ground(double, double) { return 0; }
  virtual bool ray(const Place&, const Place&, double, double, const std::string&, Hit&) { return false; }

  virtual std::string scene() { return ""; }
  virtual std::vector<std::string> scenes() { return {}; }
  virtual bool go(const std::string&) { return false; }
  virtual std::vector<std::string> values() { return {}; }
  virtual bool value(const std::string&, double&) { return false; }
  virtual bool setValue(const std::string&, double) { return false; }
  virtual bool send(const std::string&, double) { return false; }
  virtual bool sound(const std::string&, int) { return false; }
  virtual bool music(const std::string&) { return false; }  // "" = silence

  virtual bool pressed(const std::string&) { return false; }  // just now
  virtual bool held(const std::string&) { return false; }
  virtual bool key(const std::string&) { return false; }  // on the keyboard, held
};

}  // namespace omni::plugins
