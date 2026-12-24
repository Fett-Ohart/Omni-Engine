# TyraX PS3 target (docs/ps3-target.md) - builds the in-tree Tyra engine for
# the PlayStation 3 with ps3toolchain and PSL1GHT, the open-source homebrew
# kit (never Sony's SDK). An experiment: see the guide's "Status" table.
#
#   source tools/ps3/setup.sh                # once: says what is missing
#   cmake -S vendor/tyra/ps3 -B build-ps3 \
#         -DCMAKE_TOOLCHAIN_FILE=vendor/tyra/ps3/ps3.toolchain.cmake
#   cmake --build build-ps3 -j
cmake_minimum_required(VERSION 3.16)
project(tyra_ps3 C CXX)

if(NOT PSL1GHT)
  message(FATAL_ERROR "Configure with -DCMAKE_TOOLCHAIN_FILE=ps3.toolchain.cmake")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  add_compile_options(-O2)
endif()
# GCC 13.2 for the PS3 leaves out stores to a list in a loop, such as
# `for (int b : {0, 1, 2})` inside another loop, when the list shares its place
# on the stack with something else. Each its own place, and nothing is lost
# (docs/ps3-target.md, "A list in a loop that is never written").
add_compile_options(-fstack-reuse=none)

set(TYRA_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(TYRAX_DIR ${TYRA_DIR}/../..)

# --- shaders: PSL1GHT's own Cg compiler, then bytes in a .c file ---
find_program(RSX_CGC rsx-cgc HINTS ${PS3DEV}/bin REQUIRED)
set(EMBED ${CMAKE_CURRENT_SOURCE_DIR}/embed.cmake)
function(ps3_embed out_list file name)
  set(_c ${CMAKE_CURRENT_BINARY_DIR}/embedded/${name}.c)
  add_custom_command(OUTPUT ${_c}
    COMMAND ${CMAKE_COMMAND} -DIN=${file} -DOUT=${_c} -DNAME=${name} -P ${EMBED}
    DEPENDS ${file} ${EMBED})
  set_source_files_properties(${_c} PROPERTIES OBJECT_DEPENDS ${file})
  set(${out_list} ${${out_list}} ${_c} PARENT_SCOPE)
endfunction()
function(ps3_shaders out_list)
  set(_all)
  file(GLOB _shared ${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.cgh ${CMAKE_CURRENT_SOURCE_DIR}/shaders/ps3_m_land.fcg
       ${CMAKE_CURRENT_SOURCE_DIR}/shaders/ps3_m_leaves.fcg ${CMAKE_CURRENT_SOURCE_DIR}/shaders/ps3_m_grass.fcg ${CMAKE_CURRENT_SOURCE_DIR}/shaders/ps3_m_things.fcg ${CMAKE_CURRENT_SOURCE_DIR}/shaders/ps3_m_special.fcg ${CMAKE_CURRENT_SOURCE_DIR}/shaders/ps3_m_shiny.fcg ${CMAKE_CURRENT_SOURCE_DIR}/shaders/ps3_m_detail.fcg
       ${CMAKE_CURRENT_SOURCE_DIR}/shaders/ps3_m_sky.fcg ${CMAKE_CURRENT_SOURCE_DIR}/shaders/ps3_m_water.fcg ${CMAKE_CURRENT_SOURCE_DIR}/shaders/ps3_m_sea.fcg ${CMAKE_CURRENT_SOURCE_DIR}/shaders/ps3_m_storm.fcg ${CMAKE_CURRENT_SOURCE_DIR}/shaders/ps3_m_glow.fcg
       ${CMAKE_CURRENT_SOURCE_DIR}/shaders/ps3_m_window.fcg ${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.vcg)
  foreach(_s ${ARGN})
    get_filename_component(_n ${_s} NAME_WE)
    get_filename_component(_e ${_s} EXT)
    if(_e STREQUAL ".vcg")
      set(_profile rsx_vp)
      set(_ext vpo)
    else()
      set(_profile rsx_fp)
      set(_ext fpo)
    endif()
    set(_o ${CMAKE_CURRENT_BINARY_DIR}/shaders/${_n}.${_ext})
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/shaders)
    add_custom_command(OUTPUT ${_o}
      COMMAND ${RSX_CGC} -quiet -profile ${_profile} -bin -o ${_o} ${_s}
      DEPENDS ${_s} ${_shared})
    ps3_embed(_all ${_o} ${_n}_${_ext})
  endforeach()
  set(${out_list} ${_all} PARENT_SCOPE)
endfunction()

file(GLOB _shader_files CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.vcg
     ${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.fcg)
ps3_shaders(SHADER_C ${_shader_files})

# Work for the SPUs (docs/ps3-target.md): one program that runs on every SPU,
# carried inside the game. Without the kit's compiler for them the main
# processor does that work itself.
set(SPU_C)
file(GLOB SPU_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/spu/*.cpp)
set(SPU_HOST src/ps3_spu.cpp)
# A folder kept elsewhere may put sources of its own in the place of some of
# these: its addon.cmake is read here (docs/ps3-target.md, "An add-on").
set(TYRA_PS3_ADDON "" CACHE PATH "A folder with an addon.cmake")
if(TYRA_PS3_ADDON)
  include(${TYRA_PS3_ADDON}/addon.cmake)
endif()
find_program(SPU_GCC spu-gcc PATHS ${PS3DEV}/spu/bin ${PSL1GHT}/spu/bin NO_DEFAULT_PATH)
option(TYRA_PS3_SPU "Give work to the SPUs" ON)
if(SPU_GCC AND TYRA_PS3_SPU)
  get_filename_component(SPU_ROOT ${SPU_GCC} DIRECTORY)
  get_filename_component(SPU_ROOT ${SPU_ROOT} DIRECTORY)
  file(GLOB _spu_heads ${CMAKE_CURRENT_SOURCE_DIR}/spu/*.h ${CMAKE_CURRENT_SOURCE_DIR}/../engine/inc/platform/vu0_elsewhere.hpp ${CMAKE_CURRENT_SOURCE_DIR}/../pc/src/pc_modern_crowd.hpp)
  set(_spu_elf ${CMAKE_CURRENT_BINARY_DIR}/omni_spu.elf)
  # A game's own jobs, in C, run there too (spu/own.cpp).
  set(_own_jobs)
  if(TYRA_PS3_GAME AND EXISTS ${TYRA_PS3_GAME}/iop/user_jobs.c)
    set(_own_jobs ${CMAKE_CURRENT_BINARY_DIR}/own_jobs.o)
    add_custom_command(OUTPUT ${_own_jobs}
      COMMAND ${SPU_GCC} -O3 -std=gnu99 -mno-branch-hints -Wall -I${TYRA_PS3_GAME}/iop -c ${TYRA_PS3_GAME}/iop/user_jobs.c -o ${_own_jobs}
      DEPENDS ${TYRA_PS3_GAME}/iop/user_jobs.c ${TYRA_PS3_GAME}/iop/txiop.h)
  endif()
  # Its kernels for the PS2's VU0 as well: the C++ the generator wrote beside
  # each microprogram. Without -ffast-math, which would undo their sine.
  if(TYRA_PS3_GAME)
    include(vu0_jobs.cmake)
    if(VU0_NAMES)
      set(_vu0_flags -O3 -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -mno-branch-hints -Wall -Wno-unused-label
        -DTYRA_PC=1 -DTYRA_VU0_BODY_ONLY=1 -I${SPU_ROOT}/include -I${CMAKE_CURRENT_SOURCE_DIR}/../engine/inc)
      foreach(_s ${VU0_SOURCES} ${CMAKE_CURRENT_BINARY_DIR}/vu0_bodies.cpp)
        get_filename_component(_n ${_s} NAME)
        add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/spu_${_n}.o
          COMMAND ${SPU_GCC} ${_vu0_flags} -c ${_s} -o ${CMAKE_CURRENT_BINARY_DIR}/spu_${_n}.o
          DEPENDS ${_s} ${CMAKE_CURRENT_SOURCE_DIR}/../engine/inc/platform/vu0_elsewhere.hpp)
        list(APPEND _own_jobs ${CMAKE_CURRENT_BINARY_DIR}/spu_${_n}.o)
      endforeach()
    endif()
  endif()
  # -mno-branch-hints: the assembler refuses hints that reach too far.
  add_custom_command(OUTPUT ${_spu_elf}
    COMMAND ${SPU_GCC} -O3 -std=c++17 -ffast-math -fno-exceptions -fno-rtti -fno-threadsafe-statics
      -mno-branch-hints -Wall -Wextra -I${SPU_ROOT}/include -I${CMAKE_CURRENT_SOURCE_DIR}/spu
      -I${CMAKE_CURRENT_SOURCE_DIR}/../pc/src -I${CMAKE_CURRENT_SOURCE_DIR}/../engine/inc ${SPU_FILES} ${_own_jobs} -L${SPU_ROOT}/lib
      -lsputhread -s -o ${_spu_elf}
    DEPENDS ${SPU_FILES} ${_own_jobs} ${_spu_heads} ${SPU_HEADS})
  ps3_embed(SPU_C ${_spu_elf} omni_spu_elf)
  set_source_files_properties(${SPU_HOST} PROPERTIES COMPILE_DEFINITIONS TYRA_PS3_HAS_SPU=1)
elseif(TYRA_PS3_SPU)
  message(STATUS "no spu-gcc: built without work for the SPUs (tools/ps3/setup.sh)")
endif()

add_library(ps3_gpu STATIC src/ps3_gpu.cpp src/ps3_sound.cpp ${SPU_HOST} ${SHADER_C} ${SPU_C})
target_include_directories(ps3_gpu PUBLIC src)
target_include_directories(ps3_gpu SYSTEM PUBLIC ${PSL1GHT}/ppu/include)
target_link_directories(ps3_gpu PUBLIC ${PSL1GHT}/ppu/lib)
target_link_options(ps3_gpu PUBLIC -Wl,--gc-sections)
target_link_libraries(ps3_gpu PUBLIC rsx gcm_sys io sysgame sysutil sysmodule audio rt lv2 m)

# --- a program to a .self the emulator and a homebrew-enabled console run:
# ps3_program(<target> <res dir or ""> ) lays it out as <target>-ps3/ ---
function(ps3_program target res)
  set(_dir ${CMAKE_BINARY_DIR}/${target}-ps3)
  set(_elf ${CMAKE_BINARY_DIR}/${target}.stripped.elf)
  set(_copy)
  if(res)
    set(_copy COMMAND ${CMAKE_COMMAND} -E copy_directory ${res} ${_dir})
  endif()
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${_dir}
    ${_copy}
    COMMAND ${PS3DEV}/ppu/bin/powerpc64-ps3-elf-strip $<TARGET_FILE:${target}> -o ${_elf}
    COMMAND ${PS3DEV}/bin/sprxlinker ${_elf}
    COMMAND ${PS3DEV}/bin/fself ${_elf} ${_dir}/${target}.self
    COMMENT "PS3 program: ${target}-ps3/${target}.self")
endfunction()

# --- samples/cube: the RSX layer on its own, without the engine ---
set(CUBE_DATA)
ps3_embed(CUBE_DATA ${CMAKE_CURRENT_SOURCE_DIR}/samples/cube/omni-256.rgba omni_rgba)
add_executable(omni-ps3-cube samples/cube/main.cpp ${CUBE_DATA})
target_link_libraries(omni-ps3-cube PRIVATE ps3_gpu)
ps3_program(omni-ps3-cube "")

# --- samples/party: the cube bursts into confetti under fireworks: many small
# moving pieces, see-through drawing and sound, still without the engine ---
set(PARTY_DATA)
ps3_embed(PARTY_DATA ${CMAKE_CURRENT_SOURCE_DIR}/samples/cube/omni-256.rgba omni_rgba)
foreach(_s chime burst launch boom_a boom_b boom_c twinkle)
  ps3_embed(PARTY_DATA ${CMAKE_CURRENT_SOURCE_DIR}/samples/party/sounds/${_s}.pcm sound_${_s})
endforeach()
add_executable(omni-ps3-party samples/party/main.cpp ${PARTY_DATA})
target_link_libraries(omni-ps3-party PRIVATE ps3_gpu)
ps3_program(omni-ps3-party "")

# --- samples/spu: the SPUs on their own, no picture ---
add_executable(omni-ps3-spu samples/spu/main.cpp)
target_link_libraries(omni-ps3-spu PRIVATE ps3_gpu)
ps3_program(omni-ps3-spu "")

# --- the engine (docs/ps3-target.md, "The engine"): needs ps2sdk's headers
# (types only, as on PC) and libpng + zlib sources, which tools/ps3/setup.sh
# fetches. Without them only the samples above the engine are built.
set(TYRA_PS2SDK_SRC "" CACHE PATH "ps2sdk source checkout (headers only)")
set(TYRA_PS3_PNG "" CACHE PATH "libpng source checkout")
set(TYRA_PS3_ZLIB "" CACHE PATH "zlib source checkout")
if(TYRA_PS2SDK_SRC AND TYRA_PS3_PNG AND TYRA_PS3_ZLIB)
  include(engine.cmake)
else()
  message(STATUS "PS3: TYRA_PS2SDK_SRC, TYRA_PS3_PNG or TYRA_PS3_ZLIB not set: "
                 "the cube and the party only, no engine")
endif()
if(COMMAND addon_programs)
  addon_programs()
endif()
