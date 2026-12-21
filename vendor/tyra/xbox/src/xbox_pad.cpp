/*
# TyraX Xbox target - libpad, answered from the Xbox controllers through
# nxdk's SDL2 (docs/xbox-target.md).
# Licensed under Apache License 2.0
#
# The engine's own Pad class runs unchanged, as on PC: it sees a DualShock in
# pressure mode on each port. Controller 1 is port 0, controller 2 port 1.
# A = Cross, B = Circle, X = Square, Y = Triangle, White/Black (SDL's
# shoulder buttons) = L1/R1, triggers = L2/R2, Back = Select, Start = Start,
# stick clicks = L3/R3. The triggers' travel is passed on as L2/R2 pressure.
*/

#include <SDL.h>

#include <atomic>
#include <cstdio>
#include <thread>
#include <cstring>
#include <tamtypes.h>
#include <libpad.h>

namespace {

SDL_GameController* pads[2] = {nullptr, nullptr};
bool sdlStarted = false;

}  // namespace

// Called from initWindow. nxdk's SDL_Init(SDL_INIT_GAMECONTROLLER) brings up
// the USB host, and in xemu it now and then never returns; on its own
// thread it cannot hold the game up. Until it is done the ports read as
// unplugged.
std::atomic<bool> sdlReady{false};

void tyraXboxStartPads() {
  if (sdlStarted) return;
  sdlStarted = true;
  std::thread([] {
    SDL_Init(SDL_INIT_GAMECONTROLLER);
    sdlReady = true;
    printf("TyraX Xbox: controllers ready\n");
  }).detach();
}

namespace {

void poll() {
  if (!sdlStarted) tyraXboxStartPads();
  if (!sdlReady) return;
  SDL_GameControllerUpdate();
  for (int port = 0; port < 2; port++) {
    if (pads[port] && !SDL_GameControllerGetAttached(pads[port])) {
      SDL_GameControllerClose(pads[port]);
      pads[port] = nullptr;
    }
  }
  // Hand out newly plugged controllers to the free ports in order.
  const int count = SDL_NumJoysticks();
  for (int i = 0; i < count; i++) {
    if (!SDL_IsGameController(i)) continue;
    SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
    bool taken = false;
    for (auto* p : pads)
      if (p && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(p)) == id)
        taken = true;
    if (taken) continue;
    for (auto*& p : pads)
      if (!p) {
        p = SDL_GameControllerOpen(i);
        break;
      }
  }
}

unsigned char axisToByte(Sint16 v) {
  // PS2 sticks: 0 = full left / up, 127 centred, 255 = full right / down;
  // a resting stick reports exactly 127 so Pad::isCentered stays true.
  if (v > -3900 && v < 3900) return 127;
  return static_cast<unsigned char>((static_cast<int>(v) + 32768) * 255 / 65535);
}

void press(padButtonStatus* s, unsigned short bit, unsigned char* pressure,
           unsigned char amount = 255) {
  s->btns &= static_cast<unsigned short>(~bit);  // active low
  if (pressure) *pressure = amount;
}

}  // namespace

extern "C" {

int padInit(int) { return 1; }
int padPortOpen(int, int, void*) { return 1; }

int padGetState(int port, int) {
  poll();
  return port < 2 && pads[port] ? PAD_STATE_STABLE : PAD_STATE_DISCONN;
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
  s->ok = 0;
  s->mode = 0x79;  // DualShock 2, analog + pressure
  if (port == 0) poll();
  SDL_GameController* g = port < 2 ? pads[port] : nullptr;
  if (!g) return 1;

  auto b = [g](SDL_GameControllerButton btn) {
    return SDL_GameControllerGetButton(g, btn) != 0;
  };
  if (b(SDL_CONTROLLER_BUTTON_A)) press(s, PAD_CROSS, &s->cross_p);
  if (b(SDL_CONTROLLER_BUTTON_B)) press(s, PAD_CIRCLE, &s->circle_p);
  if (b(SDL_CONTROLLER_BUTTON_X)) press(s, PAD_SQUARE, &s->square_p);
  if (b(SDL_CONTROLLER_BUTTON_Y)) press(s, PAD_TRIANGLE, &s->triangle_p);
  if (b(SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) press(s, PAD_L1, &s->l1_p);
  if (b(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) press(s, PAD_R1, &s->r1_p);
  const Sint16 lt = SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
  const Sint16 rt = SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
  if (lt > 2000) press(s, PAD_L2, &s->l2_p, static_cast<unsigned char>(lt >> 7));
  if (rt > 2000) press(s, PAD_R2, &s->r2_p, static_cast<unsigned char>(rt >> 7));
  if (b(SDL_CONTROLLER_BUTTON_BACK)) press(s, PAD_SELECT, nullptr);
  if (b(SDL_CONTROLLER_BUTTON_START)) press(s, PAD_START, nullptr);
  if (b(SDL_CONTROLLER_BUTTON_LEFTSTICK)) press(s, PAD_L3, nullptr);
  if (b(SDL_CONTROLLER_BUTTON_RIGHTSTICK)) press(s, PAD_R3, nullptr);
  if (b(SDL_CONTROLLER_BUTTON_DPAD_UP)) press(s, PAD_UP, &s->up_p);
  if (b(SDL_CONTROLLER_BUTTON_DPAD_DOWN)) press(s, PAD_DOWN, &s->down_p);
  if (b(SDL_CONTROLLER_BUTTON_DPAD_LEFT)) press(s, PAD_LEFT, &s->left_p);
  if (b(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) press(s, PAD_RIGHT, &s->right_p);
  s->ljoy_h = axisToByte(SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_LEFTX));
  s->ljoy_v = axisToByte(SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_LEFTY));
  s->rjoy_h = axisToByte(SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_RIGHTX));
  s->rjoy_v = axisToByte(SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_RIGHTY));
  return 1;
}

}  // extern "C"
