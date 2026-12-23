/*
# TyraX - the PS2's hardware registers, by address.
# Licensed under Apache License 2.0
#
# The PC and Xbox builds map plain memory at the PS2's own addresses, so a bare
# address works there. On a PS3 (docs/ps3-target.md) the program itself sits
# there, and each address becomes a place in an ordinary array.
*/

#pragma once

#include <tamtypes.h>

#if defined(TYRA_PS3) || defined(TYRA_XBOX360)
/** [0x10000000, 0x11000000, 0x12000000, 0x70000000][low 16 bits] */
extern "C" unsigned char tyraPs3Registers[4][0x10000];
#define TYRA_HW_REGISTER(address)                                             \
  reinterpret_cast<volatile u32*>(                                            \
      &tyraPs3Registers[((address) >> 24) == 0x70 ? 3 : ((address) >> 24) & 3] \
                       [(address)&0xFFFF])
#else
#define TYRA_HW_REGISTER(address) reinterpret_cast<volatile u32*>(address)
#endif
