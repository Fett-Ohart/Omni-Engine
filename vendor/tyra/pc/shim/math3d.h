// PC shim of ps2sdk's math3d.h: just the VECTOR / MATRIX array types.
#pragma once
#include <tamtypes.h>
typedef float VECTOR[4] __attribute__((aligned(16)));
typedef float MATRIX[16] __attribute__((aligned(16)));
