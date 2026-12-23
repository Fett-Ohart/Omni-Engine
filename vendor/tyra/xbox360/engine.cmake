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

# --- the engine ---
file(GLOB_RECURSE ENGINE_SOURCES ${ENGINE_DIR}/src/*.cpp)
list(FILTER ENGINE_SOURCES EXCLUDE REGEX "/src/file/disc_map\\.cpp$")
list(FILTER ENGINE_SOURCES EXCLUDE REGEX "/src/renderer/rt/vu0_raytracer\\.cpp$")
file(GLOB PC_SOURCES ${PC_DIR}/src/*.cpp)
list(FILTER PC_SOURCES EXCLUDE REGEX "/pc_(platform|pad|rumble|modern_.*|soak|hw_shadow|.*_vk)\\.cpp$")
add_library(tyra_xbox360 STATIC ${ENGINE_SOURCES} ${PC_SOURCES}
  src/x360_platform.cpp  src/x360_system.cpp src/x360_pad.cpp)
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
target_link_libraries(tyra_xbox360 PUBLIC x360_gpu x360_png)

# --- samples: the PC target's hello, unchanged ---
add_executable(omni-360-hello ${PC_DIR}/samples/hello/src/main.cpp)
target_link_libraries(omni-360-hello PRIVATE tyra_xbox360)
x360_program(omni-360-hello ${PC_DIR}/samples/hello/res)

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
