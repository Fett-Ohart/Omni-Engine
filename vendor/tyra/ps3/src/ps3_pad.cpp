/*
# TyraX PS3 target - libpad, answered from the PS3's controllers
# (docs/ps3-target.md).
# Licensed under Apache License 2.0
#
# The engine's own Pad class runs unchanged, as on PC (pc_pad.cpp): it sees a
# DualShock 2 in pressure mode. A DualShock 3 measures how hard its buttons
# are pressed too, so nothing is made up here.
*/

#include <cstring>
#include <io/pad.h>
#undef PAD_TYPE_DUALSHOCK
#include <tamtypes.h>
#include <libpad.h>

namespace {

bool started = false;
struct Port {
  padData last;
  bool any = false;
  bool pressure = false;
} ports[2];

void press(padButtonStatus* s, unsigned short bit, unsigned char* pressure,
           unsigned int down, unsigned int force) {
  if (!down) return;
  s->btns &= static_cast<unsigned short>(~bit);  // active low
  if (pressure) *pressure = force ? static_cast<unsigned char>(force) : 255;
}

// A resting stick reads a little off its middle; the engine counts exactly
// 127 as centred (Pad::isCentered).
unsigned char stick(unsigned int v) {
  return v > 112 && v < 144 ? 127 : static_cast<unsigned char>(v);
}

bool connected(int port) {
  padInfo info;
  return port >= 0 && port < 2 && started && ioPadGetInfo(&info) == 0 &&
         info.status[port] != 0;
}

}  // namespace

extern "C" {

int padInit(int) {
  if (!started) started = ioPadInit(7) == 0;
  return 1;
}
int padPortOpen(int, int, void*) { return 1; }

int padGetState(int port, int) {
  // Port 1 always "has" a pad: a game waits for one before it starts.
  return port == 0 || connected(port) ? PAD_STATE_STABLE : PAD_STATE_DISCONN;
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
  if (!connected(port)) return 1;
  padActParam p;
  std::memset(&p, 0, sizeof(p));
  p.motor[0] = act[0] ? 1 : 0;  // small: on or off
  p.motor[1] = static_cast<u8>(act[1]);
  ioPadSetActDirect(port, &p);
  return 1;
}

unsigned char padRead(int port, int, struct padButtonStatus* s) {
  std::memset(s, 0, sizeof(*s));
  s->btns = 0xffff;
  s->ljoy_h = s->ljoy_v = s->rjoy_h = s->rjoy_v = 127;
  s->ok = 0;
  s->mode = 0x79;  // DualShock 2, analog + pressure
  if (port < 0 || port > 1) return 1;
  Port& p = ports[port];
  if (!connected(port)) {
    p.any = p.pressure = false;
    return 1;
  }
  if (!p.pressure) p.pressure = ioPadSetPressMode(port, 1) == 0;
  // len 0 = nothing changed since the last read: the last state still holds.
  padData now;
  if (ioPadGetData(port, &now) == 0 && now.len > 0) {
    p.last = now;
    p.any = true;
  }
  if (!p.any) return 1;
  const padData& d = p.last;
  press(s, PAD_CROSS, &s->cross_p, d.BTN_CROSS, d.PRE_CROSS);
  press(s, PAD_CIRCLE, &s->circle_p, d.BTN_CIRCLE, d.PRE_CIRCLE);
  press(s, PAD_SQUARE, &s->square_p, d.BTN_SQUARE, d.PRE_SQUARE);
  press(s, PAD_TRIANGLE, &s->triangle_p, d.BTN_TRIANGLE, d.PRE_TRIANGLE);
  press(s, PAD_L1, &s->l1_p, d.BTN_L1, d.PRE_L1);
  press(s, PAD_R1, &s->r1_p, d.BTN_R1, d.PRE_R1);
  press(s, PAD_L2, &s->l2_p, d.BTN_L2, d.PRE_L2);
  press(s, PAD_R2, &s->r2_p, d.BTN_R2, d.PRE_R2);
  press(s, PAD_UP, &s->up_p, d.BTN_UP, d.PRE_UP);
  press(s, PAD_DOWN, &s->down_p, d.BTN_DOWN, d.PRE_DOWN);
  press(s, PAD_LEFT, &s->left_p, d.BTN_LEFT, d.PRE_LEFT);
  press(s, PAD_RIGHT, &s->right_p, d.BTN_RIGHT, d.PRE_RIGHT);
  press(s, PAD_START, nullptr, d.BTN_START, 0);
  press(s, PAD_SELECT, nullptr, d.BTN_SELECT, 0);
  press(s, PAD_L3, nullptr, d.BTN_L3, 0);
  press(s, PAD_R3, nullptr, d.BTN_R3, 0);
  s->ljoy_h = stick(d.ANA_L_H);
  s->ljoy_v = stick(d.ANA_L_V);
  s->rjoy_h = stick(d.ANA_R_H);
  s->rjoy_v = stick(d.ANA_R_V);
  return 1;
}

}  // extern "C"

// Shaking that a game asks for with every picture (pc_internal.hpp). A motor goes
// on until it is told otherwise, so only changes are sent.
namespace Tyra::Platform::Pc {
void shake(float heavy, float light, int pad) {
  static u8 said[2][2] = {};
  if (pad < 0 || pad > 1 || !connected(pad)) return;
  const auto part = [](float v) { return v < 0 ? 0.0F : v > 1 ? 1.0F : v; };
  // The small motor only knows on and off.
  const u8 now[2] = {static_cast<u8>(part(light) > 0.25F), static_cast<u8>(part(heavy) * 255)};
  if (now[0] == said[pad][0] && now[1] == said[pad][1]) return;
  std::memcpy(said[pad], now, sizeof now);
  padActParam p;
  std::memset(&p, 0, sizeof(p));
  p.motor[0] = now[0], p.motor[1] = now[1];
  ioPadSetActDirect(pad, &p);
}
}  // namespace Tyra::Platform::Pc
