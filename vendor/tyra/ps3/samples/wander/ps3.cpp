/*
 * What the PC's wander sample asks of a PC, on PS3: the clock, a window's size,
 * and nothing for keys and mouse (the controller is the engine's).
 */
#include <GLFW/glfw3.h>
#include <sys/systime.h>

#include <cstdio>
#include <cstdlib>

#include "../../../pc/samples/common/boot_animation.hpp"
#include "pc_internal.hpp"
#include "ps3_gpu.hpp"

double glfwGetTime() {
  static const u64 start = sysGetSystemTime();
  return static_cast<double>(sysGetSystemTime() - start) / 1e6;
}
int glfwGetKey(GLFWwindow*, int) { return 0; }
void glfwSetInputMode(GLFWwindow*, int, int) {}
void glfwGetCursorPos(GLFWwindow*, double* x, double* y) { *x = *y = 0; }
void glfwGetFramebufferSize(GLFWwindow*, int* w, int* h) { *w = TyraPs3::screenWidth(), *h = TyraPs3::screenHeight(); }
void glfwSetWindowTitle(GLFWwindow*, const char*) {}
void glfwSetWindowShouldClose(GLFWwindow*, int yes) {
  if (!yes) return;
  std::fflush(nullptr);
  std::_Exit(0);
}

void BootAnimation::play(Tyra::Engine*) {}
