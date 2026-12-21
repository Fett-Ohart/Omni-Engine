/*
# ______       ____   ___
#   |     \/   ____| |___|
#   |     |   |   \  |   |
#-----------------------------------------------------------------------
# Copyright 2026, tyra - https://github.com/h4570/tyrav2
# Licensed under Apache License 2.0
*/

// Fast memcpy / memmove / memset for the Xbox build.
//
// nxdk's C library (PDCLib) copies and fills one byte at a time. The
// engine moves whole display lists and vertex buffers with these calls
// every frame, so on a 733 MHz Pentium III (and far worse in xemu, which
// translates each byte step) that alone can eat the frame. These versions
// move four bytes per step with `rep movsd` / `rep stosd`, which the P6
// core runs at full bus speed. Because this object is always linked
// before pdclib.lib, the linker takes these and never pulls PDCLib's.

#include <cstddef>
#include <cstdint>

extern "C" {

void* memcpy(void* dst, const void* src, size_t n) {
  void* ret = dst;
  size_t words = n >> 2;
  size_t rest = n & 3;
  __asm__ volatile("rep movsl\n\t"
                   "movl %[rest], %%ecx\n\t"
                   "rep movsb"
                   : "+D"(dst), "+S"(src), "+c"(words)
                   : [rest] "r"(rest)
                   : "memory");
  return ret;
}

void* memmove(void* dst, const void* src, size_t n) {
  auto d = reinterpret_cast<uintptr_t>(dst);
  auto s = reinterpret_cast<uintptr_t>(src);
  if (d <= s || d >= s + n) return memcpy(dst, src, n);
  // Overlap with the destination after the source: copy backwards.
  void* ret = dst;
  dst = reinterpret_cast<char*>(dst) + n - 1;
  src = reinterpret_cast<const char*>(src) + n - 1;
  __asm__ volatile("std\n\t"
                   "rep movsb\n\t"
                   "cld"
                   : "+D"(dst), "+S"(src), "+c"(n)
                   :
                   : "memory");
  return ret;
}

void* memset(void* dst, int c, size_t n) {
  void* ret = dst;
  uint32_t v = static_cast<uint8_t>(c) * 0x01010101U;
  size_t words = n >> 2;
  size_t rest = n & 3;
  __asm__ volatile("rep stosl\n\t"
                   "movl %[rest], %%ecx\n\t"
                   "rep stosb"
                   : "+D"(dst), "+c"(words)
                   : "a"(v), [rest] "r"(rest)
                   : "memory");
  return ret;
}

}  // extern "C"

// Keep this object in the link even when nothing else in it is referenced.
extern "C" int tyraXboxMemOpsLinked = 1;
