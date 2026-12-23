# TyraX Xbox 360 target (docs/xbox360-target.md) - builds the in-tree Tyra
# engine for the Xbox 360 with xsdk, an open-source homebrew kit (never
# Microsoft's SDK). An experiment: see the guide's "Status" table.
#
#   cmake -S vendor/tyra/xbox360 -B build-xbox360 \
#         -DCMAKE_TOOLCHAIN_FILE=<xsdk>/cmake/xsdk.cmake \
#         -DTYRA_PS2SDK_SRC=... -DTYRA_X360_PNG=... -DTYRA_X360_ZLIB=...
#   cmake --build build-xbox360 -j
cmake_minimum_required(VERSION 3.19)
project(tyra_xbox360 C CXX)

if(NOT XSDK)
  message(FATAL_ERROR "Configure with -DCMAKE_TOOLCHAIN_FILE=<xsdk>/cmake/xsdk.cmake")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  add_compile_options(-O2)
endif()
add_compile_options(-ffunction-sections -fdata-sections)
# This processor has a square root of its own; the kit builds for one without.
add_compile_options(-mpowerpc-gpopt -fno-math-errno)

set(TYRA_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(TYRAX_DIR ${TYRA_DIR}/../..)

# The name the console shows, and the number it files saved games under: one of
# its own for every game (tools/xbox360/build.sh).
set(TYRA_X360_NAME "Omni" CACHE STRING "")
set(TYRA_X360_TITLE_ID 0x4F4D0001 CACHE STRING "")

# --- a program to a .xex with the game's files beside it:
# x360_program(<target> <files dir or "">) lays it out as <target>-360/ ---
function(x360_program target files)
  target_link_options(${target} PRIVATE -Wl,--gc-sections)
  set(_dir ${CMAKE_BINARY_DIR}/${target}-360)
  xsdk_add_xex(${target} NAME "${TYRA_X360_NAME}" TITLE_ID ${TYRA_X360_TITLE_ID})
  set(_copy)
  if(files)
    set(_copy COMMAND ${CMAKE_COMMAND} -E copy_directory ${files} ${_dir})
  endif()
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${_dir}
    ${_copy}
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_BINARY_DIR}/${target}.xex ${_dir}/default.xex
    COMMENT "Xbox 360 program: ${target}-360/default.xex")
endfunction()

# --- samples/basics: start-up order, threads, exceptions, files, the stack
# and the controller, without the engine. Run it first when a game does not
# start ---
add_executable(omni-360-basics samples/basics/main.cpp)
x360_program(omni-360-basics ${CMAKE_CURRENT_SOURCE_DIR}/samples/basics/files)

# --- shaders: GLSL through glslang and xost, the kit's own compiler, into one
# header. The bag's program is one text with a line in front for each kind ---
set(SHADER_DIR ${CMAKE_CURRENT_BINARY_DIR}/shaders)
file(MAKE_DIRECTORY ${SHADER_DIR})
set(SHADERS)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS shaders/x360_bag.glsl)
file(READ shaders/x360_bag.glsl _bag)
foreach(_kind color:COLOR lights:LIGHTS lit:LIT env:ENV)
  string(REPLACE ":" ";" _kind ${_kind})
  list(GET _kind 0 _name)
  list(GET _kind 1 _define)
  file(CONFIGURE OUTPUT ${SHADER_DIR}/x360_bag_${_name}.vert
       CONTENT "#version 450\n#define ${_define}\n${_bag}" @ONLY)
  list(APPEND SHADERS ${SHADER_DIR}/x360_bag_${_name}.vert)
endforeach()
foreach(_s x360_sprite.vert x360_sprite.frag x360_plain.frag x360_textured.frag)
  list(APPEND SHADERS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${_s})
endforeach()

add_library(x360_gpu STATIC src/x360_gpu.cpp src/x360_sound.cpp
            src/x360_save.cpp)
target_include_directories(x360_gpu PUBLIC src)
xsdk_add_shaders(x360_gpu ${SHADERS})
file(WRITE ${SHADER_DIR}/include/x360_shaders.h "#include \"x360_gpu_shaders.h\"\n")
target_include_directories(x360_gpu PRIVATE ${SHADER_DIR}/include)

# --- the modern look's shaders: the PS3's, turned into the 360's language
# (docs/xbox360-target.md, "The Modern look"), and a few of its own ---
set(PS3_SHADERS ${TYRA_DIR}/ps3/shaders)
set(FROM_CG ${TYRAX_DIR}/tools/xbox360/shaders_from_cg.py)
file(GLOB CG_FILES CONFIGURE_DEPENDS ${PS3_SHADERS}/ps3_m_*.vcg ${PS3_SHADERS}/ps3_m_*.fcg
     ${CMAKE_CURRENT_SOURCE_DIR}/shaders/x360_m_*.vcg)
file(GLOB CG_SHARED CONFIGURE_DEPENDS ${PS3_SHADERS}/*.cgh)
set(HLSL)
set(_list "")
foreach(_s ${CG_FILES})
  get_filename_component(_n ${_s} NAME_WE)
  if(_s MATCHES "vcg$")
    list(APPEND HLSL ${SHADER_DIR}/${_n}_vs.hlsl)
    string(APPEND _list "VERTEX(${_n})\n")
  else()
    list(APPEND HLSL ${SHADER_DIR}/${_n}_ps.hlsl)
    string(APPEND _list "PIXEL(${_n})\n")
  endif()
endforeach()
add_custom_command(OUTPUT ${HLSL}
  COMMAND python3 ${FROM_CG} --output ${SHADER_DIR} ${CG_FILES}
  DEPENDS ${CG_FILES} ${CG_SHARED} ${FROM_CG})
file(CONFIGURE OUTPUT ${SHADER_DIR}/include/x360_modern_list.h CONTENT "${_list}")
add_library(x360_modern STATIC src/x360_modern_programs.cpp)
xsdk_add_shaders(x360_modern ${HLSL})
target_include_directories(x360_modern PRIVATE ${SHADER_DIR}/include)

# --- the engine: needs ps2sdk's headers (types only, as on PC) and libpng +
# zlib sources ---
set(TYRA_PS2SDK_SRC "" CACHE PATH "ps2sdk source checkout (headers only)")
set(TYRA_X360_PNG "" CACHE PATH "libpng source checkout")
set(TYRA_X360_ZLIB "" CACHE PATH "zlib source checkout")
if(TYRA_PS2SDK_SRC AND TYRA_X360_PNG AND TYRA_X360_ZLIB)
  include(engine.cmake)
else()
  message(STATUS "Xbox 360: TYRA_PS2SDK_SRC, TYRA_X360_PNG or TYRA_X360_ZLIB "
                 "not set: the basics only, no engine")
endif()
