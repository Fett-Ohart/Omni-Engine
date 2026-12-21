/*
# TyraX Xbox target - libpad, answered from the Xbox controllers through
# nxdk's XID driver (docs/xbox-target.md).
# Licensed under Apache License 2.0
#
# The engine's own Pad class runs unchanged, as on PC: it sees a DualShock 2
# in pressure mode on each port. Controller 1 is port 0, controller 2 port 1
# (in the order they are plugged in). A = Cross, B = Circle, X = Square,
# Y = Triangle, White / Black = L1 / R1, triggers = L2 / R2, Back = Select,
# Start = Start, stick clicks = L3 / R3.
#
# Read straight from the controller's own report, not through SDL: the Xbox
# face buttons, Black, White and the triggers are analog (0-255), like the
# DualShock 2's pressure buttons, and SDL turns them into on / off. Their
# travel goes into the matching *_p pressure byte, so pressure features
# (grip, push, door hold) work on Xbox as on PS2. The two rumble motors answer
# padSetActDirect like the DualShock's.
*/

#include <windows.h>
#include <usbh_lib.h>
#include <xid_driver.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <thread>
#include <tamtypes.h>
#include <libpad.h>

namespace {

// One controller's last report, written by the USB callback.
struct Port {
  xid_dev_t* dev = nullptr;
  volatile bool fresh = false;
  unsigned char report[32] = {};
};
Port ports[2];
std::atomic<bool> usbReady{false};
bool usbStarted = false;

int portOf(xid_dev_t* dev) {
  for (int i = 0; i < 2; i++)
    if (ports[i].dev == dev) return i;
  return -1;
}

void readDone(UTR_T* utr) {
  auto* dev = static_cast<xid_dev_t*>(utr->context);
  if (utr->status < 0 || !dev) return;
  const int p = portOf(dev);
  if (p < 0) return;  // unplugged: stop re-queueing
  const uint32_t n = utr->xfer_len < sizeof(ports[p].report)
                         ? utr->xfer_len
                         : sizeof(ports[p].report);
  std::memcpy(ports[p].report, utr->buff, n);
  ports[p].fresh = true;
  utr->xfer_len = 0;
  utr->bIsTransferDone = 0;
  usbh_int_xfer(utr);
}

void connected(xid_dev_t* dev, int) {
  if (usbh_xid_get_type(dev) >> 8 != XID_TYPE_GAMECONTROLLER) return;
  for (auto& p : ports)
    if (!p.dev) {
      p.dev = dev;
      std::memset(p.report, 0, sizeof(p.report));
      usbh_xid_read(dev, 0, reinterpret_cast<void*>(readDone));
      printf("TyraX Xbox: controller %d plugged in\n",
             static_cast<int>(&p - ports) + 1);
      return;
    }
}

void disconnected(xid_dev_t* dev, int) {
  const int p = portOf(dev);
  if (p >= 0) {
    ports[p].dev = nullptr;
    printf("TyraX Xbox: controller %d unplugged\n", p + 1);
  }
}

}  // namespace

// Called from initWindow. Bringing up the USB host and letting the hubs
// enumerate takes about half a second; on its own thread it cannot hold the
// game up. Until it is done the ports read as unplugged.
void tyraXboxStartPads() {
  if (usbStarted) return;
  usbStarted = true;
  std::thread([] {
    usbh_core_init();
    usbh_xid_init();
    usbh_install_xid_conn_callback(connected, disconnected);
    for (int i = 0; i < 500; i++) {  // ~200 ms a device to enumerate
      usbh_pooling_hubs();
      Sleep(1);
    }
    usbReady = true;
    printf("TyraX Xbox: controllers ready\n");
  }).detach();
}

