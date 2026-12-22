/*
# TyraX PS3 target (docs/ps3-target.md) - the EE kernel's threads and
# semaphores on the PS3's own kernel (lv2).
# Licensed under Apache License 2.0
#
# The PC's version (vendor/tyra/pc/src/pc_kernel.cpp) stands on std::thread
# and shared_ptr. Here both would lie: the homebrew GCC has no std::thread,
# and its shared_ptr counts without atomics. lv2's semaphores already count
# the way the EE's do, so each call is one system call and a table lookup.
*/

#include <kernel.h>
#include <sys/sem.h>
#include <sys/thread.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

constexpr int kSemas = 256, kThreads = 32;
// EE threads are given a few KB by the engine; this console's calls need more.
constexpr u64 kStackBytes = 256 * 1024;
constexpr int kPriority = 1000;  // the main thread's is 1001: lower goes first

struct Sema {
  volatile u32 used = 0;
  sys_sem_t id = 0;
};
struct Thread {
  volatile u32 used = 0;
  void (*func)(void*) = nullptr;
  void* argument = nullptr;
  sys_sem_t wake = 0;  // counts WakeupThread, as the EE does
  sys_ppu_thread_t id = 0;
};

Sema semas[kSemas];
Thread threads[kThreads];  // 0 unused, 1 = the main thread
thread_local s32 currentThread = 1;

template <class T, int N>
s32 claim(T (&table)[N], int first) {
  for (int i = first; i < N; i++)
    if (__sync_bool_compare_and_swap(&table[i].used, 0U, 1U)) return i;
  std::printf("TyraX PS3: out of kernel objects\n");
  return -1;
}

bool makeSema(sys_sem_t* id, int count, int max) {
  sys_sem_attr_t a;
  std::memset(&a, 0, sizeof(a));
  a.attr_protocol = SYS_SEM_ATTR_PROTOCOL;
  a.attr_pshared = SYS_SEM_ATTR_PSHARED;
  return sysSemCreate(id, &a, count, max) == 0;
}

Sema* sema(s32 id) {
  return id > 0 && id < kSemas && semas[id].used ? &semas[id] : nullptr;
}
Thread* thread(s32 id) {
  return id > 1 && id < kThreads && threads[id].used ? &threads[id] : nullptr;
}

void enter(void* argument) {
  currentThread = static_cast<s32>(reinterpret_cast<intptr_t>(argument));
  Thread& t = threads[currentThread];
  t.func(t.argument);
  sysThreadExit(0);
}

}  // namespace

extern "C" {

s32 CreateThread(ee_thread_t* t) {
  const s32 id = claim(threads, 2);
  if (id < 0) return -1;
  threads[id].func = reinterpret_cast<void (*)(void*)>(t->func);
  if (!makeSema(&threads[id].wake, 0, 0x7FFFFFFF)) {
    threads[id].used = 0;
    return -1;
  }
  return id;
}

s32 StartThread(s32 id, void* args) {
  Thread* t = thread(id);
  if (!t || !t->func) return -1;
  t->argument = args;
  static char name[] = "tyrax";
  if (sysThreadCreate(&t->id, enter,
                      reinterpret_cast<void*>(static_cast<intptr_t>(id)),
                      kPriority, kStackBytes, 0, name) != 0) {
    std::printf("TyraX PS3: a thread did not start\n");
    return -1;
  }
  return id;
}

s32 DeleteThread(s32 id) {
  if (Thread* t = thread(id)) {
    sysSemDestroy(t->wake);
    t->used = 0;
  }
  return id;
}

s32 TerminateThread(s32 id) { return id; }  // nothing in TyraX kills a thread
void ExitThread(void) { sysThreadExit(0); }
void ExitDeleteThread(void) {
  DeleteThread(currentThread);
  sysThreadExit(0);
}
s32 GetThreadId(void) { return currentThread; }
s32 ChangeThreadPriority(s32 id, s32) { return id; }
s32 RotateThreadReadyQueue(s32) {
  sysThreadYield();
  return 0;
}

s32 SleepThread(void) {
  // The main thread only sleeps for good: an assert's halt, or the game's end.
  Thread* t = thread(currentThread);
  if (!t) std::exit(0);
  sysSemWait(t->wake, 0);
  return currentThread;
}

s32 WakeupThread(s32 id) {
  Thread* t = thread(id);
  if (!t) return -1;
  sysSemPost(t->wake, 1);
  return id;
}

s32 CreateSema(ee_sema_t* s) {
  const s32 id = claim(semas, 1);
  if (id < 0) return -1;
  const int max = s->max_count > 0 ? s->max_count : 0x7FFFFFFF;
  if (!makeSema(&semas[id].id, s->init_count, max)) {
    semas[id].used = 0;
    return -1;
  }
  return id;
}

s32 DeleteSema(s32 id) {
  if (Sema* s = sema(id)) {
    sysSemDestroy(s->id);
    s->used = 0;
  }
  return id;
}

s32 SignalSema(s32 id) {
  Sema* s = sema(id);
  if (!s) return -1;
  sysSemPost(s->id, 1);  // refused at the maximum, as the EE leaves it there
  return id;
}
s32 iSignalSema(s32 id) { return SignalSema(id); }

s32 WaitSema(s32 id) {
  Sema* s = sema(id);
  return s && sysSemWait(s->id, 0) == 0 ? id : -1;
}

s32 PollSema(s32 id) {
  Sema* s = sema(id);
  return s && sysSemTryWait(s->id) == 0 ? id : -1;
}
s32 iPollSema(s32 id) { return PollSema(id); }

}  // extern "C"
