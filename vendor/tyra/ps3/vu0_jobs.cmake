# The programs a game wrote for the PS2's VU0 and VU1 (docs/vu-authoring.md, "On other
# systems"): which there are, and two short files that name them, one for the
# SPUs' program and one for the game.
set(VU0_NAMES)
set(VU0_SOURCES)
file(GLOB _made CONFIGURE_DEPENDS ${TYRA_PS3_GAME}/src/gen/vu*.cpp)
foreach(_s ${_made})
  file(STRINGS ${_s} _lines REGEX "^void [A-Za-z0-9_]+_Body\\(Reg\\* memory\\)")
  foreach(_line ${_lines})
    string(REGEX REPLACE "^void ([A-Za-z0-9_]+)_Body.*" "\\1" _name "${_line}")
    list(APPEND VU0_NAMES ${_name})
  endforeach()
  if(_lines)
    list(APPEND VU0_SOURCES ${_s})
  endif()
endforeach()
set(VU0_DECLARED "")
set(VU0_BODIES "")
set(VU0_QUOTED "")
foreach(_name ${VU0_NAMES})
  string(APPEND VU0_DECLARED "void ${_name}_Body(Reg* memory);\n")
  string(APPEND VU0_BODIES "Tyra::Vu0::${_name}_Body, ")
  string(APPEND VU0_QUOTED "\"${_name}\", ")
endforeach()
if(VU0_NAMES)
  file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/vu0_bodies.cpp @ONLY CONTENT
"// Made by vu0_jobs.cmake.
#include \"platform/vu0_elsewhere.hpp\"
namespace Tyra {
namespace Vu0 {
@VU0_DECLARED@}
}
extern \"C\" {
extern const Tyra::Vu0::Body vu0Bodies[];
const Tyra::Vu0::Body vu0Bodies[] = {@VU0_BODIES@};
}
")
  configure_file(src/ps3_vu0_jobs.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/ps3_vu0_jobs.cpp @ONLY)
endif()
