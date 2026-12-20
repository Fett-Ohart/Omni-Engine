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

}  // namespace Pc
}  // namespace Platform
}  // namespace Tyra
