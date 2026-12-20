# TyraX PC target (docs/pc-target.md) - builds the in-tree Tyra engine for
# Windows, Linux and macOS, with OpenGL 3.3 + GLFW in place of the PS2's
# GS / VU1 / IOP. A prototype: it runs the static pipeline and the frame
# loop; see the guide's "Status" table for what is and is not on PC yet.
#
#   cmake -S vendor/tyra/pc -B build-pc -DTYRA_PS2SDK=$PS2SDK
#   cmake --build build-pc -j
#
# The PC build reads ps2sdk's HEADERS (for the types the engine's own headers
# use - packet2_t, texbuffer_t, ...) and links none of its code. Either
# TYRA_PS2SDK (an installed ps2sdk, $PS2SDK) or TYRA_PS2SDK_SRC (a ps2sdk
# source checkout) must point at one.
cmake_minimum_required(VERSION 3.16)
project(tyra_pc C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Optimized like the PS2 build (-O3), and like it WITHOUT NDEBUG: TYRA_LOG and
# the asserts stay in. The generated game also leaves calls to functions it
# only defines when a feature is on inside branches the optimizer removes.
if(NOT CMAKE_BUILD_TYPE)
  add_compile_options(-O2)
endif()

set(TYRA_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(TYRAX_DIR ${TYRA_DIR}/../..)
set(ENGINE_DIR ${TYRA_DIR}/engine)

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
  # iop/ and ee/ both ship a libsd.h; the engine wants the EE RPC one.
  list(FILTER PS2SDK_INCLUDE_DIRS EXCLUDE REGEX "/(src|tcpip|elf-loader2|libpthreadglue|netman)/")
elseif(TYRA_PS2SDK)
  set(PS2SDK_INCLUDE_DIRS ${TYRA_PS2SDK}/ee/include ${TYRA_PS2SDK}/common/include)
else()
  message(FATAL_ERROR "Set TYRA_PS2SDK (installed ps2sdk) or TYRA_PS2SDK_SRC.")
endif()

# --- GLFW (the same pinned copy the editor uses, see deps.sh) ---
if(NOT TARGET glfw)
  set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
  if(UNIX AND NOT APPLE)
    find_program(_wayland_scanner wayland-scanner)
    if(NOT _wayland_scanner)
      set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)  # X11 only
    endif()
  endif()
  add_subdirectory(${TYRAX_DIR}/vendor/glfw ${CMAKE_BINARY_DIR}/glfw)
endif()

find_package(PNG REQUIRED)

# --- the engine, as the PS2 build compiles it, minus the files the PC
# target replaces wholesale (pc/src/*_pc.cpp) ---
file(GLOB_RECURSE ENGINE_SOURCES ${ENGINE_DIR}/src/*.cpp)
list(FILTER ENGINE_SOURCES EXCLUDE REGEX "/src/file/disc_map\\.cpp$")
list(FILTER ENGINE_SOURCES EXCLUDE REGEX "/src/renderer/rt/vu0_raytracer\\.cpp$")
file(GLOB PC_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)

add_library(tyra_pc STATIC ${ENGINE_SOURCES} ${PC_SOURCES})
target_compile_definitions(tyra_pc PUBLIC TYRA_PC=1)
target_include_directories(tyra_pc PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/shim
  ${TYRA_DIR}/audsrv/ee/include
  ${ENGINE_DIR}/inc)
# ps2sdk last, so the shims and TyraX's own audsrv win.
foreach(_d ${PS2SDK_INCLUDE_DIRS})
  target_compile_options(tyra_pc PUBLIC "SHELL:-idirafter ${_d}")
endforeach()
target_include_directories(tyra_pc PRIVATE ${TYRAX_DIR}/vendor/stb ${TYRAX_DIR}/vendor/miniaudio)
# The engine was written for a 32-bit console: pointer <-> u32 casts in the
# PS2-only packet code are errors on a 64-bit host. -fpermissive turns them
# into warnings while those paths are still compiled on PC (phase 2 of the
# plan moves them behind the platform seam).
target_compile_options(tyra_pc PUBLIC -fpermissive -w)
find_package(Threads REQUIRED)
target_link_libraries(tyra_pc PUBLIC glfw PNG::PNG Threads::Threads ${CMAKE_DL_LIBS})

# --- samples ---
# A PC game reads its files from the working directory, like a PS2 game reads
# them from the ELF's folder: run it from its res/ copy next to the binary.
add_executable(tyra-pc-hello ${CMAKE_CURRENT_SOURCE_DIR}/samples/hello/src/main.cpp)
target_link_libraries(tyra-pc-hello PRIVATE tyra_pc)
add_custom_command(TARGET tyra-pc-hello POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${CMAKE_CURRENT_SOURCE_DIR}/samples/hello/res
          $<TARGET_FILE_DIR:tyra-pc-hello>/hello-res)

# --- a game the editor generated ---
# -DTYRA_PC_GAME=<project dir> builds that project's src/ (minus the host-only
# src/vu*/ folders, as vendor/tyra/Makefile.base skips them) into tyra-pc-game.
# Run it from the project's bin/ folder, where the PS2 build's assets are.
# TYRA_PC_GAME_DEFINES adds preprocessor definitions (a ;-list), e.g.
# TYRAX_PARITY_FRAME=600 for tools/pc-parity.sh.
set(TYRA_PC_GAME "" CACHE PATH "A TyraX project to build for PC")
set(TYRA_PC_GAME_DEFINES "" CACHE STRING "Extra definitions for tyra-pc-game")
if(TYRA_PC_GAME)
  file(GLOB_RECURSE GAME_SOURCES ${TYRA_PC_GAME}/src/*.cpp)
  list(FILTER GAME_SOURCES EXCLUDE REGEX "/src/vu0?/")
  add_executable(tyra-pc-game ${GAME_SOURCES})
  target_include_directories(tyra-pc-game PRIVATE ${TYRA_PC_GAME}/inc ${TYRA_PC_GAME}/src)
  target_compile_options(tyra-pc-game PRIVATE -Wno-attributes)
  target_compile_definitions(tyra-pc-game PRIVATE ${TYRA_PC_GAME_DEFINES})
  target_link_libraries(tyra-pc-game PRIVATE tyra_pc)
  # Soak runs (docs/soak-runs.md): a crash's backtrace names the game's own
  # functions only when the executable exports them.
  if(UNIX AND NOT APPLE)
    target_link_options(tyra-pc-game PRIVATE -rdynamic)
  endif()
endif()
