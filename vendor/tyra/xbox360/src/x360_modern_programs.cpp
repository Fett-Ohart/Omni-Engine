/*
# TyraX Xbox 360 target - the modern look's programs: the PS3's, turned into the
# 360's HLSL by tools/xbox360/shaders_from_cg.py and compiled by the kit. Each
# goes by the name ps3_modern.cpp knows it under.
# Licensed under Apache License 2.0
*/

#include "x360_modern_programs.hpp"

#include <cstddef>

#include "x360_modern_shaders.h"

template <const XsdkBuiltShader& built>
static void tellLiterals(void (*tell)(uint32_t at, const float* four)) {
  for (uint32_t k = 0; k < built.literal_count; k++) tell(built.literals[k].reg, built.literals[k].values);
}

#define PROGRAM(name, built)                                 \
  extern "C" const TyraX360::ModernProgram name = {          \
      built##_container, sizeof(built##_container), tellLiterals<built>};
#define VERTEX(name) PROGRAM(name##_vpo, name##_vs_hlsl)
#define PIXEL(name) PROGRAM(name##_fpo, name##_ps_hlsl)
#include "x360_modern_list.h"
