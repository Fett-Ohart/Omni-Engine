// TyraX Xbox 360 target: the engine asks for <syslimits.h> by name.
#pragma once
#include <limits.h>
#ifndef PATH_MAX
#define PATH_MAX 1024
#endif
#ifndef NAME_MAX
#define NAME_MAX 255
#endif
