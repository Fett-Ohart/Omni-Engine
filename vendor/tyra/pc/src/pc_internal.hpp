/*
# TyraX PC target - what the PC layer's own files share (docs/pc-target.md).
# Licensed under Apache License 2.0
*/

#pragma once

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
