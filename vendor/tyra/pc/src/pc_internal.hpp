/*
# TyraX PC target - what the PC layer's own files share (docs/pc-target.md).
# Licensed under Apache License 2.0
*/

#pragma once

struct GLFWwindow;

namespace Tyra {
namespace Platform {
namespace Pc {

/** The game window, or nullptr before RendererCore::init opened it. */
GLFWwindow* window();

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
