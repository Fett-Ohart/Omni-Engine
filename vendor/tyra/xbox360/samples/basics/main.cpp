/*
# TyraX Xbox 360 target - what a game needs before its first picture, one check
# after another: start-up order, threads, exceptions in two threads at once,
# files, the stack, printf and the controller. Each line says PASS or FAIL.
# Licensed under Apache License 2.0
*/

#include <unistd.h>

#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "xsdk/kernel.h"

namespace {

int failed = 0;
void check(const char* name, bool ok) {
  std::printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
  std::fflush(stdout);
  failed += !ok;
}

// Built before main, and it already prints.
struct Early {
  std::string text = "made before main";
  Early() { std::cout << "early: " << text << std::endl; }
} early;

thread_local int own = 7;

int throwing(int rounds) {
  int caught = 0;
  for (int i = 0; i < rounds; i++) {
    try {
      throw std::runtime_error("as asked");
    } catch (const std::exception& e) {
      caught += std::strcmp(e.what(), "as asked") == 0;
    }
  }
  return caught;
}

int deep(int left) {
  volatile char room[1024];
  room[0] = static_cast<char>(left);
  return left ? deep(left - 1) + (room[0] == static_cast<char>(left)) : 0;
}

}  // namespace

int main(int argc, char** argv) {
  std::printf("argc %d, argv[0] %s\n", argc, argc ? argv[0] : "none");
  check("objects are built before main", early.text.size() == 16);
  char text[32];
  std::snprintf(text, sizeof(text), "%zu %.2f %lld", sizeof(text), 1.5,
                1LL << 40);
  check("printf knows %zu, %f and %lld",
        !std::strcmp(text, "32 1.50 1099511627776"));

  std::mutex m;
  std::condition_variable cv;
  int counted = 0;
  std::vector<std::thread> threads;
  for (int t = 0; t < 4; t++)
    threads.emplace_back([&] {
      own = t;
      for (int i = 0; i < 10000; i++) {
        const std::lock_guard<std::mutex> lock(m);
        counted++;
      }
      cv.notify_one();
    });
  {
    std::unique_lock<std::mutex> lock(m);
    cv.wait(lock, [&] { return counted == 40000; });
  }
  for (auto& t : threads) t.join();
  check("four threads share a mutex", counted == 40000);
  check("thread_local is each thread's own", own == 7);

  std::atomic<int> caught{0};
  std::thread a([&] { caught += throwing(500); });
  std::thread b([&] { caught += throwing(500); });
  a.join();
  b.join();
  check("exceptions in two threads at once", caught == 1000);

  char here[256] = "";
  check("there is a current folder", getcwd(here, sizeof(here)) != nullptr);
  std::printf("folder %s\n", here);
  std::string line;
  std::ifstream file(std::string(here) + "hello.txt");
  std::getline(file, line);
  check("a file beside the program", line == "Omni reads its files.");
  check("700 KB of stack", deep(700) == 700);

  INPUT_STATE pad;
  std::memset(&pad, 0, sizeof(pad));
  const uint32_t said = XamInputGetState(0, 0, &pad);
  std::printf("controller: %u\n", static_cast<unsigned>(said));
  std::printf("%d failed\n", failed);
  return failed;
}
