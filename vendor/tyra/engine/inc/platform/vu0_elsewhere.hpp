/*
# TyraX - a project's programs for VU0 and VU1 away from the PS2
# (docs/vu-authoring.md, "On other systems").
# Licensed under Apache License 2.0
#
# The generator (src/vugen.cpp) writes every VU0 kernel twice: as a microprogram
# and as a C++ function made of the pieces below, one line for each instruction.
# So it does with what a VU1 script or stage list does to a corner; that function
# runs over a mesh before the graphics card gets it (StaPipLook). A PC, an Xbox
# and an Xbox 360 run them where they are called. A PS3 gives large batches to
# its SPUs, which compile the same function: this file is for them too and needs
# nothing else of the engine.
*/

#pragma once

#include <math.h>
#include <stdint.h>
#if defined(__SSE__)
#include <xmmintrin.h>
#elif !defined(__SPU__) && !defined(__powerpc__)
#include <fenv.h>
#endif

namespace Tyra {
namespace Vu0 {

/** A register, and a quadword of the 256 in VU0's data memory: x, y, z, w.
 * Integers (ftoi) stay in it as they are. */
typedef float Reg __attribute__((vector_size(16)));
typedef int32_t Bits __attribute__((vector_size(16)));
constexpr int kQuads = 256;
constexpr float kMost = 3.40282347e38F;

/** What `mask` names (1 x, 2 y, 4 z, 8 w) comes from `with`. */
template <int mask>
inline void put(Reg& to, const Reg& with) {
  if (mask == 15) {
    to = with;
    return;
  }
  const Bits m = {mask & 1 ? -1 : 0, mask & 2 ? -1 : 0, mask & 4 ? -1 : 0, mask & 8 ? -1 : 0};
  to = (Reg)(((Bits)with & m) | ((Bits)to & ~m));
}
inline Reg all(float f) { return Reg{f, f, f, f}; }
/** One field in every place, as `add.xyz a, b, c[w]` reads c. */
template <int field>
inline Reg one(const Reg& r) {
  return all(r[field]);
}
inline Reg turned(const Reg& r) { return Reg{r[1], r[2], r[3], r[0]}; }  // mr32
inline Reg least(const Reg& a, const Reg& b) {
  const Bits m = (Bits)(a < b);
  return (Reg)(((Bits)a & m) | ((Bits)b & ~m));
}
inline Reg largest(const Reg& a, const Reg& b) {
  const Bits m = (Bits)(a > b);
  return (Reg)(((Bits)a & m) | ((Bits)b & ~m));
}
inline Reg positive(const Reg& a) {
  const Bits m = {0x7FFFFFFF, 0x7FFFFFFF, 0x7FFFFFFF, 0x7FFFFFFF};
  return (Reg)((Bits)a & m);
}
/** Towards zero, and the ends of the range where a number is past them. */
inline int32_t whole(float f) { return f >= 2147483648.0F ? 0x7FFFFFFF : f <= -2147483648.0F ? -0x7FFFFFFF - 1 : static_cast<int32_t>(f); }
inline Reg toWhole(const Reg& r, float times = 1) {
  const Bits b = {whole(r[0] * times), whole(r[1] * times), whole(r[2] * times), whole(r[3] * times)};
  return (Reg)b;
}
inline Reg fromWhole(const Reg& r) {
  const Bits b = (Bits)r;
  return Reg{static_cast<float>(b[0]), static_cast<float>(b[1]), static_cast<float>(b[2]), static_cast<float>(b[3])};
}

// The VU has no infinity: a division by nothing gives the largest number.
inline float divide(float a, float b) { return b != 0.0F ? a / b : (a < 0.0F) != (b < 0.0F) ? -kMost : kMost; }
inline float root(float a) { return sqrtf(fabsf(a)); }
inline float overRoot(float a, float b) { return b != 0.0F ? a / root(b) : a < 0.0F ? -kMost : kMost; }

// The whole-number registers hold 16 bits.
inline int32_t small(int32_t v) { return static_cast<int16_t>(v & 0xFFFF); }
inline int32_t field(const Reg& r, int at) {
  const Bits b = (Bits)r;
  return small(b[at]);
}
inline void setField(Reg& r, int at, int32_t v) {
  Bits b = (Bits)r;
  b[at] = v & 0xFFFF, r = (Reg)b;
}
inline Reg spread(int32_t v) { return (Reg)Bits{v, v, v, v}; }  // mfir
inline Reg& at(Reg* memory, int32_t address) { return memory[address & (kQuads - 1)]; }

/** Six bits for each clipw, the last four of them. */
inline uint32_t clip(uint32_t before, const Reg& a, float w) {
  uint32_t bits = 0;
  w = fabsf(w);
  for (int f = 0; f < 3; f++) bits |= (a[f] > w ? 1U << (f * 2) : 0U) | (a[f] < -w ? 2U << (f * 2) : 0U);
  return (before << 6 | bits) & 0xFFFFFF;
}

using Body = void (*)(Reg* memory);

/** The VU cuts the digits it has no room for instead of rounding, and a kernel's
 * sine relies on it (Vu::sineApprox in src/vugen.cpp). While one of these is
 * there this processor does the same. An SPU always does. */
struct Cutting {
#if defined(__SPU__)
  Cutting() {}
#elif defined(__SSE__)
  Cutting() : before(_mm_getcsr()) { _mm_setcsr(before | 0x6000U); }
  ~Cutting() { _mm_setcsr(before); }
  unsigned before;
#elif defined(__powerpc__)
  Cutting() { asm volatile("mtfsb0 30\n\tmtfsb1 31" ::: "memory"); }
  ~Cutting() { asm volatile("mtfsb0 30\n\tmtfsb0 31" ::: "memory"); }
#else
  Cutting() : before(fegetround()) { fesetround(FE_TOWARDZERO); }
  ~Cutting() { fesetround(before); }
  int before;
#endif
};

/** Where a kernel keeps what: quadwords in VU0's memory. `most` elements at
 * once, each of `wide` quadwords. */
struct Layout {
  int control, params, in, out, most, wide = 1;
};

/** One call of the microprogram: at most `layout.most` elements. */
inline void call(Body body, Reg* memory, const Layout& l, const float* params, const float* time, const Reg* in, Reg* out, int count) {
  for (int k = 0; k < 4; k++) memory[l.params][k] = params[k], memory[l.params + 1][k] = time[k];
  for (int k = 0; k < count * l.wide; k++) memory[l.in + k] = in[k];
  memory[l.control] = (Reg)Bits{count, 0, 0, 0};
  body(memory);
  for (int k = 0; k < count * l.wide; k++) out[k] = memory[l.out + k];
}

/** Set by a system with processors of its own for this (a PS3's SPUs,
 * ps3/src/ps3_vu0_jobs.cpp.in). False: do it here. */
using Helpers = bool (*)(const char* name, const Layout&, const float* params, const float* time, const Reg* in, Reg* out, int count);
inline Helpers& helpers() {
  static Helpers h = nullptr;
  return h;
}

/** Any number of elements. Waits until all are done. */
inline void run(const char* name, Body body, const Layout& l, const float* params, const float* time, const void* in, void* out, int count) {
  const Reg* from = static_cast<const Reg*>(in);
  Reg* to = static_cast<Reg*>(out);
  if (count <= 0 || (helpers() && helpers()(name, l, params, time, from, to, count))) return;
  const Cutting likeAVu;
  static Reg memory[kQuads];  // it lasts from call to call, as VU0's does
  for (int k = 0; k < count; k += l.most) call(body, memory, l, params, time, from + k * l.wide, to + k * l.wide, count - k < l.most ? count - k : l.most);
}

/** What a project's own VU1 program does to a mesh's corners, a function for
 * each place it can do something at. A corner is four quadwords: position,
 * colour, texture place, normal. */
struct Look {
  enum Place { Object, Clip, Ndc, Colour, Texture, kPlaces };
  struct Part {
    const char* name;
    Body body;
  } at[kPlaces];
};
constexpr Layout kCorners = {0, 1, 8, 104, 24, 4};

}  // namespace Vu0
}  // namespace Tyra
