# TyraX PS3 target - the engine itself, on ps3_gpu (included by CMakeLists.txt).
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
include(cmake/ps2_registers.cmake)
set(PS2_REGISTERS ${CMAKE_CURRENT_BINARY_DIR}/ps2-registers)
foreach(_h ee/kernel/include/timer.h ee/dma/include/dma_registers.h
        common/include/gs_privileged.h common/include/ee_regs.h
        common/include/gif_registers.h common/include/vif_registers.h)
  ps2_registers(${TYRA_PS2SDK_SRC}/${_h} ${PS2_REGISTERS})
endforeach()

# --- zlib and libpng, from source ---
add_library(ps3_zlib STATIC)
foreach(_f adler32 crc32 deflate inffast inflate inftrees trees zutil)
  target_sources(ps3_zlib PRIVATE ${TYRA_PS3_ZLIB}/${_f}.c)
endforeach()
target_include_directories(ps3_zlib PUBLIC ${TYRA_PS3_ZLIB})
target_compile_options(ps3_zlib PRIVATE -w)
set(PNG_DIR ${CMAKE_CURRENT_BINARY_DIR}/png)
configure_file(${TYRA_PS3_PNG}/scripts/pnglibconf.h.prebuilt ${PNG_DIR}/pnglibconf.h COPYONLY)
add_library(ps3_png STATIC)
foreach(_f png pngerror pngget pngmem pngpread pngread pngrio pngrtran pngrutil
        pngset pngtrans pngwio pngwrite pngwtran pngwutil)
  target_sources(ps3_png PRIVATE ${TYRA_PS3_PNG}/${_f}.c)
endforeach()
target_include_directories(ps3_png PUBLIC ${TYRA_PS3_PNG} ${PNG_DIR})
target_compile_options(ps3_png PRIVATE -w)
target_link_libraries(ps3_png PUBLIC ps3_zlib)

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
list(FILTER PC_SOURCES EXCLUDE REGEX "/pc_(platform|pad|rumble|modern_.*|soak|kernel|hw_shadow|.*_vk)\\.cpp$")
add_library(tyra_ps3 STATIC ${ENGINE_SOURCES} ${PC_SOURCES}
  src/ps3_platform.cpp src/ps3_modern.cpp src/ps3_kernel.cpp src/ps3_system.cpp src/ps3_large.cpp src/ps3_math.cpp src/ps3_install.cpp src/ps3_threads.cpp src/ps3_pad.cpp src/ps3_early.c
  # the mixer of a Modern game (docs/modern-sound.md), and its sound card here
  ${PC_DIR}/src/pc_modern_sound.cpp ${PC_DIR}/src/pc_modern_speaker.cpp src/ps3_modern_speaker.cpp)
target_compile_definitions(tyra_ps3 PUBLIC TYRA_PC=1 TYRA_PS3=1)
# Two samples a pixel: 14.7 MB of graphics memory at 720p, and the graphics
# chip fills twice as much.
option(TYRA_PS3_SMOOTH_EDGES "Draw games with 2x multisampling" ON)
set_source_files_properties(src/ps3_platform.cpp PROPERTIES
  COMPILE_DEFINITIONS TYRA_PS3_SMOOTH_EDGES=$<BOOL:${TYRA_PS3_SMOOTH_EDGES}>)
target_include_directories(tyra_ps3 PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/shim
  ${PC_DIR}/shim
  ${PS2_REGISTERS}
  ${TYRA_DIR}/audsrv/ee/include
  ${ENGINE_DIR}/inc)
# ps2sdk last, so the shims, the console's own headers and TyraX's audsrv win.
foreach(_d ${PS2SDK_INCLUDE_DIRS})
  target_compile_options(tyra_ps3 PUBLIC "SHELL:-idirafter ${_d}")
endforeach()
# Dots a side of the sun's shadow maps in the modern look; 2048 as on the PC.
# Simpler shapes for things far away (pc_modern_simpler.hpp), as on the PC.
target_sources(tyra_ps3 PRIVATE ${TYRAX_DIR}/vendor/meshoptimizer/src/simplifier.cpp ${TYRAX_DIR}/vendor/meshoptimizer/src/allocator.cpp)
target_include_directories(tyra_ps3 PRIVATE ${TYRAX_DIR}/vendor/meshoptimizer/src)
set(TYRA_PS3_MODERN_SHADOWS 2048 CACHE STRING "Size of the modern look's shadow maps")
set_source_files_properties(src/ps3_modern.cpp PROPERTIES
  COMPILE_DEFINITIONS TYRA_PS3_MODERN_SHADOWS=${TYRA_PS3_MODERN_SHADOWS})
target_include_directories(tyra_ps3 PRIVATE ${PC_DIR}/src ${TYRAX_DIR}/vendor/stb
  ${CMAKE_CURRENT_BINARY_DIR}/modern)
