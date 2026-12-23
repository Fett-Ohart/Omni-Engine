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

# --- the drawing backend: OpenGL 3.3 (pc_platform.cpp), or Vulkan 1.3
# (pc_platform_vk.cpp) with -DTYRA_PC_VULKAN=ON. Vulkan needs its headers and
# loader, and glslangValidator to compile shaders/vk_* into headers.
option(TYRA_PC_VULKAN "Draw with Vulkan 1.3 instead of OpenGL 3.3" OFF)
set(VK_SHADER_HEADERS "")
if(TYRA_PC_VULKAN)
  find_package(Vulkan REQUIRED)
  find_program(GLSLANG_VALIDATOR glslangValidator REQUIRED)
  list(FILTER PC_SOURCES EXCLUDE REGEX "/pc_platform\\.cpp$")
  file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/vk-shaders)
  set(_shader_common ${CMAKE_CURRENT_SOURCE_DIR}/shaders/modern_common.glsl
                     ${CMAKE_CURRENT_SOURCE_DIR}/shaders/modern_style.glsl
                     ${CMAKE_CURRENT_SOURCE_DIR}/shaders/modern_mesh.glsl
                     ${CMAKE_CURRENT_SOURCE_DIR}/shaders/modern_leaf.glsl
                     ${CMAKE_CURRENT_SOURCE_DIR}/shaders/modern_window.glsl
                     ${CMAKE_CURRENT_SOURCE_DIR}/shaders/modern_sea.glsl
                     ${CMAKE_CURRENT_SOURCE_DIR}/shaders/modern_fur.glsl
                     ${CMAKE_CURRENT_SOURCE_DIR}/shaders/modern_photo.glsl
                     ${CMAKE_CURRENT_SOURCE_DIR}/shaders/modern_fade.glsl)
  foreach(_s vk_bag.vert vk_bag.frag vk_sprite.vert vk_sprite.frag vk_full.vert
             vk_full.frag modern_mesh.vert modern_mesh.frag modern_hair.frag modern_hair_first.frag modern_hair_seen.frag modern_shadow.frag modern_first.frag
             modern_grass.vert modern_grass.frag modern_full.vert
             modern_sky.frag modern_fewer.frag modern_corner.frag modern_air.frag modern_glow.frag modern_soften.frag modern_bounce.frag modern_tone.frag modern_upscale.frag modern_steady.frag modern_between.frag modern_ways.vert modern_ways.frag
             modern_sharpen.frag modern_screen.vert modern_screen.frag)
    string(REPLACE "." "_" _n ${_s})
    set(_out ${CMAKE_BINARY_DIR}/vk-shaders/${_n}.h)
    set(_in ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${_s})
    add_custom_command(OUTPUT ${_out} DEPENDS ${_in} ${_shader_common}
      COMMAND ${GLSLANG_VALIDATOR} -V --quiet -I${TYRAX_DIR}/vendor/ffx-fsr1 --vn ${_n} -o ${_out} ${_in})
    list(APPEND VK_SHADER_HEADERS ${_out})
  endforeach()
  # The screen's fonts, as bytes in a header.
  set(_fonts "")
  foreach(_f plain:Geist-Regular bold:Geist-SemiBold)
    string(REPLACE ":" ";" _f ${_f})
    list(GET _f 0 _n)
    list(GET _f 1 _file)
    set(_file ${TYRAX_DIR}/resources/fonts/${_file}.ttf)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_file})
    file(READ ${_file} _hex HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _hex "${_hex}")
    string(APPEND _fonts "static const unsigned char modern_font_${_n}[] = {${_hex}};\n")
  endforeach()
  file(GENERATE OUTPUT ${CMAKE_BINARY_DIR}/vk-shaders/modern_fonts.h CONTENT "${_fonts}")
else()
  list(FILTER PC_SOURCES EXCLUDE REGEX "/pc_((platform|modern)_vk|modern_sound|modern_speaker)\\.cpp$")
endif()

