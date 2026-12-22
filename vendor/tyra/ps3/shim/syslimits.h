// TyraX PS3 target: PATH_MAX and NAME_MAX for the engine, which asks for
// <syslimits.h> by name; the kit's newlib has only the first.
#pragma once
#include <limits.h>
#ifndef PATH_MAX
#define PATH_MAX 1024
#endif
#ifndef NAME_MAX
#define NAME_MAX 255
#endif
