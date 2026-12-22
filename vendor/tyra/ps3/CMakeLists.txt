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
  file(GLOB _shared ${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.cgh)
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

file(GLOB _shader_files ${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.vcg
     ${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.fcg)
ps3_shaders(SHADER_C ${_shader_files})

add_library(ps3_gpu STATIC src/ps3_gpu.cpp src/ps3_sound.cpp ${SHADER_C})
target_include_directories(ps3_gpu PUBLIC src)
target_include_directories(ps3_gpu SYSTEM PUBLIC ${PSL1GHT}/ppu/include)
target_link_directories(ps3_gpu PUBLIC ${PSL1GHT}/ppu/lib)
target_link_options(ps3_gpu PUBLIC -Wl,--gc-sections)
target_link_libraries(ps3_gpu PUBLIC rsx gcm_sys io sysutil sysmodule audio rt lv2 m)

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
