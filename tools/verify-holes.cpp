// Checks vendor/tyra/pc/src/pc_modern_holes.hpp without a window:
//   g++ -std=c++20 -Wall -Wextra -O2 -o /tmp/holes tools/verify-holes.cpp && /tmp/holes
// With "7", "3" or "1" it reads blocks from the input and prints a 0 or 1 for each.
#include "../vendor/tyra/pc/src/pc_modern_holes.hpp"

#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv) {
  using namespace Tyra::Platform::Modern;
  unsigned char b[16] = {};
  if (argc > 1) {
    const int how = std::atoi(argv[1]);
    while (std::fread(b, 1, how == 1 ? 8 : 16, stdin) == (how == 1 ? 8U : 16U)) std::printf("%d\n", holesInPacked(b, 1, how));
    return 0;
  }
  int wrong = 0;
  const auto put = [&](int from, int many, int v) {
    for (int k = 0; k < many; k++) b[(from + k) >> 3] = static_cast<unsigned char>((b[(from + k) >> 3] & ~(1 << ((from + k) & 7))) | (((v >> k) & 1) << ((from + k) & 7)));
  };
  const auto ask = [&](const char* what, int how, bool want) {
    if (holesInPacked(b, 1, how) != want) wrong++, std::printf("wrong: %s\n", what);
    for (unsigned char& c : b) c = 0;
  };
  put(1, 1, 1), ask("BC7 mode 1 has no alpha", 7, false);
  put(6, 1, 1), put(49, 7, 127), put(56, 7, 127), ask("BC7 mode 6, solid", 7, false);
  put(6, 1, 1), put(49, 7, 127), put(56, 7, 0), ask("BC7 mode 6, one end clear", 7, true);
  put(5, 1, 1), put(50, 8, 255), put(58, 8, 255), ask("BC7 mode 5, solid", 7, false);
  put(5, 1, 1), put(6, 2, 1), put(50, 8, 255), put(58, 8, 255), ask("BC7 mode 5, alpha changed places with a dark red", 7, true);
  put(4, 1, 1), put(38, 6, 63), put(44, 6, 63), ask("BC7 mode 4, solid", 7, false);
  put(7, 1, 1), put(74, 20, 0xFFFFF), ask("BC7 mode 7, solid", 7, false);
  ask("BC7, no block at all", 7, true);
  put(0, 16, 0xFFFF), ask("BC3, solid", 3, false);
  put(0, 8, 200), put(8, 8, 255), put(16, 3, 6), ask("BC3, one dot plain clear", 3, true);
  put(0, 16, 9), ask("BC1, the first end above", 1, false);
  put(16, 16, 9), put(32, 2, 3), ask("BC1, one dot clear", 1, true);
  const unsigned char solid[8] = {1, 2, 3, 255, 4, 5, 6, 200}, cut[8] = {1, 2, 3, 255, 4, 5, 6, 90};
  wrong += holesIn(solid, 2) + !holesIn(cut, 2);
  std::printf("wrong %d\n", wrong);
  return wrong ? 1 : 0;
}
