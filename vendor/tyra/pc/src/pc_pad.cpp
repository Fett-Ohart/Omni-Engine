/*
# TyraX PC target - libpad, answered from a PC gamepad or the keyboard
# (docs/pc-target.md).
# Licensed under Apache License 2.0
#
# The engine's own Pad class (src/pad/pad.cpp) runs unchanged: it opens the
# port, sees a DualShock in pressure mode and reads padButtonStatus every
# frame. These functions fill that status from GLFW: the first PC gamepad on
# port 0 (Xbox, PlayStation, Switch Pro, Steam Deck - GLFW's SDL mapping
# database names them all), the second on port 1, and the keyboard on port 0
# too, merged with the pad.
#
# Keyboard (port 0): arrows = d-pad, WASD = left stick, IJKL = right stick,
# Space = Cross, Backspace = Circle, R = Square, E = Triangle, 1/2 = L1/L2,
# 3/4 = R1/R2, Enter = Start, Tab = Select, F/G = L3/R3.
*/

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <cstring>
#include <tamtypes.h>
#include <libpad.h>

#include "pc_internal.hpp"

namespace {

using Tyra::Platform::Pc::window;

bool keysToo = true;

bool key(int k) {
  GLFWwindow* w = window();
  return w && !Tyra::Platform::Pc::overlay().typing && glfwGetKey(w, k) == GLFW_PRESS;
}

unsigned char axisToByte(float v) {
  if (v < -1.0F) v = -1.0F;
  if (v > 1.0F) v = 1.0F;
  // PS2 sticks: 0 = full left / up, 127 centred, 255 = full right / down.
  // Inside a small dead zone report exactly 127, as a resting DualShock does,
  // so Pad::isCentered stays true.
  if (v > -0.12F && v < 0.12F) return 127;
  return static_cast<unsigned char>((v + 1.0F) * 127.5F);
}

void press(padButtonStatus* s, unsigned short bit, unsigned char* pressure) {
  s->btns &= static_cast<unsigned short>(~bit);  // active low
  if (pressure) *pressure = 255;
}

}  // namespace

void Tyra::Platform::Pc::padKeys(bool on) { keysToo = on; }

