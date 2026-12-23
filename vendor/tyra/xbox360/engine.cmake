# TyraX Xbox 360 target - the engine itself, on x360_gpu (included by CMakeLists.txt).
# The same sources as the PS2 build, the PC layer's hardware stand-ins, and
# this folder's own drawing, controllers, kernel and console.
set(ENGINE_DIR ${TYRA_DIR}/engine)
set(PC_DIR ${TYRA_DIR}/pc)

# --- ps2sdk headers ---
file(GLOB_RECURSE _ps2sdk_headers
     ${TYRA_PS2SDK_SRC}/ee/*/include/*.h
     ${TYRA_PS2SDK_SRC}/ee/rpc/*/include/*.h
     ${TYRA_PS2SDK_SRC}/common/include/*.h)
set(PS2SDK_INCLUDE_DIRS)
foreach(_h ${_ps2sdk_headers})
  get_filename_component(_d ${_h} DIRECTORY)
  list(APPEND PS2SDK_INCLUDE_DIRS ${_d})
endforeach()
list(REMOVE_DUPLICATES PS2SDK_INCLUDE_DIRS)
list(FILTER PS2SDK_INCLUDE_DIRS EXCLUDE REGEX "/(src|tcpip|elf-loader2|libpthreadglue|netman)/")
include(${TYRA_DIR}/ps3/cmake/ps2_registers.cmake)
set(PS2_REGISTERS ${CMAKE_CURRENT_BINARY_DIR}/ps2-registers)
foreach(_h ee/kernel/include/timer.h ee/dma/include/dma_registers.h
        common/include/gs_privileged.h common/include/ee_regs.h
        common/include/gif_registers.h common/include/vif_registers.h)
  ps2_registers(${TYRA_PS2SDK_SRC}/${_h} ${PS2_REGISTERS})
endforeach()

# --- zlib and libpng, from source ---
add_library(x360_zlib STATIC)
foreach(_f adler32 crc32 deflate inffast inflate inftrees trees zutil)
  target_sources(x360_zlib PRIVATE ${TYRA_X360_ZLIB}/${_f}.c)
endforeach()
target_include_directories(x360_zlib PUBLIC ${TYRA_X360_ZLIB})
target_compile_options(x360_zlib PRIVATE -w)
set(PNG_DIR ${CMAKE_CURRENT_BINARY_DIR}/png)
configure_file(${TYRA_X360_PNG}/scripts/pnglibconf.h.prebuilt ${PNG_DIR}/pnglibconf.h COPYONLY)
add_library(x360_png STATIC)
foreach(_f png pngerror pngget pngmem pngpread pngread pngrio pngrtran pngrutil
        pngset pngtrans pngwio pngwrite pngwtran pngwutil)
  target_sources(x360_png PRIVATE ${TYRA_X360_PNG}/${_f}.c)
endforeach()
target_include_directories(x360_png PUBLIC ${TYRA_X360_PNG} ${PNG_DIR})
target_compile_options(x360_png PRIVATE -w)
target_link_libraries(x360_png PUBLIC x360_zlib)

# --- the modern look's fonts (docs/modern-view.md), as bytes in a header, as in
# pc/CMakeLists.txt ---
set(_fonts "")
foreach(_f plain:Geist-Regular bold:Geist-SemiBold)
  string(REPLACE ":" ";" _f ${_f})
  list(GET _f 0 _n)
  list(GET _f 1 _file)
  file(READ ${TYRAX_DIR}/resources/fonts/${_file}.ttf _hex HEX)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _hex "${_hex}")
  string(APPEND _fonts "static const unsigned char modern_font_${_n}[] = {${_hex}};\n")
endforeach()
file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/modern/modern_fonts.h CONTENT "${_fonts}")

# --- the engine ---
file(GLOB_RECURSE ENGINE_SOURCES ${ENGINE_DIR}/src/*.cpp)
list(FILTER ENGINE_SOURCES EXCLUDE REGEX "/src/file/disc_map\\.cpp$")
list(FILTER ENGINE_SOURCES EXCLUDE REGEX "/src/renderer/rt/vu0_raytracer\\.cpp$")
file(GLOB PC_SOURCES ${PC_DIR}/src/*.cpp)
list(FILTER PC_SOURCES EXCLUDE REGEX "/pc_(platform|pad|rumble|modern_.*|soak|hw_shadow|.*_vk)\\.cpp$")
add_library(tyra_xbox360 STATIC ${ENGINE_SOURCES} ${PC_SOURCES}
  src/x360_platform.cpp src/x360_system.cpp src/x360_pad.cpp
  src/x360_modern_chip.cpp src/x360_jobs.cpp src/x360_math.cpp ${TYRA_DIR}/ps3/src/ps3_modern.cpp
  # the mixer of a Modern game (docs/modern-sound.md), and its sound card here
  ${PC_DIR}/src/pc_modern_sound.cpp ${PC_DIR}/src/pc_modern_speaker.cpp src/x360_modern_speaker.cpp)
set_source_files_properties(src/x360_math.cpp PROPERTIES COMPILE_OPTIONS -fno-builtin)
target_compile_definitions(tyra_xbox360 PUBLIC TYRA_PC=1 TYRA_XBOX360=1)
target_include_directories(tyra_xbox360 PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/shim
  ${PC_DIR}/shim
  ${PS2_REGISTERS}
  ${TYRA_DIR}/audsrv/ee/include
  ${ENGINE_DIR}/inc)
# ps2sdk last, so the shims, the console's own headers and TyraX's audsrv win.
foreach(_d ${PS2SDK_INCLUDE_DIRS})
  target_compile_options(tyra_xbox360 PUBLIC "SHELL:-idirafter ${_d}")
endforeach()
target_include_directories(tyra_xbox360 PRIVATE ${PC_DIR}/src ${TYRAX_DIR}/vendor/stb)
target_compile_options(tyra_xbox360 PUBLIC -fpermissive -w
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/shim/x360_compat.h")
target_link_libraries(tyra_xbox360 PUBLIC x360_gpu x360_modern x360_png)
# The program's own settings, read before the game's main, and a clock for the
# work alone (src/x360_system.cpp).
target_link_options(tyra_xbox360 INTERFACE -Wl,--wrap=main -Wl,--wrap=clock_gettime)
# The modern look is the PS3's (src/ps3_modern.cpp there), on this chip:
# modern/ stands in for the PS3 kit's headers. Simpler shapes for things far
# away are worked out as on the PC (pc_modern_simpler.hpp).
target_sources(tyra_xbox360 PRIVATE ${TYRAX_DIR}/vendor/meshoptimizer/src/simplifier.cpp ${TYRAX_DIR}/vendor/meshoptimizer/src/allocator.cpp)
target_include_directories(tyra_xbox360 PRIVATE ${TYRAX_DIR}/vendor/meshoptimizer/src
  ${CMAKE_CURRENT_BINARY_DIR}/modern ${TYRA_DIR}/ps3/spu)
target_include_directories(tyra_xbox360 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/modern ${TYRA_DIR}/ps3/src)

# An add-on folder of one's own (addon_draws.hpp), like TYRA_PS3_ADDON.
set(TYRA_360_ADDON "" CACHE PATH "")
if(TYRA_360_ADDON)
  target_compile_definitions(tyra_xbox360 PRIVATE TYRA_360_ADDON=1)
  target_include_directories(tyra_xbox360 PRIVATE ${TYRA_360_ADDON})
endif()

# --- samples: the PC target's hello, unchanged ---
add_executable(omni-360-hello ${PC_DIR}/samples/hello/src/main.cpp)
target_link_libraries(omni-360-hello PRIVATE tyra_xbox360)
x360_program(omni-360-hello ${PC_DIR}/samples/hello/res)

# --- the checks of a Modern game's mixer, no picture ---
add_executable(omni-360-test-sound ${PC_DIR}/tests/sound.cpp)
target_include_directories(omni-360-test-sound PRIVATE ${PC_DIR}/src)
target_link_libraries(omni-360-test-sound PRIVATE tyra_xbox360)
x360_program(omni-360-test-sound "")

# --- the checks of src/x360_math.cpp, no picture ---
add_executable(omni-360-test-math tests/math.cpp)
set_source_files_properties(tests/math.cpp PROPERTIES COMPILE_OPTIONS -fno-builtin)
target_link_libraries(omni-360-test-math PRIVATE tyra_xbox360)
x360_program(omni-360-test-math "")

# --- the PC target's walk through a small valley, unchanged, in the modern look.
# What it asks of a PC is answered by the PS3's stand-ins. ---
set(PS3_WANDER ${TYRA_DIR}/ps3/samples/wander)
add_executable(omni-360-wander ${PC_DIR}/samples/wander/main.cpp ${PS3_WANDER}/ps3.cpp)
target_include_directories(omni-360-wander PRIVATE ${PC_DIR}/src ${TYRAX_DIR}/vendor/stb ${TYRAX_DIR}/vendor/cgltf
  ${PS3_WANDER} ${TYRA_DIR}/ps3/spu)
target_link_libraries(omni-360-wander PRIVATE tyra_xbox360)
x360_program(omni-360-wander "")

# --- a program kept elsewhere, as on PC (TYRA_PC_APP, docs/pc-target.md): its
# CMakeLists.txt is read here and links tyra_pc, which is the 360's engine, and
# x360_program() makes its folder. ---
set(TYRA_X360_APP "" CACHE PATH "A folder with a CMakeLists.txt to build against the engine")
if(TYRA_X360_APP)
  add_library(tyra_pc ALIAS tyra_xbox360)
  add_subdirectory(${TYRA_X360_APP} ${CMAKE_BINARY_DIR}/app)
endif()

# --- a game the editor generated (as on PC and Xbox) ---
# Build it in the editor (or with --build) first: that bakes bin/.
set(TYRA_X360_GAME "" CACHE PATH "A TyraX project to build for the Xbox 360")
option(TYRA_X360_GAME_FILES "Copy the project's bin/ beside the program (tools/xbox360/build.sh does it itself)" ON)
if(TYRA_X360_GAME)
  file(GLOB_RECURSE GAME_SOURCES ${TYRA_X360_GAME}/src/*.cpp)
  list(FILTER GAME_SOURCES EXCLUDE REGEX "/src/vu0?/")
  add_executable(omni-360-game ${GAME_SOURCES})
  target_include_directories(omni-360-game PRIVATE ${TYRA_X360_GAME}/inc ${TYRA_X360_GAME}/src)
  target_link_libraries(omni-360-game PRIVATE tyra_xbox360)
  if(TYRA_X360_GAME_FILES)
    x360_program(omni-360-game ${TYRA_X360_GAME}/bin)
  else()
    x360_program(omni-360-game "")
  endif()
endif()