namespace {

void poll() {
  if (!usbStarted) tyraXboxStartPads();
  if (usbReady) usbh_pooling_hubs();  // plug / unplug
}

unsigned char stick(int16_t v, bool invert) {
  // PS2 sticks: 0 = full left / up, 127 centred, 255 = full right / down;
  // a resting stick reports exactly 127 so Pad::isCentered stays true.
  if (v > -3900 && v < 3900) return 127;
  int x = (static_cast<int>(v) + 32768) * 255 / 65535;
  if (invert) x = 255 - x;  // XID: up is positive
  return static_cast<unsigned char>(x);
}

// An analog button counts as pressed past a small dead zone, like SDL did.
constexpr unsigned char kPressed = 30;

void analog(padButtonStatus* s, unsigned short bit, unsigned char* pressure,
            unsigned char value) {
  if (value <= kPressed) return;
  s->btns &= static_cast<unsigned short>(~bit);  // active low
  *pressure = value;
}

void digital(padButtonStatus* s, unsigned short bit, unsigned char* pressure) {
  s->btns &= static_cast<unsigned short>(~bit);
  if (pressure) *pressure = 255;
}

}  // namespace

extern "C" {

int padInit(int) { return 1; }
int padPortOpen(int, int, void*) { return 1; }

int padGetState(int port, int) {
  poll();
  return port >= 0 && port < 2 && ports[port].dev ? PAD_STATE_STABLE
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
// Two motors, as on the DualShock 2: actuator 0 small (on / off), 1 big.
unsigned char padInfoAct(int, int, int actuator, int) {
  return actuator == -1 ? 2 : 1;
}
int padSetActAlign(int, int, const char[6]) { return 1; }

int padSetActDirect(int port, int, const char act[6]) {
  if (port < 0 || port >= 2 || !ports[port].dev) return 1;
  static unsigned short last[2][2] = {{0, 0}, {0, 0}};
  // The Xbox's left motor is the heavy, low one; the right the light one.
  const unsigned short big =
      static_cast<unsigned short>(static_cast<unsigned char>(act[1]) * 257);
  const unsigned short small = act[0] ? 0xFFFF : 0;
  if (last[port][0] != big || last[port][1] != small) {
    usbh_xid_rumble(ports[port].dev, big, small);
    last[port][0] = big;
    last[port][1] = small;
  }
  return 1;
}

unsigned char padRead(int port, int, struct padButtonStatus* s) {
  std::memset(s, 0, sizeof(*s));
  s->btns = 0xffff;
  s->ljoy_h = s->ljoy_v = s->rjoy_h = s->rjoy_v = 127;
  s->ok = 0;
  s->mode = 0x79;  // DualShock 2, analog + pressure
  if (port == 0) poll();
  if (port < 0 || port >= 2 || !ports[port].dev) return 1;

  xid_gamepad_in in;
  std::memcpy(&in, ports[port].report, sizeof(in));
  const unsigned d = in.dButtons;
  if (d & (1U << 0)) digital(s, PAD_UP, &s->up_p);
  if (d & (1U << 1)) digital(s, PAD_DOWN, &s->down_p);
  if (d & (1U << 2)) digital(s, PAD_LEFT, &s->left_p);
  if (d & (1U << 3)) digital(s, PAD_RIGHT, &s->right_p);
  if (d & (1U << 4)) digital(s, PAD_START, nullptr);
  if (d & (1U << 5)) digital(s, PAD_SELECT, nullptr);
  if (d & (1U << 6)) digital(s, PAD_L3, nullptr);
  if (d & (1U << 7)) digital(s, PAD_R3, nullptr);
  analog(s, PAD_CROSS, &s->cross_p, in.a);
  analog(s, PAD_CIRCLE, &s->circle_p, in.b);
  analog(s, PAD_SQUARE, &s->square_p, in.x);
  analog(s, PAD_TRIANGLE, &s->triangle_p, in.y);
  analog(s, PAD_L1, &s->l1_p, in.white);
  analog(s, PAD_R1, &s->r1_p, in.black);
  analog(s, PAD_L2, &s->l2_p, in.l);
  analog(s, PAD_R2, &s->r2_p, in.r);
  s->ljoy_h = stick(in.leftStickX, false);
  s->ljoy_v = stick(in.leftStickY, true);
  s->rjoy_h = stick(in.rightStickX, false);
  s->rjoy_v = stick(in.rightStickY, true);
  return 1;
}

}  // extern "C"
