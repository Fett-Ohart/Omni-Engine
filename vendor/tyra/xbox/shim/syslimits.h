// Xbox shim of the PS2 toolchain's <syslimits.h> (GCC's): the engine wants
// PATH_MAX and NAME_MAX from it. nxdk's libc has MAX_PATH-sized paths (260).
#pragma once
#include <limits.h>
#ifndef PATH_MAX
#define PATH_MAX 260
#endif
#ifndef NAME_MAX
#define NAME_MAX 255
#endif
