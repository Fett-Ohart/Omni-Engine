/*
# TyraX PC target - what the PC layer's own files share (docs/pc-target.md).
# Licensed under Apache License 2.0
*/

#pragma once

#include <string>

struct GLFWwindow;

namespace Tyra {
class RendererCore;
namespace Platform {
namespace Pc {

/** The game window, or nullptr before RendererCore::init opened it. */
GLFWwindow* window();

/** What the game's plugins add to each picture (pc/plugins,
 * docs/plugins-for-games.md); nothing without plugins. `scene`: 3D of their
 * own, once the game has drawn its scene and before its 2D. `draw`: over the
 * finished picture. `typing`: a plugin reads the keyboard, so its keys are not
 * the pad's and Escape does not quit. */
struct Overlay {
  void (*scene)(RendererCore* core) = nullptr;
  void (*draw)(RendererCore* core) = nullptr;
  bool typing = false;
  bool begun = false;  // the platform's own: this picture has 3D, scene is due

  void drawScene(RendererCore* core) {
    if (!begun) return;
    begun = false;  // first: what scene draws comes by here again
    if (scene) scene(core);
    begun = false, done = true;
  }
  void drew() { begun = !done; }  // a 3D draw of the game's own picture
  void next() { begun = done = false; }

 private:
  bool done = false;
};
inline Overlay& overlay() {
  static Overlay o;
  return o;
}

/** Vulkan build: Escape no longer ends the program by itself, for a game that
 * has menus to close and a save to write first. */
void keepEscape();

/** How hard the first (0) or second (1) controller shakes now, 0..1, its heavy
 * and its light motor. Say it every picture: left alone, it stops within a
 * quarter of a second, also when the game is stuck. Linux only. */
void shake(float heavy, float light, int pad = 0);

/** Whether the keyboard also counts as controller 1 (it does unless told
 * otherwise): not for a game that reads its keys itself. */
void padKeys(bool on);

/** Vulkan build: how pictures meet the screen. A game made for 60 a second
 * leaves all this alone; one that measures its own time may ask for more. */
enum class Screen {
  Steady,    // wait for the screen, the default
  Adaptive,  // for a screen with adaptive sync (FreeSync, G-Sync): stay a little
             // under its highest rate, where it follows the game
  Late,      // like Steady, but a late picture is shown at once and may tear
  Free       // never wait; the newest picture is shown
};
/** Pictures a second at most; 0 = as many as the screen shows. */
void frameRate(float most, Screen how = Screen::Steady);
/** What that comes to on the screen the window is on. */
float frameRate();
/** Milliseconds of the last picture spent waiting: for the screen, for the
 * graphics card, or to keep the rate. The rest was the processor's work. */
float waited();

/** Vulkan build, TYRA_PC_HIDDEN=1: the program draws for another one (the
 * editor's modern view) and its window never shows. hiddenSize sets the size
 * of the next frames; grabFrame copies the last finished frame, RGBA8, top row
 * first, once endFrame returned. */
void hiddenSize(int width, int height);
void grabFrame(unsigned char* rgba);

/** Vulkan build: says in the log what is being done, with the time since the
 * start. When no picture has come for TYRA_PC_PATIENCE seconds (60; 0 = wait
 * for ever), the program names the last thing it was doing and stops, instead
 * of leaving a frozen screen. */
void doing(const char* what);

/** Vulkan build: megabytes of graphics memory in use and allowed, -1 when the
 * driver won't tell. */
void graphicsMemory(float* used, float* most);

/** Vulkan build: the graphics card the window draws with, once there is a
 * window. For a first guess at settings, or a report of a problem. */
struct Card {
  enum class Kind { Own, BuiltIn, None, Other } kind = Kind::Other;  // None: the processor draws
  std::string name, driver;
  float gigabytes = 0;  // of the memory it counts as its own
};
const Card& card();

/** Soak runs (pc_soak.cpp, docs/soak-runs.md): called once per presented
 * frame from endFrame - the watchdog's tick and the per-minute summary. */
void soakFrame();

/** Soak runs: bracket glfwInit .. the GL context, so the PS2-equivalent
 * memory figure leaves GLFW's and the driver's own allocations out. */
void soakMarkGlBegin();
void soakMarkGlEnd();

}  // namespace Pc
}  // namespace Platform
}  // namespace Tyra
