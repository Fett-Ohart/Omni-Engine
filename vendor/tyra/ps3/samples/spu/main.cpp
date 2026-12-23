/*
 * The SPUs on their own: sums done by the main processor and by the SPUs, then
 * thousands of tiny jobs. Prints what came out and how long it took.
 */
#include <malloc.h>
#include <sys/systime.h>

#include <cstdio>

#include "ps3_spu.hpp"

namespace Spu = TyraPs3::Spu;
using namespace OmniSpu;

int main() {
  std::printf("S %d SPUs\n", Spu::count());
  constexpr u32 kNumbers = 256 * 1024, kJobs = 24, kAgain = 4;
  u32* numbers = static_cast<u32*>(memalign(128, kNumbers * 4));
  u32* sums = static_cast<u32*>(memalign(128, kJobs * 16));
  u32 want = 0;
  for (u32 k = 0; k < kNumbers; k++) numbers[k] = k * 7 + 3, want += numbers[k] * kAgain;
  const auto now = [] { return static_cast<double>(sysGetSystemTime()) / 1000; };

  double from = now();
  u32 wrong = 0;
  for (u32 j = 0; j < kJobs; j++) {
    u32 sum = 0;
    for (u32 a = 0; a < kAgain; a++)
      for (u32 k = 0; k < kNumbers; k++) sum += numbers[k];
    __asm__ volatile("" : : "r"(sum) : "memory");
    wrong += sum != want;
  }
  std::printf("S main processor: %.2f ms, %u wrong\n", now() - from, wrong);

  // Sums, `jobs` of them over `many` numbers each.
  const auto run = [&](u32 jobs, u32 many) {
    Spu::report();
    from = now();
    {
      Spu::Batch batch;
      for (u32 j = 0; j < jobs; j++) {
        Job& job = Spu::blank();
        job.a[0] = many, job.a[1] = Spu::at(numbers), job.a[2] = Spu::at(sums + j % kJobs * 4), job.a[3] = kAgain;
        Spu::post(kTest, kAdd, batch);
      }
      Spu::wait(batch);
    }
    return now() - from;
  };
  if (Spu::count() > 0) {
    const double took = run(kJobs, kNumbers);
    wrong = 0;
    for (u32 j = 0; j < kJobs; j++) wrong += sums[j * 4] != want;
    const Spu::Report r = Spu::report();
    std::printf("S the SPUs: %.2f ms, %u wrong, %u jobs, busy %.0f%%\n", took, wrong, r.jobs[kTest], r.busy * 100);
    std::printf("S 5000 tiny jobs: %.2f us each\n", run(5000, 0) / 5);
  }
  std::printf("S end\n");
  return 0;
}
