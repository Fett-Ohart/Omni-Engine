/*
 * A few threads that share out many small jobs, and sleep in between. Whoever
 * asks works along, and gets on when all of it is done. Part of
 * pc_modern_vk.cpp.
 * Licensed under Apache License 2.0
 */
#pragma once

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace Tyra {
namespace Platform {
namespace Modern {

class Crew {
 public:
  // Not all the cores there are: the sound and the driver need some too.
  explicit Crew(int most = 5) {
    const int have = static_cast<int>(std::thread::hardware_concurrency()) - 1;
    for (int k = 0; k < std::clamp(have, 0, most); k++) hands.emplace_back([this] { wait(); });
  }
  ~Crew() {
    {
      const std::lock_guard<std::mutex> l(door);
      over = true;
    }
    bell.notify_all();
    for (std::thread& t : hands) t.join();
  }
  Crew(const Crew&) = delete;
  Crew& operator=(const Crew&) = delete;

  /** Calls job(0) to job(count - 1), in any order and `share` at a time. */
  void work(size_t count, size_t share, const std::function<void(size_t)>& job) {
    {
      const std::lock_guard<std::mutex> l(door);
      what = &job, many = count, part = std::max<size_t>(share, 1), next = 0, round++, busy = hands.size();
    }
    bell.notify_all();
    some();
    std::unique_lock<std::mutex> l(door);
    done.wait(l, [&] { return busy == 0; });
  }

 private:
  void some() {
    for (size_t from; (from = next.fetch_add(part)) < many;)
      for (size_t k = from; k < std::min(from + part, many); k++) (*what)(k);
  }
  void wait() {
    unsigned seen = 0;
    std::unique_lock<std::mutex> l(door);
    while (true) {
      bell.wait(l, [&] { return over || round != seen; });
      if (over) return;
      seen = round;
      l.unlock();
      some();
      l.lock();
      if (--busy == 0) done.notify_one();
    }
  }

  std::vector<std::thread> hands;
  std::mutex door;
  std::condition_variable bell, done;
  const std::function<void(size_t)>* what = nullptr;
  std::atomic<size_t> next{0};
  size_t many = 0, part = 1, busy = 0;
  unsigned round = 0;
  bool over = false;
};

}  // namespace Modern
}  // namespace Platform
}  // namespace Tyra
