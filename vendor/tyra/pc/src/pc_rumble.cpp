/*
# TyraX PC target - the controller in the player's hands shakes
# (docs/pc-target.md).
# Licensed under Apache License 2.0
#
# GLFW only listens to controllers, so this asks Linux itself: a controller is
# one of the files in /dev/input, and takes a strength for its heavy and its
# light motor. A thread of its own does the asking, because a controller that
# another program makes up, as Steam does, may answer late. It only starts once
# a game asks for shaking. Elsewhere than on Linux nothing shakes.
*/

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#ifdef __linux__
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <vector>
#endif

#include "pc_internal.hpp"

namespace {

struct Rumble {
  explicit Rumble(int pad_) : joystick(GLFW_JOYSTICK_1 + pad_), thread([this](std::stop_token end) { work(end); }) {}

  void step(float heavy, float light) {
    const char* name = glfwJoystickIsGamepad(joystick) ? glfwGetJoystickName(joystick) : nullptr;
    // In sixteenths, so that a slow fade isn't a message a picture.
    const auto part = [](float v) { return static_cast<int>(std::lround(std::clamp(v, 0.0F, 1.0F) * 16)); };
    const int now = part(heavy) * 17 + part(light);
    const auto at = std::chrono::steady_clock::now();
    const bool again = now > 0 && at - told > std::chrono::milliseconds(120);
    if (now == level && !again && (name ? name : "") == pad) return;
    level = now, told = at, pad = name ? name : "";
    const std::lock_guard lock(mutex);
    asked = {pad, now, true}, wake.notify_one();
  }

 private:
  struct Ask {
    std::string pad;  // "" without one
    int level = 0;    // 0..16 for the heavy motor, times 17, and 0..16 for the light one
    bool fresh = false;
  };

  void work(std::stop_token end) {
    Device device;
    std::string of;
    while (!end.stop_requested()) {
      Ask ask;
      {
        std::unique_lock lock(mutex);
        if (!wake.wait(lock, end, [&] { return asked.fresh; })) return;
        ask = asked, asked.fresh = false;
      }
      if (ask.pad != of) device.close(), of = ask.pad, device.open(of);
      device.shake(static_cast<float>(ask.level / 17) / 16, static_cast<float>(ask.level % 17) / 16);
    }
  }

#ifdef __linux__
  struct Device {
    int file = -1;
    std::int16_t effect = -1;  // the controller's number for our shaking

    ~Device() { close(); }
    void close() {
      if (file >= 0) ::close(file);  // Linux ends the shaking with it
      file = -1, effect = -1;
    }
    // The first controller of that name that can shake, as GLFW counts them.
    void open(const std::string& name) {
      if (name.empty()) return;
      std::vector<std::string> events;
      if (DIR* folder = opendir("/dev/input")) {
        while (const dirent* e = readdir(folder))
          if (std::string(e->d_name).starts_with("event")) events.push_back(std::string("/dev/input/") + e->d_name);
        closedir(folder);
      }
      std::sort(events.begin(), events.end());
      for (const std::string& path : events) {
        file = ::open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (file < 0) continue;
        char is[256] = {};
        unsigned char can[FF_CNT / 8] = {};
        if (ioctl(file, EVIOCGNAME(sizeof is - 1), is) >= 0 && name == is && ioctl(file, EVIOCGBIT(EV_FF, sizeof can), can) >= 0 && can[FF_RUMBLE / 8] >> FF_RUMBLE % 8 & 1) return;
        close();
      }
    }
    void shake(float heavy, float light) {
      const bool on = heavy > 0 || light > 0;
      if (file < 0 || (!on && effect < 0)) return;
      if (on) {
        ff_effect e = {};
        e.type = FF_RUMBLE, e.id = effect, e.replay.length = 250;
        e.u.rumble.strong_magnitude = static_cast<std::uint16_t>(heavy * 65535);
        e.u.rumble.weak_magnitude = static_cast<std::uint16_t>(light * 65535);
        if (ioctl(file, EVIOCSFF, &e) < 0) return close();
        effect = e.id;
      }
      input_event play = {};
      play.type = EV_FF, play.code = static_cast<std::uint16_t>(effect), play.value = on;
      if (write(file, &play, sizeof play) < 0) close();
    }
  };
#else
  struct Device {
    void close() {}
    void open(const std::string&) {}
    void shake(float, float) {}
  };
#endif

  int joystick, level = 0;
  std::string pad;
  std::chrono::steady_clock::time_point told;
  std::mutex mutex;
  std::condition_variable_any wake;
  Ask asked;
  std::jthread thread;  // last: it uses all of the above
};

}  // namespace

namespace Tyra::Platform::Pc {

void shake(float heavy, float light, int pad) {
  static std::unique_ptr<Rumble> pads[2];
  if (pad < 0 || pad > 1) return;
  if (!pads[pad]) {
    if (heavy <= 0 && light <= 0) return;
    pads[pad] = std::make_unique<Rumble>(pad);
  }
  pads[pad]->step(heavy, light);
}

}  // namespace Tyra::Platform::Pc
