/*
# TyraX Xbox 360 target - libpad, answered from the 360's controllers
# (docs/xbox360-target.md).
# Licensed under Apache License 2.0
#
# The engine's own Pad class runs unchanged, as on PC (pc_pad.cpp): it sees a
# DualShock 2 in pressure mode. A is Cross, B Circle, X Square, Y Triangle, as
# on the first Xbox; the triggers say how far they are pressed.
*/

#include <cstring>
#include <tamtypes.h>
#include <libpad.h>

#include "pc_internal.hpp"
#include "xsdk/kernel.h"

namespace {

bool read(int port, INPUT_STATE* state) {
  std::memset(state, 0, sizeof(*state));
  return port >= 0 && port < 2 &&
         XamInputGetState(port, 0, state) == ERROR_SUCCESS;
}

void press(padButtonStatus* s, unsigned short bit, unsigned char* pressure,
           unsigned int force) {
  if (!force) return;
  s->btns &= static_cast<unsigned short>(~bit);  // active low
  if (pressure) *pressure = static_cast<unsigned char>(force);
}

// 0..255 with 127 as the middle; the engine counts exactly 127 as centred
// (Pad::isCentered) and a resting stick reads a little off.
unsigned char stick(int v) {
  if (v > -7000 && v < 7000) return 127;
  const int at = 127 + v * 128 / 32768;
  return static_cast<unsigned char>(at < 0 ? 0 : at > 255 ? 255 : at);
}

}  // namespace

extern "C" {

int padInit(int) { return 1; }
int padPortOpen(int, int, void*) { return 1; }

int padGetState(int port, int) {
  // Port 1 always "has" a pad: a game waits for one before it starts.
  INPUT_STATE state;
  return port == 0 || read(port, &state) ? PAD_STATE_STABLE : PAD_STATE_DISCONN;
}

void padStateInt2String(int state, char buf[16]) {
  std::strcpy(buf, state == PAD_STATE_STABLE ? "STABLE" : "DISCONN");
}

int padInfoMode(int, int, int infoMode, int index) {
  if (infoMode == PAD_MODETABLE) return index == -1 ? 1 : PAD_TYPE_DUALSHOCK;
  if (infoMode == PAD_MODECUREXID) return 1;
  return PAD_TYPE_DUALSHOCK;
}
int padSetMainMode(int, int, int, int) { return 1; }
int padInfoPressMode(int, int) { return 1; }
int padEnterPressMode(int, int) { return 1; }
unsigned char padInfoAct(int, int, int actuator, int) {
  return actuator == -1 ? 2 : 1;  // the small and the large motor
}
int padSetActAlign(int, int, const char[6]) { return 1; }
int padSetActDirect(int port, int, const char act[6]) {
  if (port < 0 || port > 1) return 1;
  INPUT_VIBRATION v;
  std::memset(&v, 0, sizeof(v));
  v.left_motor_speed =
      static_cast<uint16_t>(static_cast<unsigned char>(act[1]) * 257);
  v.right_motor_speed = act[0] ? 0xFFFF : 0;
  XamInputSetState(port, 0, &v);
  return 1;
}

unsigned char padRead(int port, int, struct padButtonStatus* s) {
  std::memset(s, 0, sizeof(*s));
  s->btns = 0xffff;
  s->ljoy_h = s->ljoy_v = s->rjoy_h = s->rjoy_v = 127;
  s->ok = 0;
  s->mode = 0x79;  // DualShock 2, analog + pressure
  INPUT_STATE state;
  if (!read(port, &state)) return 1;
  const INPUT_GAMEPAD& g = state.gamepad;
  auto down = [&](unsigned bit) { return g.buttons & bit ? 255U : 0U; };
  press(s, PAD_CROSS, &s->cross_p, down(INPUT_GAMEPAD_A));
  press(s, PAD_CIRCLE, &s->circle_p, down(INPUT_GAMEPAD_B));
  press(s, PAD_SQUARE, &s->square_p, down(INPUT_GAMEPAD_X));
  press(s, PAD_TRIANGLE, &s->triangle_p, down(INPUT_GAMEPAD_Y));
  press(s, PAD_L1, &s->l1_p, down(INPUT_GAMEPAD_LEFT_SHOULDER));
  press(s, PAD_R1, &s->r1_p, down(INPUT_GAMEPAD_RIGHT_SHOULDER));
  press(s, PAD_L2, &s->l2_p, g.left_trigger > 30 ? g.left_trigger : 0);
  press(s, PAD_R2, &s->r2_p, g.right_trigger > 30 ? g.right_trigger : 0);
  press(s, PAD_UP, &s->up_p, down(INPUT_GAMEPAD_DPAD_UP));
  press(s, PAD_DOWN, &s->down_p, down(INPUT_GAMEPAD_DPAD_DOWN));
  press(s, PAD_LEFT, &s->left_p, down(INPUT_GAMEPAD_DPAD_LEFT));
  press(s, PAD_RIGHT, &s->right_p, down(INPUT_GAMEPAD_DPAD_RIGHT));
  press(s, PAD_START, nullptr, down(INPUT_GAMEPAD_START));
  press(s, PAD_SELECT, nullptr, down(INPUT_GAMEPAD_BACK));
  press(s, PAD_L3, nullptr, down(INPUT_GAMEPAD_LEFT_THUMB));
  press(s, PAD_R3, nullptr, down(INPUT_GAMEPAD_RIGHT_THUMB));
  s->ljoy_h = stick(g.thumb_lx);
  s->ljoy_v = stick(-g.thumb_ly);  // up is plus on a 360, 0 on a PS2
  s->rjoy_h = stick(g.thumb_rx);
  s->rjoy_v = stick(-g.thumb_ry);
  return 1;
}

}  // extern "C"

// Shaking that a game asks for with every picture (pc_internal.hpp). A motor
// goes on until it is told otherwise, so only changes are sent.
namespace Tyra::Platform::Pc {
void shake(float heavy, float light, int pad) {
  static uint16_t said[2][2] = {};
  if (pad < 0 || pad > 1) return;
  const auto part = [](float v) { return static_cast<uint16_t>((v < 0 ? 0.0F : v > 1 ? 1.0F : v) * 65535); };
  const INPUT_VIBRATION now = {part(heavy), part(light)};
  if (now.left_motor_speed == said[pad][0] && now.right_motor_speed == said[pad][1]) return;
  if (XamInputSetState(pad, 0, &now) != ERROR_SUCCESS) return;  // nobody there: tried again
  said[pad][0] = now.left_motor_speed, said[pad][1] = now.right_motor_speed;
}
}  // namespace Tyra::Platform::Pc
