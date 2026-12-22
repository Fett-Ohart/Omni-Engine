/*
# TyraX Omni PC target - the models, pictures and sounds a plugin brings in its
# own folder (docs/plugins-for-games.md), read into plain numbers. Knows
# nothing of the engine: game_link.cpp draws and plays them.
# Licensed under Apache License 2.0
*/

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace omni::plugins {

struct Picture {
  int w = 0, h = 0;
  std::vector<uint8_t> rgba;  // plain alpha 0..255
  /** From a PNG or JPG; null and `why` when it can't be read. */
  static std::shared_ptr<const Picture> read(const std::string& bytes, std::string& why);
};

/** One channel, 16 bit. */
struct Sound {
  int rate = 0;
  std::vector<int16_t> pcm;
  /** From a WAV file, 8 or 16 bit. */
  static std::shared_ptr<const Sound> read(const std::string& bytes, std::string& why);
  /** Can the engine stream it as music: a plain WAV, one or two channels.
   * `head` is how the file begins. */
  static bool streams(const std::string& head);
  /** As the engine's sound effects are stored: a 16 byte header, then blocks
   * of 28 samples in 16 bytes. */
  std::vector<uint8_t> packed() const;
};

/** From a .glb: triangles, pictures and movements, standing on y = 0 as made. */
class Model {
 public:
  static std::shared_ptr<const Model> read(const std::string& bytes, std::string& why);
  ~Model();

  struct Part {
    std::vector<float> uv;  // 2 a corner
    size_t corners = 0;
    std::array<float, 4> color{1, 1, 1, 1};
    int picture = -1;
    bool glass = false;  // lets what is behind it through
  };
  struct Shape {  // of one part, 3 a corner
    std::vector<float> at, normal;
  };
  struct Moment {
    int clip = -1;  // -1 = as it was made
    double time = 0;
  };
  std::vector<Part> parts;
  std::vector<std::shared_ptr<const Picture>> pictures;
  std::vector<std::string> clips;
  std::array<float, 3> low{}, high{};  // its box, as it was made

  int clip(const std::string& name) const;  // -1 = none of that name
  double length(int clip) const;
  /** All its parts at a moment, `mix` of the way from `was` to `is`. */
  void pose(const Moment& was, const Moment& is, double mix, std::vector<Shape>& out) const;

 private:
  Model();
  struct Inside;
  std::unique_ptr<Inside> in_;
};

}  // namespace omni::plugins