target_compile_options(tyra_ps3 PUBLIC -fpermissive -w
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/shim/ps3_compat.h")
target_link_libraries(tyra_ps3 PUBLIC ps3_gpu ps3_png)
# The program's own path, read before the game's main (src/ps3_system.cpp), and
# exceptions in more than one thread at a time (src/ps3_threads.cpp). Large
# pieces of memory get pages of their own (src/ps3_large.cpp).
target_link_options(tyra_ps3 INTERFACE -Wl,--wrap=main -Wl,--wrap=_Unwind_Find_FDE
  -Wl,--wrap=_vfprintf_r -Wl,--wrap=_svfprintf_r -Wl,--wrap=_vfiprintf_r -Wl,--wrap=_svfiprintf_r -Wl,--wrap=vfprintf
  -Wl,--wrap=malloc -Wl,--wrap=free -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=memalign)

# --- samples: the PC target's hello, unchanged ---
add_executable(omni-ps3-hello ${PC_DIR}/samples/hello/src/main.cpp)
target_link_libraries(omni-ps3-hello PRIVATE tyra_ps3)
ps3_program(omni-ps3-hello ${PC_DIR}/samples/hello/res)

# --- samples/threads: checks of std::thread and std::filesystem, no picture ---
add_executable(omni-ps3-threads samples/threads/main.cpp)
target_link_libraries(omni-ps3-threads PRIVATE tyra_ps3)
ps3_program(omni-ps3-threads "")

# --- tests/sound: the checks of a Modern game's mixer, no picture ---
add_executable(omni-ps3-test-sound ${PC_DIR}/tests/sound.cpp)
target_include_directories(omni-ps3-test-sound PRIVATE ${PC_DIR}/src)
target_link_libraries(omni-ps3-test-sound PRIVATE tyra_ps3)
ps3_program(omni-ps3-test-sound "")

# --- samples/wander: the PC target's walk through a small valley, unchanged,
# in the modern look (src/ps3_modern.cpp). shim/GLFW stands in for the PC's
# window library. hero.glb beside the program is who walks. ---
add_executable(omni-ps3-wander ${PC_DIR}/samples/wander/main.cpp samples/wander/ps3.cpp)
target_include_directories(omni-ps3-wander PRIVATE ${PC_DIR}/src ${TYRAX_DIR}/vendor/stb ${TYRAX_DIR}/vendor/cgltf
  ${CMAKE_CURRENT_SOURCE_DIR}/samples/wander)
target_link_libraries(omni-ps3-wander PRIVATE tyra_ps3)
ps3_program(omni-ps3-wander "")

# --- a program kept elsewhere, as on PC (TYRA_PC_APP, docs/pc-target.md): its
# CMakeLists.txt is read here and links tyra_pc, which is the PS3's engine.
set(TYRA_PS3_APP "" CACHE PATH "A folder with a CMakeLists.txt to build against the engine")
if(TYRA_PS3_APP)
  add_library(tyra_pc ALIAS tyra_ps3)
  # A program reaches its constants and globals through a table of 64 KB. One as
  # large as this may be overflows it, and with several tables the C library's
  # calls end up with the wrong one: each file of the program keeps its own
  # behind a single entry instead.
  set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -mminimal-toc")
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -mminimal-toc")
  add_subdirectory(${TYRA_PS3_APP} ${CMAKE_BINARY_DIR}/app)
endif()

# --- a game the editor generated (as on PC and Xbox) ---
# Build it in the editor (or with --build) first: that bakes bin/.
set(TYRA_PS3_GAME "" CACHE PATH "A TyraX project to build for the PS3")
option(TYRA_PS3_GAME_FILES "Copy the project's bin/ beside the program (tools/ps3/build.sh does it itself)" ON)
if(TYRA_PS3_GAME)
  file(GLOB_RECURSE GAME_SOURCES ${TYRA_PS3_GAME}/src/*.cpp)
  list(FILTER GAME_SOURCES EXCLUDE REGEX "/src/vu0?/")
  # Its own jobs for the PS2's IOP (docs/iop-compute.md) run on an SPU: the same
  # calls, in the game's own namespace.
  set(_txiop ${TYRA_PS3_GAME}/inc/txiop.gen.hpp)
  if(EXISTS ${TYRA_PS3_GAME}/iop/user_jobs.c AND EXISTS ${_txiop})
    file(STRINGS ${_txiop} _space REGEX "^namespace [A-Za-z0-9_]+ {")
    list(GET _space 0 _space)
    string(REGEX REPLACE "^namespace ([A-Za-z0-9_]+) {.*" "\\1" OWN_JOBS_SPACE "${_space}")
    configure_file(src/ps3_own_jobs.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/ps3_own_jobs.cpp @ONLY)
    list(FILTER GAME_SOURCES EXCLUDE REGEX "/txiop\\.gen\\.cpp$")
    list(APPEND GAME_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/ps3_own_jobs.cpp)
  endif()
  # And its kernels for the PS2's VU0 (docs/vu-authoring.md): a large number of
  # elements is shared among the SPUs.
  if(VU0_NAMES)
    list(APPEND GAME_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/ps3_vu0_jobs.cpp)
  endif()
  add_executable(omni-ps3-game ${GAME_SOURCES})
  target_include_directories(omni-ps3-game PRIVATE ${TYRA_PS3_GAME}/inc ${TYRA_PS3_GAME}/src)
  target_link_libraries(omni-ps3-game PRIVATE tyra_ps3)
  if(TYRA_PS3_GAME_FILES)
    ps3_program(omni-ps3-game ${TYRA_PS3_GAME}/bin)
  else()
    ps3_program(omni-ps3-game "")
  endif()
endif()
