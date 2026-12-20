/*
# TyraX PC target (docs/pc-target.md) - the EE kernel's threads and
# semaphores on real host threads.
# Licensed under Apache License 2.0
#
# The engine runs a few helper threads (the audio mixer feed, the music
# streamer) and talks to them through semaphores, exactly as on the PS2. Here
# CreateThread/StartThread start a std::thread and the semaphores are counting
# semaphores, so that code runs unchanged.
#
# One difference worth knowing: EE threads are cooperative (a thread runs
# until it blocks), host threads are preemptive. The engine's threads only
# share state through these semaphores, which is what makes that safe.
*/

#include <kernel.h>

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

namespace {

struct Sema {
  std::mutex m;
  std::condition_variable cv;
  int count = 0;
  int max = 0x7FFFFFFF;
};

struct Thread {
  void (*func)(void*) = nullptr;
  // Wakeups requested before the thread slept (WakeupThread is counted).
  std::mutex m;
  std::condition_variable cv;
  int wakeups = 0;
};

std::mutex registryMutex;
std::map<s32, std::shared_ptr<Sema>> semas;
std::map<s32, std::shared_ptr<Thread>> threads;
s32 nextSema = 1, nextThread = 2;  // 1 = the main thread
thread_local s32 currentThread = 1;

std::shared_ptr<Sema> sema(s32 id) {
  std::lock_guard<std::mutex> lock(registryMutex);
  auto it = semas.find(id);
  return it == semas.end() ? nullptr : it->second;
}

std::shared_ptr<Thread> thread(s32 id) {
  std::lock_guard<std::mutex> lock(registryMutex);
  auto& t = threads[id];  // the main thread is created on first use
  if (!t) t = std::make_shared<Thread>();
  return t;
}

struct ThreadExit {};

}  // namespace

extern "C" {

s32 CreateThread(ee_thread_t* t) {
  auto th = std::make_shared<Thread>();
  th->func = reinterpret_cast<void (*)(void*)>(t->func);
  std::lock_guard<std::mutex> lock(registryMutex);
  const s32 id = nextThread++;
  threads[id] = th;
  return id;
}

s32 StartThread(s32 id, void* args) {
  auto th = thread(id);
  if (!th->func) return -1;
  std::thread([id, th, args] {
    currentThread = id;
#if defined(NXDK)
    // nxdk builds without C++ exceptions: ExitThread ends the host thread
    // directly (tyraXboxExitThread, xbox/src/xbox_system.cpp).
    th->func(args);
#else
    try {
      th->func(args);
    } catch (const ThreadExit&) {
    }
#endif
  }).detach();
  return id;
}

s32 DeleteThread(s32 id) {
  std::lock_guard<std::mutex> lock(registryMutex);
  threads.erase(id);
  return id;
}

s32 TerminateThread(s32 id) { return id; }  // nothing in TyraX kills a thread
#if defined(NXDK)
extern "C" void tyraXboxExitThread(void);
void ExitThread(void) { tyraXboxExitThread(); }
void ExitDeleteThread(void) { tyraXboxExitThread(); }
#else
void ExitThread(void) { throw ThreadExit{}; }
void ExitDeleteThread(void) { throw ThreadExit{}; }
#endif
s32 GetThreadId(void) { return currentThread; }
s32 ChangeThreadPriority(s32 id, s32) { return id; }
s32 RotateThreadReadyQueue(s32) {
  std::this_thread::yield();
  return 0;
}

s32 SleepThread(void) {
  // The main thread only sleeps for good: an assert's halt or the end of the
  // game. On a PC that means the program is over.
  if (currentThread == 1) std::exit(0);
  auto th = thread(currentThread);
  std::unique_lock<std::mutex> lock(th->m);
  th->cv.wait(lock, [&] { return th->wakeups > 0; });
  --th->wakeups;
  return currentThread;
}

s32 WakeupThread(s32 id) {
  auto th = thread(id);
  {
    std::lock_guard<std::mutex> lock(th->m);
    ++th->wakeups;
  }
  th->cv.notify_one();
  return id;
}

s32 CreateSema(ee_sema_t* s) {
  auto sm = std::make_shared<Sema>();
  sm->count = s->init_count;
  if (s->max_count > 0) sm->max = s->max_count;
  std::lock_guard<std::mutex> lock(registryMutex);
  const s32 id = nextSema++;
  semas[id] = sm;
  return id;
}

s32 DeleteSema(s32 id) {
  std::lock_guard<std::mutex> lock(registryMutex);
  semas.erase(id);
  return id;
}

s32 SignalSema(s32 id) {
  auto sm = sema(id);
  if (!sm) return -1;
  {
    std::lock_guard<std::mutex> lock(sm->m);
    if (sm->count < sm->max) ++sm->count;
  }
  sm->cv.notify_one();
  return id;
}

s32 iSignalSema(s32 id) { return SignalSema(id); }

s32 WaitSema(s32 id) {
  auto sm = sema(id);
  if (!sm) return -1;
  std::unique_lock<std::mutex> lock(sm->m);
  sm->cv.wait(lock, [&] { return sm->count > 0; });
  --sm->count;
  return id;
}

s32 PollSema(s32 id) {
  auto sm = sema(id);
  if (!sm) return -1;
  std::lock_guard<std::mutex> lock(sm->m);
  if (sm->count <= 0) return -1;
  --sm->count;
  return id;
}

s32 iPollSema(s32 id) { return PollSema(id); }

}  // extern "C"
