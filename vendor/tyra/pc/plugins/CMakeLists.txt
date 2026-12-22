# Plugins for the PC game (docs/plugins-for-games.md): omni_plugins, which knows
# nothing of the engine, its test, and omni_plugins_into(<game target> <project>).
# Read by ../CMakeLists.txt when vendor/lua is there; also builds by itself:
#   cmake -S vendor/tyra/pc/plugins -B build-plugins && cmake --build build-plugins
#   ctest --test-dir build-plugins
cmake_minimum_required(VERSION 3.16)
project(omni_plugins CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

get_filename_component(_root ${CMAKE_CURRENT_SOURCE_DIR}/../../../.. ABSOLUTE)
set(_lua ${_root}/vendor/lua)
if(NOT EXISTS ${_lua}/lua.h)
  message(FATAL_ERROR "vendor/lua is missing: run setup.sh (Windows: setup.ps1)")
endif()

set(_files)
# Only what a script may use: no files, no system, no loading of libraries.
foreach(_f lapi lauxlib lbaselib lcode lctype ldebug ldo ldump lfunc lgc llex lmathlib lmem lobject lopcodes lparser
           lstate lstring lstrlib ltable ltablib ltm lundump lutf8lib lvm lzio)
  list(APPEND _files ${_lua}/${_f}.c)
endforeach()
# As C++, so an error in a script unwinds like any other exception.
set_source_files_properties(${_files} PROPERTIES LANGUAGE CXX)
add_library(omni_lua STATIC ${_files})
target_include_directories(omni_lua SYSTEM PUBLIC ${_lua})
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(omni_lua PRIVATE -w)
endif()

# The editor's fonts, as bytes in a header.
set(_fonts "")
foreach(_f plain:Lexend-Regular bold:Lexend-SemiBold)
  string(REPLACE ":" ";" _f ${_f})
  list(GET _f 0 _n)
  list(GET _f 1 _file)
  set(_file ${_root}/resources/fonts/${_file}.ttf)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_file})
  file(READ ${_file} _hex HEX)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _hex "${_hex}")
  string(APPEND _fonts "static const unsigned char plugin_font_${_n}[] = {${_hex}};\n")
endforeach()
file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/plugin_fonts.h CONTENT "${_fonts}")

# cgltf's names are C names, which a namespace doesn't keep apart from those of
# a game that has its own: this copy's are C++.
set(_gltf ${_root}/vendor/cgltf/cgltf.h)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_gltf})
file(READ ${_gltf} _text)
string(REPLACE "extern \"C\"" "extern \"C++\"" _text "${_text}")
file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/omni_cgltf.h CONTENT "${_text}")

# What the editor's Plugins tab reads and writes, read and written by the same code.
add_library(omni_plugins STATIC plugins.cpp script.cpp screen.cpp model.cpp ${_root}/src/gameplugins.cpp ${_root}/src/json.cpp)
target_include_directories(omni_plugins PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${_root}/src
  PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${_root}/vendor/stb)
target_link_libraries(omni_plugins PRIVATE omni_lua)

add_executable(omni-plugins-test EXCLUDE_FROM_ALL tests/plugins_test.cpp)
target_link_libraries(omni-plugins-test PRIVATE omni_plugins)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  set_target_properties(omni-plugins-test PROPERTIES EXCLUDE_FROM_ALL OFF)
  target_compile_options(omni_plugins PRIVATE -Wall -Wextra)
  enable_testing()
  add_test(NAME plugins COMMAND omni-plugins-test ${_root}/examples/plugin-lab/plugins)
endif()

set(OMNI_PLUGINS_DIR ${CMAKE_CURRENT_SOURCE_DIR} CACHE INTERNAL "")
function(omni_plugins_into game project)
  set(_names ${project}/inc/tyrax/names.gen.hpp)
  if(NOT EXISTS ${_names})
    message(STATUS "Plugins: this project was saved by an older editor; open and save it once to use them")
    return()
  endif()
  set(_out ${CMAKE_BINARY_DIR}/plugin-names/omni_names.gen.hpp)
  set(_here ${OMNI_PLUGINS_DIR})
  add_custom_command(OUTPUT ${_out} DEPENDS ${_names} ${_here}/names.cmake
    COMMAND ${CMAKE_COMMAND} -DIN=${_names} -DOUT=${_out} -P ${_here}/names.cmake)
  target_sources(${game} PRIVATE ${_here}/game_link.cpp ${_out})
  target_include_directories(${game} PRIVATE ${CMAKE_BINARY_DIR}/plugin-names)
  target_link_libraries(${game} PRIVATE omni_plugins)
endfunction()
