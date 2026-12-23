/*
# TyraX PS3 target - large pieces of memory get pages of their own
# (docs/ps3-target.md, "Memory").
# Licensed under Apache License 2.0
#
# The C library keeps one heap. In a game that streams, pieces of many megabytes
# come and go between small ones that stay, until 20 MB are free but no 5 MB in a
# row. So whatever takes 512 KB or more is asked of the system directly, in steps
# of 64 KB, or of a megabyte for the graphics chip, and goes back whole. The
# linker sends malloc and its relatives here (engine.cmake); what the C library
# asks for itself stays in its heap, and free() takes both kinds. If the system
# has nothing left, the heap is tried.
*/
#include <errno.h>
#include <malloc.h>
#include <string.h>
#include <sys/memory.h>
#include <sys/systime.h>

#include <atomic>

#include "ps3_large.hpp"

extern "C" {
void* __real_malloc(size_t);
void __real_free(void*);
void* __real_realloc(void*, size_t);
void* __real_calloc(size_t, size_t);
void* __real_memalign(size_t, size_t);
}

namespace {

constexpr size_t kLarge = 512 * 1024, kPage = 64 * 1024, kMegabyte = 1024 * 1024;
constexpr unsigned kMost = 1024;  // pieces at once, a power of two
struct Piece {
  u32 at, bytes;  // at: 0 = never used, 1 = given back
};
Piece pieces[kMost];
unsigned many = 0;
std::atomic<u32> held{0};
alignas(128) std::atomic<int> taken{0};  // alone on its line: others spin on theirs

// The one inside may be a thread that has to wait for us: never spin.
struct Hold {
  Hold() {
    while (taken.exchange(1, std::memory_order_acquire)) sysUsleep(30);
  }
  ~Hold() { taken.store(0, std::memory_order_release); }
};
unsigned placeOf(u32 at) { return (at >> 16) * 2654435761U >> 22; }
static_assert(kMost == 1U << 10);

/** `page`: 64 KB or a megabyte, and it starts on one. */
void* large(size_t bytes, size_t page = kPage) {
  const size_t whole = (bytes + page - 1) & ~(page - 1);
  if (whole < bytes || whole > 0x40000000U) return nullptr;
  Hold h;
  if (many >= kMost * 3 / 4) return nullptr;
  sys_mem_addr_t at = 0;
  if (sysMemoryAllocate(whole, page == kPage ? SYS_MEMORY_PAGE_SIZE_64K : SYS_MEMORY_PAGE_SIZE_1M, &at) || !at) return nullptr;
  unsigned k = placeOf(at);
  while (pieces[k].at > 1) k = (k + 1) & (kMost - 1);
  pieces[k] = {at, static_cast<u32>(whole)}, many++, held += static_cast<u32>(whole);
  return reinterpret_cast<void*>(static_cast<u64>(at));
}
/** Ours? Then its size, and with `give` it goes back to the system. */
size_t find(const void* p, bool give) {
  const u64 at = reinterpret_cast<u64>(p);
  if (!at || at & (kPage - 1) || at >> 32) return 0;
  Hold h;
  unsigned k = placeOf(static_cast<u32>(at));
  for (unsigned tries = 0; tries < kMost && pieces[k].at; tries++, k = (k + 1) & (kMost - 1)) {
    if (pieces[k].at != at) continue;
    const size_t bytes = pieces[k].bytes;
    if (give) {
      sysMemoryFree(static_cast<u32>(at));
      held -= static_cast<u32>(bytes), many--;
      pieces[k].at = pieces[(k + 1) & (kMost - 1)].at ? 1 : 0;
    }
    return bytes;
  }
  return 0;
}

}  // namespace

size_t TyraPs3::largeBytes() { return held; }

extern "C" {

void* __wrap_malloc(size_t n) {
  if (n >= kLarge)
    if (void* p = large(n)) return p;
  return __real_malloc(n);
}
void __wrap_free(void* p) {
  if (!find(p, true)) __real_free(p);
}
void* __wrap_calloc(size_t many, size_t each) {
  size_t n = 0;
  if (__builtin_mul_overflow(many, each, &n)) return errno = ENOMEM, nullptr;
  if (n >= kLarge)
    if (void* p = large(n)) return memset(p, 0, n);
  return __real_calloc(many, each);
}
void* __wrap_memalign(size_t step, size_t n) {
  if (n >= kLarge && step <= kPage)
    if (void* p = large(n)) return p;
  // What the graphics chip reads. In the heap it would leave holes on both sides.
  if (step == kMegabyte && !(n & (kMegabyte - 1)))
    if (void* p = large(n, kMegabyte)) return p;
  return __real_memalign(step, n);
}
void* __wrap_realloc(void* p, size_t n) {
  const size_t had = find(p, false);
  if (!had && (n < kLarge || !p)) return p ? __real_realloc(p, n) : __wrap_malloc(n);
  if (!n) return __wrap_free(p), nullptr;
  if (had >= n && had - n < had / 4 + kPage) return p;
  void* to = __wrap_malloc(n);
  if (!to) return nullptr;
  const size_t old = had ? had : malloc_usable_size(p);
  memcpy(to, p, old < n ? old : n);
  return __wrap_free(p), to;
}

}  // extern "C"
