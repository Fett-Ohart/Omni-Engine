// TyraX Xbox 360 target: the PS2's 128-bit number. xsdk's programs are 32-bit
// ones, where GCC has no __int128. The engine copies quadwords around and puts
// them together out of two halves; more than that this does not do.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C++" {  // ps2sdk includes its headers inside extern "C"
struct alignas(16) u128 {
  uint64_t hi, lo;  // the big end first, as in a register

  u128() = default;
  template <typename T>
  constexpr u128(T v)  // NOLINT: a number turns into it by itself
      : hi(static_cast<T>(-1) < static_cast<T>(0) && v < static_cast<T>(0)
               ? ~0ULL
               : 0),
        lo(static_cast<uint64_t>(v)) {}
  constexpr u128(uint64_t h, uint64_t l) : hi(h), lo(l) {}

  template <typename T>
  explicit constexpr operator T() const {
    return static_cast<T>(lo);
  }
  friend constexpr u128 operator|(u128 a, u128 b) {
    return {a.hi | b.hi, a.lo | b.lo};
  }
  friend constexpr u128 operator&(u128 a, u128 b) {
    return {a.hi & b.hi, a.lo & b.lo};
  }
  friend constexpr u128 operator<<(u128 a, int n) {
    return n == 0    ? a
           : n >= 64 ? u128(a.lo << (n - 64), 0)
                     : u128(a.hi << n | a.lo >> (64 - n), a.lo << n);
  }
  friend constexpr u128 operator>>(u128 a, int n) {
    return n == 0    ? a
           : n >= 64 ? u128(0, a.hi >> (n - 64))
                     : u128(a.hi >> n, a.lo >> n | a.hi << (64 - n));
  }
  friend constexpr bool operator==(u128 a, u128 b) {
    return a.hi == b.hi && a.lo == b.lo;
  }
  friend constexpr bool operator!=(u128 a, u128 b) { return !(a == b); }
};
}
#endif