add_library(tyra_pc STATIC ${ENGINE_SOURCES} ${PC_SOURCES} ${VK_SHADER_HEADERS})
target_compile_definitions(tyra_pc PUBLIC TYRA_PC=1)
# The project's choice "Screen effects on PC" (Preferences > Picture), a line in
# its modern-look.txt; without it the game looks as it did before 2.30.1.
set(_pc_effects 0)
if(TYRA_PC_GAME AND EXISTS ${TYRA_PC_GAME}/modern-look.txt)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${TYRA_PC_GAME}/modern-look.txt)
  file(STRINGS ${TYRA_PC_GAME}/modern-look.txt _line REGEX "^pceffects 1")
  if(_line)
    set(_pc_effects 1)
  endif()
endif()
set_source_files_properties(src/pc_platform.cpp PROPERTIES
  COMPILE_DEFINITIONS TYRA_PC_EFFECTS=${_pc_effects})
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
if(WIN32)
  target_compile_options(tyra_pc PUBLIC "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/shim/pc_windows.h")
  # Windows has functions of these names too: the consoles' get other ones.
  set_source_files_properties(${ENGINE_DIR}/src/audio/audio.cpp ${ENGINE_DIR}/src/audio/audio_song.cpp
    ${ENGINE_DIR}/src/debug/devlink.cpp ${ENGINE_DIR}/src/platform/ps2_install.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/pc_kernel.cpp PROPERTIES
    COMPILE_DEFINITIONS "CreateThread=tyraCreateThread;ExitThread=tyraExitThread")
endif()
find_package(Threads REQUIRED)
target_link_libraries(tyra_pc PUBLIC glfw PNG::PNG Threads::Threads ${CMAKE_DL_LIBS})
if(TYRA_PC_VULKAN)
  target_include_directories(tyra_pc PRIVATE ${CMAKE_BINARY_DIR}/vk-shaders)
  target_link_libraries(tyra_pc PUBLIC Vulkan::Vulkan)
  # Simpler shapes for far away (Modern::makeSimpler); without it there are none.
  if(EXISTS ${TYRAX_DIR}/vendor/meshoptimizer/src/simplifier.cpp)
    target_sources(tyra_pc PRIVATE ${TYRAX_DIR}/vendor/meshoptimizer/src/simplifier.cpp
                                   ${TYRAX_DIR}/vendor/meshoptimizer/src/allocator.cpp)
    target_include_directories(tyra_pc PRIVATE ${TYRAX_DIR}/vendor/meshoptimizer/src)
  endif()
endif()

# --- samples ---
# A PC game reads its files from the working directory, like a PS2 game reads
# them from the ELF's folder: run it from its res/ copy next to the binary.
add_executable(tyra-pc-hello ${CMAKE_CURRENT_SOURCE_DIR}/samples/hello/src/main.cpp)
target_link_libraries(tyra-pc-hello PRIVATE tyra_pc)
add_custom_command(TARGET tyra-pc-hello POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${CMAKE_CURRENT_SOURCE_DIR}/samples/hello/res
          $<TARGET_FILE_DIR:tyra-pc-hello>/hello-res)

