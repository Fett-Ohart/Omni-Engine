# TyraX Xbox target (docs/xbox-target.md) - builds the in-tree Tyra engine for
# the original Xbox with nxdk (the open-source Xbox toolchain; never
# Microsoft's XDK). A proof of concept: the frame loop, the static pipeline
# and 2D sprites, drawn through pbGL (OpenGL 1.x on the NV2A, over nxdk's
# pbkit). See the guide's "Status" table for what is and is not there.
#
#   tools/xbox/setup.sh                      # once: nxdk, pbGL, ps2sdk headers
#   export NXDK_DIR=<that nxdk> PATH=$NXDK_DIR/bin:$PATH
#   cmake -S vendor/tyra/xbox -B build-xbox \
#         -DCMAKE_TOOLCHAIN_FILE=$NXDK_DIR/share/toolchain-nxdk.cmake \
#         -DTYRA_PS2SDK_SRC=<ps2sdk checkout> -DTYRA_PBGL=<pbgl checkout>
#   cmake --build build-xbox -j
#
# The Xbox build shares the PC target's hardware stand-ins (vendor/tyra/pc:
# threads, memory card, hardware shadow, ps2sdk stubs, audsrv) and its seam
# (platform/pc.hpp: TYRA_PC is defined here too). Only the parts that touch
# the GPU, the pads and the console itself live in this folder.
cmake_minimum_required(VERSION 3.16)
project(tyra_xbox C CXX)

if(NOT NXDK)
  message(FATAL_ERROR "Configure with -DCMAKE_TOOLCHAIN_FILE=$NXDK_DIR/share/toolchain-nxdk.cmake")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  add_compile_options(-O2)
endif()

