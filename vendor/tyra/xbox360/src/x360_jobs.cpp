/*
# TyraX Xbox 360 target - work for the console's other processors: what the
# PS3's SPUs do there (../ps3/src/ps3_spu.hpp) is done here by threads of our
# own, in main memory. TYRA_360_JOBS=0: the main one does it all.
# Licensed under Apache License 2.0
#
# The 360 has three processors with two threads each. The game's own is 0, and
# the sound is on 4 (x360_sound.cpp).
*/

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <thread>

#include "ps3_spu.hpp"
#include "xsdk/thread.h"

namespace TyraPs3 {
namespace Spu {
namespace {

constexpr uint32_t kThreads[] = {2, 3, 5, 1};

std::mutex lock;
std::condition_variable some, less;  // work came; a job is done
std::deque<Job> jobs;
constexpr Kind kOther = static_cast<Kind>(OmniSpu::kKinds - 1);
constexpr Work kCall = static_cast<Work>(OmniSpu::kWorks - 1);
void called(const Job& j) { reinterpret_cast<void (*)(void*)>(static_cast<uintptr_t>(j.a[0]))(reinterpret_cast<void*>(static_cast<uintptr_t>(j.a[1]))); }
void (*doing[OmniSpu::kWorks])(const Job&) = {};
Report since = {};
double held = 0;

Count* countOf(const Job& j) { return reinterpret_cast<Count*>(static_cast<uintptr_t>(j.count)); }
double seconds() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/** Takes the job in front, with `lock` held on both ends. */
void doOne(std::unique_lock<std::mutex>& hold) {
  const Job job = jobs.front();
  jobs.pop_front();
  hold.unlock();
  const double from = seconds();
  doing[job.work](job);
  const double took = seconds() - from;
  hold.lock();
  since.seconds[job.kind] += took, since.jobs[job.kind]++;
  if (!--countOf(job)->left) less.notify_all();
}

void work(uint32_t where) {
  xsdk_thread_move(where);
  std::unique_lock<std::mutex> hold(lock);
  for (;;) {
    some.wait(hold, [] { return !jobs.empty(); });
    doOne(hold);
  }
}

}  // namespace

int count() {
  static const int many = [] {
    const char* wish = std::getenv("TYRA_360_JOBS");
    const int n = wish ? std::clamp(std::atoi(wish), 0, 4) : 4;
    for (int k = 0; k < n; k++) std::thread(work, kThreads[k]).detach();
    return n;
  }();
  return many;
}
bool takes(Kind kind) { return (kind == OmniSpu::kGrass || kind == OmniSpu::kBodies) && count() > 0; }
void does(Work work, void (*job)(const Job&)) { doing[work] = job; }

Batch::Batch() : line(new Count{}) {}
Batch::~Batch() {
  wait(*this);
  delete line;
}
bool Batch::done() const {
  const std::lock_guard<std::mutex> hold(lock);
  return !line->left;
}
Job& blank() {
  static Job job;
  return job;
}
void post(Kind kind, Work work, Batch& batch) {
  Job job = blank();
  job.kind = kind, job.work = work, job.count = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(batch.line));
  const std::lock_guard<std::mutex> hold(lock);
  batch.line->left++;
  jobs.push_back(job);
  some.notify_one();
}
void call(Batch& batch, void (*what)(void*), void* with) {
  if (!count()) return what(with);
  Job job = {};
  job.kind = kOther, job.work = kCall, job.count = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(batch.line));
  job.a[0] = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(what)), job.a[1] = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(with));
  const std::lock_guard<std::mutex> hold(lock);
  doing[kCall] = called;
  batch.line->left++;
  jobs.push_back(job);
  some.notify_one();
}
/** Whoever waits helps. */
void wait(const Batch& batch) {
  std::unique_lock<std::mutex> hold(lock);
  if (!batch.line->left) return;
  const double from = seconds();
  while (batch.line->left) {
    if (!jobs.empty()) doOne(hold);
    else less.wait(hold);
  }
  held += seconds() - from;
}

Report report() {
  const std::lock_guard<std::mutex> hold(lock);
  Report r = since;
  r.held = held;
  since = {}, held = 0;
  return r;
}
void tellReport(unsigned pictures) {
  const Report r = report();
  if (!pictures || !(r.jobs[OmniSpu::kGrass] + r.jobs[OmniSpu::kBodies] + r.jobs[kOther])) return;
  std::printf("TyraX 360: the other processors, each picture: grass %.2f ms in %.1f jobs, bodies %.2f ms in %.1f, the rest %.2f ms in %.1f; the main one waited %.2f ms\n", r.seconds[OmniSpu::kGrass] * 1000 / pictures,
              static_cast<double>(r.jobs[OmniSpu::kGrass]) / pictures, r.seconds[OmniSpu::kBodies] * 1000 / pictures, static_cast<double>(r.jobs[OmniSpu::kBodies]) / pictures,
              r.seconds[kOther] * 1000 / pictures, static_cast<double>(r.jobs[kOther]) / pictures, r.held * 1000 / pictures);
}

}  // namespace Spu
}  // namespace TyraPs3
