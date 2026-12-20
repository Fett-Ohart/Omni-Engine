// PC shim of ps2sdk's debug.h (the EE text screen). On PC it prints to stdout.
#pragma once
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif
static inline void init_scr(void) {}
#define scr_printf printf
static inline void scr_setXY(int, int) {}
static inline void scr_clear(void) {}
static inline void scr_setbgcolor(unsigned int) {}
static inline void scr_setfontcolor(unsigned int) {}
#ifdef __cplusplus
}
#endif
