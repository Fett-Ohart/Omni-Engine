/*
# TyraX Xbox 360 target - the modern look's programs: the PS3's, turned into the
# 360's HLSL by tools/xbox360/shaders_from_cg.py and compiled by the kit. Each
# goes by the name ps3_modern.cpp knows it under.
# Licensed under Apache License 2.0
*/

#include "x360_modern_programs.hpp"

#include <cstddef>

#include "x360_modern_shaders.h"

#define PROGRAM(name, built)                                              \
  extern "C" const TyraX360::ModernProgram name = {                       \
      built##_container, sizeof(built##_container),                       \
      [] { xsdk_built_shader_set_literals(&built); }};
#define VERTEX(name) PROGRAM(name##_vpo, name##_vs_hlsl)
#define PIXEL(name) PROGRAM(name##_fpo, name##_ps_hlsl)
#include "x360_modern_list.h"
