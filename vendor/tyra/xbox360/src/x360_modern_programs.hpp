/*
# TyraX Xbox 360 target - a program of the modern look, as x360_modern_chip.cpp
# takes it (src/x360_modern_programs.cpp).
# Licensed under Apache License 2.0
*/

#pragma once

#include <stdint.h>

namespace TyraX360 {
struct ModernProgram {
  const uint32_t* container;  // for xsdk_shader_load()
  uint32_t bytes;
  void (*literals)();  // sets the numbers written in the program's text
};
}  // namespace TyraX360