extern "C" {

int padInit(int) { return 1; }
int padPortOpen(int, int, void*) { return 1; }

int padGetState(int port, int) {
  if (port == 0) return PAD_STATE_STABLE;  // keyboard counts as pad 1
  return glfwJoystickIsGamepad(GLFW_JOYSTICK_1 + port) ? PAD_STATE_STABLE
                                                       : PAD_STATE_DISCONN;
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
unsigned char padInfoAct(int, int, int, int) { return 0; }
int padSetActAlign(int, int, const char[6]) { return 1; }
int padSetActDirect(int, int, const char[6]) { return 1; }

unsigned char padRead(int port, int, struct padButtonStatus* s) {
  std::memset(s, 0, sizeof(*s));
  s->btns = 0xffff;
  s->ljoy_h = s->ljoy_v = s->rjoy_h = s->rjoy_v = 127;

  GLFWgamepadstate g;
  if (glfwGetGamepadState(GLFW_JOYSTICK_1 + port, &g)) {
    const unsigned char* b = g.buttons;
    if (b[GLFW_GAMEPAD_BUTTON_A]) press(s, PAD_CROSS, &s->cross_p);
    if (b[GLFW_GAMEPAD_BUTTON_B]) press(s, PAD_CIRCLE, &s->circle_p);
    if (b[GLFW_GAMEPAD_BUTTON_X]) press(s, PAD_SQUARE, &s->square_p);
    if (b[GLFW_GAMEPAD_BUTTON_Y]) press(s, PAD_TRIANGLE, &s->triangle_p);
    if (b[GLFW_GAMEPAD_BUTTON_LEFT_BUMPER]) press(s, PAD_L1, &s->l1_p);
    if (b[GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER]) press(s, PAD_R1, &s->r1_p);
    if (g.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] > 0.0F) press(s, PAD_L2, &s->l2_p);
    if (g.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] > 0.0F) press(s, PAD_R2, &s->r2_p);
    if (b[GLFW_GAMEPAD_BUTTON_BACK]) press(s, PAD_SELECT, nullptr);
    if (b[GLFW_GAMEPAD_BUTTON_START]) press(s, PAD_START, nullptr);
    if (b[GLFW_GAMEPAD_BUTTON_LEFT_THUMB]) press(s, PAD_L3, nullptr);
    if (b[GLFW_GAMEPAD_BUTTON_RIGHT_THUMB]) press(s, PAD_R3, nullptr);
    if (b[GLFW_GAMEPAD_BUTTON_DPAD_UP]) press(s, PAD_UP, &s->up_p);
    if (b[GLFW_GAMEPAD_BUTTON_DPAD_DOWN]) press(s, PAD_DOWN, &s->down_p);
    if (b[GLFW_GAMEPAD_BUTTON_DPAD_LEFT]) press(s, PAD_LEFT, &s->left_p);
    if (b[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT]) press(s, PAD_RIGHT, &s->right_p);
    s->ljoy_h = axisToByte(g.axes[GLFW_GAMEPAD_AXIS_LEFT_X]);
    s->ljoy_v = axisToByte(g.axes[GLFW_GAMEPAD_AXIS_LEFT_Y]);
    s->rjoy_h = axisToByte(g.axes[GLFW_GAMEPAD_AXIS_RIGHT_X]);
    s->rjoy_v = axisToByte(g.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y]);
  }

  if (port == 0 && keysToo) {
    if (key(GLFW_KEY_SPACE)) press(s, PAD_CROSS, &s->cross_p);
    if (key(GLFW_KEY_BACKSPACE)) press(s, PAD_CIRCLE, &s->circle_p);
    if (key(GLFW_KEY_R)) press(s, PAD_SQUARE, &s->square_p);
    if (key(GLFW_KEY_E)) press(s, PAD_TRIANGLE, &s->triangle_p);
    if (key(GLFW_KEY_1)) press(s, PAD_L1, &s->l1_p);
    if (key(GLFW_KEY_2)) press(s, PAD_L2, &s->l2_p);
    if (key(GLFW_KEY_3)) press(s, PAD_R1, &s->r1_p);
    if (key(GLFW_KEY_4)) press(s, PAD_R2, &s->r2_p);
    if (key(GLFW_KEY_ENTER)) press(s, PAD_START, nullptr);
    if (key(GLFW_KEY_TAB)) press(s, PAD_SELECT, nullptr);
    if (key(GLFW_KEY_F)) press(s, PAD_L3, nullptr);
    if (key(GLFW_KEY_G)) press(s, PAD_R3, nullptr);
    if (key(GLFW_KEY_UP)) press(s, PAD_UP, &s->up_p);
    if (key(GLFW_KEY_DOWN)) press(s, PAD_DOWN, &s->down_p);
    if (key(GLFW_KEY_LEFT)) press(s, PAD_LEFT, &s->left_p);
    if (key(GLFW_KEY_RIGHT)) press(s, PAD_RIGHT, &s->right_p);
    if (key(GLFW_KEY_A)) s->ljoy_h = 0;
    if (key(GLFW_KEY_D)) s->ljoy_h = 255;
    if (key(GLFW_KEY_W)) s->ljoy_v = 0;
    if (key(GLFW_KEY_S)) s->ljoy_v = 255;
    if (key(GLFW_KEY_J)) s->rjoy_h = 0;
    if (key(GLFW_KEY_L)) s->rjoy_h = 255;
    if (key(GLFW_KEY_I)) s->rjoy_v = 0;
    if (key(GLFW_KEY_K)) s->rjoy_v = 255;
  }
  s->ok = 0;
  s->mode = 0x79;  // DualShock 2, analog + pressure
  return 1;
}

}  // extern "C"
