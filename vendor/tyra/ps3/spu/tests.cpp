/*
# TyraX PS3 target - a job that only shows that the SPUs work (samples/spu).
# Licensed under Apache License 2.0
*/
#include "kit.h"

namespace OmniSpu {

/** a[0] numbers at a[1] are added up, a[3] times over; the sum goes to a[2]. */
void add(Job& job) {
  static uint32_t numbers[1024] __attribute__((aligned(128)));
  static uint32_t sum[4] __attribute__((aligned(16)));
  sum[0] = 0;
  for (uint32_t again = 0; again < job.a[3]; again++)
    for (uint32_t k = 0; k < job.a[0] / 1024; k++) {
      get(numbers, job.a[1] + k * sizeof(numbers), sizeof(numbers), 2), settle(2);
      vec_uint4 s = spu_splats(0U);
      for (uint32_t q = 0; q < 256; q++) s = spu_add(s, reinterpret_cast<vec_uint4*>(numbers)[q]);
      sum[0] += spu_extract(s, 0) + spu_extract(s, 1) + spu_extract(s, 2) + spu_extract(s, 3);
    }
  put(sum, job.a[2], 16, 2);
}

}  // namespace OmniSpu