set(TYRA_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(TYRAX_DIR ${TYRA_DIR}/../..)
set(ENGINE_DIR ${TYRA_DIR}/engine)
set(PC_DIR ${TYRA_DIR}/pc)
set(NXDK_DIR $ENV{NXDK_DIR})

# --- ps2sdk headers (types only, as on PC) ---
set(TYRA_PS2SDK "$ENV{PS2SDK}" CACHE PATH "Installed ps2sdk (headers only)")
set(TYRA_PS2SDK_SRC "" CACHE PATH "ps2sdk source checkout (headers only)")
set(PS2SDK_INCLUDE_DIRS "")
if(TYRA_PS2SDK_SRC)
  file(GLOB_RECURSE _ps2sdk_headers
       ${TYRA_PS2SDK_SRC}/ee/*/include/*.h
       ${TYRA_PS2SDK_SRC}/ee/rpc/*/include/*.h
       ${TYRA_PS2SDK_SRC}/common/include/*.h)
  foreach(_h ${_ps2sdk_headers})
    get_filename_component(_d ${_h} DIRECTORY)
    list(APPEND PS2SDK_INCLUDE_DIRS ${_d})
  endforeach()
  list(REMOVE_DUPLICATES PS2SDK_INCLUDE_DIRS)
  list(FILTER PS2SDK_INCLUDE_DIRS EXCLUDE REGEX "/(src|tcpip|elf-loader2|libpthreadglue|netman)/")
elseif(TYRA_PS2SDK)
  set(PS2SDK_INCLUDE_DIRS ${TYRA_PS2SDK}/ee/include ${TYRA_PS2SDK}/common/include)
else()
  message(FATAL_ERROR "Set TYRA_PS2SDK (installed ps2sdk) or TYRA_PS2SDK_SRC.")
endif()

# --- pbGL: OpenGL 1.x over pbkit (MIT, fgsfdsfgs/pbgl) ---
set(TYRA_PBGL "" CACHE PATH "pbGL checkout (tools/xbox/setup.sh)")
if(NOT TYRA_PBGL OR NOT EXISTS ${TYRA_PBGL}/src/pbgl.c)
  message(FATAL_ERROR "Set TYRA_PBGL to a pbGL checkout (tools/xbox/setup.sh fetches one).")
endif()
file(GLOB PBGL_SOURCES ${TYRA_PBGL}/src/*.c)
add_library(pbgl STATIC ${PBGL_SOURCES})
target_include_directories(pbgl PUBLIC ${TYRA_PBGL}/include)
target_compile_definitions(pbgl PRIVATE XBOX PBGL_VERSION=0.1 PBGL_GL_VERSION=1.2)
target_compile_options(pbgl PRIVATE -w)

# --- the engine, as on PC: every engine source except the files the PC
# target replaces wholesale ---
file(GLOB_RECURSE ENGINE_SOURCES ${ENGINE_DIR}/src/*.cpp)
list(FILTER ENGINE_SOURCES EXCLUDE REGEX "/src/file/disc_map\\.cpp$")
list(FILTER ENGINE_SOURCES EXCLUDE REGEX "/src/renderer/rt/vu0_raytracer\\.cpp$")
# The PC layer minus its window/GL and GLFW pad files: those are this folder's.
# pc_soak.cpp (soak runs: POSIX signals, pipes) is PC-only as well, and so is
# the Vulkan side (*_vk.cpp) and the Modern games' mixer (pc_modern_sound.cpp).
file(GLOB PC_SOURCES ${PC_DIR}/src/*.cpp)
list(FILTER PC_SOURCES EXCLUDE REGEX "/pc_(platform|pad|rumble|soak|modern_.*|.*_vk)\\.cpp$")
file(GLOB XBOX_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)

# The NV2A vertex programs for lit and skinned bags (docs/xbox-target.md,
# "Vertex program"): NV_vertex_program 1.0 assembly, turned into microcode by nxdk's
# own vp20compiler (built by setup.sh with the libraries).
set(XBOX_VP20 ${NXDK_DIR}/tools/vp20compiler/vp20compiler)
if(NOT EXISTS ${XBOX_VP20})
  message(FATAL_ERROR "nxdk's vp20compiler is missing: re-run tools/xbox/setup.sh")
endif()
set(XBOX_SHADER_DIR ${CMAKE_CURRENT_BINARY_DIR}/xbox_shaders)
file(MAKE_DIRECTORY ${XBOX_SHADER_DIR})
set(XBOX_SHADER_INLS)
foreach(shader xbox_lit xbox_skin)
  add_custom_command(
    OUTPUT ${XBOX_SHADER_DIR}/${shader}.inl
    COMMAND ${XBOX_VP20} ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}.vp > ${XBOX_SHADER_DIR}/${shader}.inl
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}.vp
    COMMENT "vp20compiler ${shader}.vp")
  list(APPEND XBOX_SHADER_INLS ${XBOX_SHADER_DIR}/${shader}.inl)
endforeach()
add_library(tyra_xbox STATIC ${ENGINE_SOURCES} ${PC_SOURCES} ${XBOX_SOURCES})
target_sources(tyra_xbox PRIVATE ${XBOX_SHADER_INLS})
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/src/xbox_platform.cpp
  PROPERTIES OBJECT_DEPENDS "${XBOX_SHADER_INLS}")
target_include_directories(tyra_xbox PRIVATE ${XBOX_SHADER_DIR})
# Light and skin on the CPU as before the vertex programs (for comparing).
option(TYRA_XBOX_CPU_LIGHTING "Lighting and skinning on the CPU, not the NV2A" OFF)
if(TYRA_XBOX_CPU_LIGHTING)
  target_compile_definitions(tyra_xbox PRIVATE TYRA_XBOX_CPU_LIGHTING=1)
endif()
# Video modes follow the dashboard (docs/xbox-target.md, "Video modes").
option(TYRA_XBOX_NO_720P "Stay at 640x480 even where the dashboard allows 720p" OFF)
if(TYRA_XBOX_NO_720P)
  target_compile_definitions(tyra_xbox PRIVATE TYRA_XBOX_NO_720P=1)
endif()
set(TYRA_XBOX_TEST_VIDEO_FLAGS "" CACHE STRING
  "Testing only: dashboard video flags to pretend (e.g. 0x10000 widescreen)")
if(TYRA_XBOX_TEST_VIDEO_FLAGS)
  target_compile_definitions(tyra_xbox PRIVATE
    TYRA_XBOX_TEST_VIDEO_FLAGS=${TYRA_XBOX_TEST_VIDEO_FLAGS})
endif()
# Anti-aliasing: samples a pixel (docs/xbox-target.md, "Anti-aliasing").
set(TYRA_XBOX_AA "4" CACHE STRING "Anti-aliasing at 480: 0 (off), 2 or 4 samples")
target_compile_definitions(tyra_xbox PRIVATE TYRA_XBOX_AA=${TYRA_XBOX_AA})
# Spot light (torch) shadow map (docs/xbox-target.md, "Spot light shadow map").
option(TYRA_XBOX_TORCH_SHADOW "Shadow map for the spot light (torch)" ON)
if(NOT TYRA_XBOX_TORCH_SHADOW)
  target_compile_definitions(tyra_xbox PRIVATE TYRA_XBOX_TORCH_SHADOW=0)
endif()
option(TYRA_XBOX_TORCH_DEBUG "Show the torch map's comparison, map made 3 m aside" OFF)
if(TYRA_XBOX_TORCH_DEBUG)
  target_compile_definitions(tyra_xbox PRIVATE TYRA_XBOX_TORCH_DEBUG=1)
endif()
# 3D textures as uncompressed RGBA, as before DXT (for comparing).
option(TYRA_XBOX_RGBA_TEXTURES "Uncompressed 3D textures, no mipmaps" OFF)
if(TYRA_XBOX_RGBA_TEXTURES)
  target_compile_definitions(tyra_xbox PRIVATE TYRA_XBOX_RGBA_TEXTURES=1)
endif()
target_compile_definitions(tyra_xbox PUBLIC TYRA_PC=1 TYRA_XBOX=1)
target_include_directories(tyra_xbox PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/shim
  ${PC_DIR}/shim
  ${TYRA_DIR}/audsrv/ee/include
  ${ENGINE_DIR}/inc)
foreach(_d ${PS2SDK_INCLUDE_DIRS})
  target_compile_options(tyra_xbox PUBLIC "SHELL:-idirafter ${_d}")
endforeach()
target_include_directories(tyra_xbox PUBLIC
  ${PC_DIR}/src ${TYRAX_DIR}/vendor/stb ${TYRAX_DIR}/vendor/miniaudio
  ${NXDK_DIR}/lib/sdl/SDL2/include
  ${NXDK_DIR}/lib/usb/libusbohci/inc ${NXDK_DIR}/lib/usb/libusbohci_xbox
  ${NXDK_DIR}/lib/libpng ${NXDK_DIR}/lib/libpng/libpng ${NXDK_DIR}/lib/zlib/zlib)
# The POSIX calls nxdk lacks, declared for every engine and game source.
target_compile_options(tyra_xbox PUBLIC -w
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/shim/xbox_compat.h")
target_link_libraries(tyra_xbox PUBLIC pbgl
  ${NXDK_DIR}/lib/SDL2.lib ${NXDK_DIR}/lib/png.lib ${NXDK_DIR}/lib/zlib.lib
  ${NXDK_DIR}/lib/pbkit.lib ${NXDK_DIR}/lib/nxdk_usb.lib
  ${NXDK_DIR}/lib/nxdk_automount_d.lib)
# The controllers are read through nxdk's USB host and XID driver directly
# (xbox_pad.cpp), configured the way nxdk's own Makefile builds them.
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/src/xbox_pad.cpp
  PROPERTIES COMPILE_DEFINITIONS "USBH_USE_EXTERNAL_CONFIG=\"usbh_config_xbox.h\"")

# tools/xbox/setup.sh patches nxdk (docs/xbox-target.md, "nxdk and pbGL
# traps"): weak strtod stubs, printf floats and pbkit's surface switch
# (anti-aliasing). An nxdk set up before that fails to link (duplicate
# strtod, no pb_target_back_surface) or prints no floats: say so here.
foreach(_patch "lib/xboxrt/libc_extensions/stdlib_ext_.c|TYRAX_WEAK_STRTOD"
               "lib/pdclib/functions/_PDCLIB/_PDCLIB_print.c|TYRAX_PDCLIB_FLOAT"
               "lib/pbkit/pbkit.c|pb_target_back_surface")
  string(REPLACE "|" ";" _patch "${_patch}")
  list(GET _patch 0 _file)
  list(GET _patch 1 _mark)
  file(STRINGS "${NXDK_DIR}/${_file}" _hit REGEX "${_mark}")
  if(NOT _hit)
    message(FATAL_ERROR "nxdk at ${NXDK_DIR} predates TyraX's nxdk patches: "
      "re-run tools/xbox/setup.sh, then delete this build folder")
  endif()
endforeach()

# nxdk's automount_d mounts the XBE's own folder as D: before main(); the
# linker drops it unless asked for by name (as nxdk's Makefile does).
target_link_options(tyra_xbox INTERFACE "-include:_automount_d_drive" "-include:_tyraXboxMemOpsLinked" "-include:_tyraXboxStrtodLinked" "-include:__PDCLIB_open"
  # nxdk-link's default main-thread stack is 64 KB; the engine was written
  # for the PS2's much larger one.
  "-stack:1048576")

set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/src/xbox_system.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/xbox_open.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/xbox_install.cpp
  PROPERTIES COMPILE_DEFINITIONS TYRA_XBOX_WINAPI=1)
# A start-up check of the hard-drive install (docs/hdd-install.md).
option(TYRA_XBOX_INSTALL_SELFTEST "Install to E: at start-up and log it" OFF)
if(TYRA_XBOX_INSTALL_SELFTEST)
  set_property(SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/src/xbox_install.cpp
    APPEND PROPERTY COMPILE_DEFINITIONS TYRA_XBOX_INSTALL_SELFTEST=1)
endif()

# --- an XBE and an ISO from a game: tyra_xbox_game(<target> <title> <res dir>)
# lays the game's files next to default.xbe and packs the folder into an ISO
# that xemu (or a real, modded Xbox) boots. ---
set(CXBE ${NXDK_DIR}/tools/cxbe/cxbe)
set(EXTRACT_XISO ${NXDK_DIR}/tools/extract-xiso/build/extract-xiso)
# cxbe always marks the XBE "limit to 64 MB"; clear it so a 128 MB console
# (or xemu set to 128 MB) gives the game all its memory.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(XBE_FLAGS ${CMAKE_CURRENT_SOURCE_DIR}/../../../tools/xbox/xbe_flags.py)
# Extra folders after `res` are copied over it, in order (a game's Xbox-only
# files, e.g. higher-resolution textures: docs/xbox-target.md, "Textures").
function(tyra_xbox_game target title res)
  set(_dir ${CMAKE_BINARY_DIR}/${target}-disc)
  set(_overlays)
  foreach(_extra ${ARGN})
    list(APPEND _overlays COMMAND ${CMAKE_COMMAND} -E copy_directory ${_extra} ${_dir})
  endforeach()
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${_dir}
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${res} ${_dir}
    ${_overlays}
    COMMAND ${CXBE} -OUT:${_dir}/default.xbe -TITLE:${title} $<TARGET_FILE:${target}>
    COMMAND ${Python3_EXECUTABLE} ${XBE_FLAGS} ${_dir}/default.xbe
    COMMAND ${EXTRACT_XISO} -c ${_dir} ${CMAKE_BINARY_DIR}/${target}.iso
    COMMENT "XBE + ISO: ${target}.iso")
endfunction()

# --- samples: the PC target's hello, unchanged ---
add_executable(tyra-xbox-hello ${PC_DIR}/samples/hello/src/main.cpp)
target_link_libraries(tyra-xbox-hello PRIVATE tyra_xbox)
tyra_xbox_game(tyra-xbox-hello "TyraX hello" ${PC_DIR}/samples/hello/res)

# --- a game the editor generated (as on PC) ---
set(TYRA_XBOX_GAME "" CACHE PATH "A TyraX project to build for Xbox")
if(TYRA_XBOX_GAME)
  file(GLOB_RECURSE GAME_SOURCES ${TYRA_XBOX_GAME}/src/*.cpp)
  list(FILTER GAME_SOURCES EXCLUDE REGEX "/src/vu0?/")
  add_executable(tyra-xbox-game ${GAME_SOURCES})
  target_include_directories(tyra-xbox-game PRIVATE ${TYRA_XBOX_GAME}/inc ${TYRA_XBOX_GAME}/src)
  target_link_libraries(tyra-xbox-game PRIVATE tyra_xbox)
  # <project>/xbox-res mirrors bin/ with files only the Xbox disc carries.
  set(_xbox_res)
  if(EXISTS ${TYRA_XBOX_GAME}/xbox-res)
    set(_xbox_res ${TYRA_XBOX_GAME}/xbox-res)
  endif()
  tyra_xbox_game(tyra-xbox-game "TyraX game" ${TYRA_XBOX_GAME}/bin ${_xbox_res})
endif()