# The modern draw path's sample (Vulkan only, src/pc_modern.hpp).
if(TYRA_PC_VULKAN)
  # The TyraX Omni start animation, linked in (samples/common/boot_animation.hpp).
  set(BOOT_ANIMATION ${CMAKE_CURRENT_SOURCE_DIR}/samples/common/boot_animation.cpp)
  set(_logo ${TYRAX_DIR}/resources/boot-logo/tyrax-omni)
  set_source_files_properties(${BOOT_ANIMATION} PROPERTIES
    COMPILE_DEFINITIONS "BOOT_LOGO_ANIM_PATH=\"${_logo}.tflip\";BOOT_LOGO_SOUND_PATH=\"${_logo}.wav\""
    OBJECT_DEPENDS "${_logo}.tflip;${_logo}.wav")
  # Sharp Enough's rules, tested without a window.
  add_executable(tyra-pc-test-pace EXCLUDE_FROM_ALL ${CMAKE_CURRENT_SOURCE_DIR}/tests/pace.cpp)
  target_include_directories(tyra-pc-test-pace PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
  # The mixer of a Modern game, without a sound card.
  add_executable(tyra-pc-test-sound EXCLUDE_FROM_ALL ${CMAKE_CURRENT_SOURCE_DIR}/tests/sound.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/pc_modern_sound.cpp)
  target_include_directories(tyra-pc-test-sound PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
  add_executable(tyra-pc-wander ${CMAKE_CURRENT_SOURCE_DIR}/samples/wander/main.cpp ${BOOT_ANIMATION})
  target_link_libraries(tyra-pc-wander PRIVATE tyra_pc)
  target_include_directories(tyra-pc-wander PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${TYRAX_DIR}/vendor/cgltf ${TYRAX_DIR}/vendor/stb)
  # The editor's modern view (docs/modern-view.md) and its village pieces.
  foreach(_t modernview:main makepieces:make_pieces)
    string(REPLACE ":" ";" _t ${_t})
    list(GET _t 0 _n)
    list(GET _t 1 _f)
    add_executable(tyra-pc-${_n} ${CMAKE_CURRENT_SOURCE_DIR}/samples/modernview/${_f}.cpp)
    target_link_libraries(tyra-pc-${_n} PRIVATE tyra_pc)
    target_include_directories(tyra-pc-${_n} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
      ${TYRAX_DIR}/vendor/cgltf ${TYRAX_DIR}/vendor/stb)
  endforeach()
  # A game of its own on the modern path, kept in another folder or repository:
  # its CMakeLists.txt is read here and links tyra_pc (docs/pc-target.md). A
  # target rpg_logic in it plays the scene's logic blocks in the walking window
  # (samples/modernview/blocks.hpp); without one they stay still there.
  set(TYRA_PC_APP "" CACHE PATH "A folder with a CMakeLists.txt to build against tyra_pc")
  if(TYRA_PC_APP)
    add_subdirectory(${TYRA_PC_APP} ${CMAKE_BINARY_DIR}/app)
  endif()
  if(TARGET rpg_logic)
    target_link_libraries(tyra-pc-modernview PRIVATE rpg_logic)
    target_compile_definitions(tyra-pc-modernview PRIVATE WITH_LOGIC)
  endif()
endif()

# --- a game the editor generated ---
# -DTYRA_PC_GAME=<project dir> builds that project's src/ (minus the host-only
# src/vu*/ folders, as vendor/tyra/Makefile.base skips them) into tyra-pc-game.
# Run it from the project's bin/ folder, where the PS2 build's assets are.
# TYRA_PC_GAME_DEFINES adds preprocessor definitions (a ;-list), e.g.
# TYRAX_PARITY_FRAME=600 for tools/pc-parity.sh.
# The game reads plugins from its plugins folder (docs/plugins-for-games.md);
# without Lua in vendor/ (an older checkout: run setup again) it is built
# without them, as with -DTYRA_PC_PLUGINS=OFF.
set(TYRA_PC_GAME "" CACHE PATH "A TyraX project to build for PC")
set(TYRA_PC_GAME_DEFINES "" CACHE STRING "Extra definitions for tyra-pc-game")
option(TYRA_PC_PLUGINS "The game can load plugins" ON)
if(TYRA_PC_GAME)
  file(GLOB_RECURSE GAME_SOURCES ${TYRA_PC_GAME}/src/*.cpp)
  list(FILTER GAME_SOURCES EXCLUDE REGEX "/src/vu0?/")
  add_executable(tyra-pc-game ${GAME_SOURCES})
  target_include_directories(tyra-pc-game PRIVATE ${TYRA_PC_GAME}/inc ${TYRA_PC_GAME}/src)
  target_compile_options(tyra-pc-game PRIVATE -Wno-attributes)
  target_compile_definitions(tyra-pc-game PRIVATE ${TYRA_PC_GAME_DEFINES})
  target_link_libraries(tyra-pc-game PRIVATE tyra_pc)
  if(TYRA_PC_PLUGINS AND EXISTS ${TYRAX_DIR}/vendor/lua/lua.h)
    add_subdirectory(plugins)
    omni_plugins_into(tyra-pc-game ${TYRA_PC_GAME})
  elseif(TYRA_PC_PLUGINS)
    message(STATUS "Plugins: vendor/lua is missing, so the game is built without them")
  endif()
  # Soak runs (docs/soak-runs.md): a crash's backtrace names the game's own
  # functions only when the executable exports them.
  if(UNIX AND NOT APPLE)
    target_link_options(tyra-pc-game PRIVATE -rdynamic)
  endif()
endif()
