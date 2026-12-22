/*
 * TyraX PC target - the sound of a Modern game (docs/modern-sound.md): every
 * sound in full quality, mixed into left and right. Once, or going on for as
 * long as somebody keeps asking for it; at a spot in the world, or just there,
 * as a menu's are. Far off, behind a wall and under water it is quieter and
 * duller; a cave and a room ring by their size. People speak: a recording each,
 * that goes along with whoever says it, over quieter music.
 *
 * It plays beside the engine's own audio, whose 48 voices are the PS2's and
 * stay as they are: a game that never makes a Mixer hears no difference. The
 * mixer (pc_modern_sound.cpp) needs neither the engine nor a sound card, so it
 * is tested without them; Speaker (pc_modern_speaker.cpp) is the sound card.
 * Licensed under Apache License 2.0
 */
#pragma once

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <vector>

namespace Tyra::Platform::Modern::Sound {

constexpr int kRate = 48000;

enum class Group { Effects, Nature, Menu, Music, Voices, kCount };

/** A sound of the game, by its name. */
struct Kind {
  std::vector<std::vector<float>> takes;  // one is picked, never the same twice
  Group group = Group::Effects;
  float loud = 1;
  float vary = 0.06F;        // how much the pitch and loudness differ each time
  float near = 2, far = 40;  // metres: full loudness, and silence
  bool goesOn = false;       // a loop, for keep()
  float rest = 0.03F;        // seconds before the same one may start again
};

/** How a sound is played this once. */
struct Way {
  float loud = 1, pitch = 1;
  float wait = 0;  // seconds until it starts
  float side = 0;  // -1 left to 1 right, for one that has no place
};

class Mixer {
 public:
  Mixer();

  /** All the sounds there are, in the place of those before. */
  void set(std::map<std::string, Kind> all);

  /** One more sound, or another in the place of one of that name. */
  void add(const std::string& name, Kind kind);

  /** at: where in the world; none = no place, as in a menu. False when there
   * is no such sound, or it is too far off to be heard. */
  bool play(const std::string& name, const double* at = nullptr, float loud = 1, float pitch = 1) { return play(name, at, Way{loud, pitch, 0, 0}); }
  bool play(const std::string& name, const double* at, const Way& way);
  /** Goes on while it is asked for, at least a few times a second; then it
   * fades. key tells two of the same apart. open: 1 bright, near 0 dull, as
   * the rain is from inside. */
  void keep(const std::string& key, const std::string& name, float loud, const double* at = nullptr, float pitch = 1, float open = 1);

  using Words = std::shared_ptr<const std::vector<float>>;
  /** `who` says these words, and stops saying whatever they were at. For words
   * the music steps back; not for a grunt. */
  void speak(const std::string& who, Words words, const double* at = nullptr, float loud = 1, bool asks = true);
  /** They have moved. */
  void speaker(const std::string& who, const double at[3]);
  /** Not another word; it takes a moment, or it would click. */
  void quiet(const std::string& who);
  /** Seconds until they have said it; 0 = they say nothing. */
  double speaking(const std::string& who) const;
  /** How loud they are just now, about 0 to 1, for a mouth or a hand. */
  float mouth(const std::string& who) const;
  /** Everybody holds their breath, as while the game stands still. */
  void hold(bool on);

  /** Who hears: where they are, and the way to their right over the ground. */
  void ear(const double at[3], float rightX, float rightZ);
  /** How much it rings where one is (0 outdoors, 0.3 a room, 1 a big cave),
   * and how many metres it is from wall to wall. */
  void ring(float how, float across = 25);
  /** 1 = the ears are under water. Menus and music are not. */
  void under(float how);
  /** 0 to 1; kCount is everything together. */
  void volume(Group g, float v);
  float volume(Group g) const { return volume_[static_cast<size_t>(g)]; }
  /** Everything stops, such as for a new game. */
  void hush();

  /** The next of it: left and right in turn, never over 1. Any thread. */
  void render(float* out, int frames);

  bool has(const std::string& name) const { return kinds_.contains(name); }
  const std::map<std::string, Kind>& kinds() const { return kinds_; }
  int playing() const;
  /** How much of a wall is between the ears and a spot, 0 to 1. Asked by
   * play() and now and then by keep(), in the thread that calls them. */
  std::function<float(const double at[3])> between;
  /** Told of each sound that starts, for tests. */
  std::function<void(const std::string& name, float loud)> heard;

 private:
  struct Voice {
    const Kind* kind = nullptr;
    const std::vector<float>* take = nullptr;
    std::string key;       // of a loop
    std::string who;       // of somebody who speaks
    Words words;           // what they say: take points into it
    bool stops = false, asks = true;  // asks the music to step back
    float mouth = 0;
    double from = 0, pitch = 1;
    float loud = 1;
    bool placed = false;
    std::array<double, 3> at{};
    float gain[2] = {0, 0}, dull[2] = {0, 0};
    float wall = 0, wallNow = 0, open = 1, side = 0;
    int wait = 0;          // frames until it starts
    double looked = 0;     // when the wall was last asked about
    float asked = 0;       // seconds since a loop was last asked for
    bool fresh = true;
  };
  struct Aim {
    float left = 0, right = 0, open = 1;  // open: 1 bright, near 0 dull
  };
  Aim aim(const Voice& v) const;
  Voice* saying(const std::string& who);
  const Voice* saying(const std::string& who) const { return const_cast<Mixer*>(this)->saying(who); }
  void fit(float across);
  void echo(float in, float& left, float& right);

  mutable std::mutex busy_;
  std::map<std::string, Kind> kinds_;
  std::map<const Kind*, std::pair<double, size_t>> last_;  // when it started, and which take
  std::vector<Voice> voices_;
  std::array<float, static_cast<size_t>(Group::kCount) + 1> volume_{1, 1, 1, 1, 1, 1};
  std::array<double, 3> ear_{};
  float right_[2] = {1, 0}, ring_ = 0, ringNow_ = 0, under_ = 0, underNow_ = 0;
  bool held_ = false;
  float aside_ = 0;        // how far music and nature have stepped back for words
  Kind words_;             // how everybody speaks
  float across_ = 25, acrossNow_ = 25;
  double clock_ = 0;       // seconds rendered
  std::minstd_rand dice_{7};
  std::array<std::vector<float>, 4> lines_;
  std::array<size_t, 4> head_{}, long_{};  // where each delay is, and how long it is for this room
  std::array<float, 4> damp_{};
};

/** An Ogg Vorbis file's sound, one channel at kRate; or nothing. */
std::vector<float> decodeOgg(const std::string& bytes);

/** The sound card. It asks the mixer for more from a thread of its own, so the
 * mixer has to live longer. Without a sound card, or with TYRA_PC_SILENT=1, it
 * does nothing. */
class Speaker {
 public:
  Speaker();
  ~Speaker();
  void start(Mixer& from);

 private:
  struct Inside;
  std::unique_ptr<Inside> in;
};

}  // namespace Tyra::Platform::Modern::Sound
