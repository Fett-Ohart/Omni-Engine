/*
# TyraX PS3 target - threads: what libstdc++'s std::thread, std::mutex,
# std::condition_variable, std::future and std::call_once stand on
# (shim/bits/gthr-default.h).
#
# A lock or a condition is one number in the game's own memory. Only somebody
# who has to wait, or to wake a waiter, asks the kernel, and then through one
# of 64 shared pairs of a kernel lock and a kernel condition, picked by the
# number's address. So a lock nobody else wants costs no system call, and
# making and dropping thousands of them uses up nothing of the kernel's.
#
# The PS3's main processor runs two threads at a time. A thread started here
# comes after the main thread when both want the same one.
# Licensed under Apache License 2.0
*/

#include <errno.h>
#include <ppu-lv2.h>
#include <semaphore.h>
#include <sys/cond.h>
#include <sys/mutex.h>
#include <sys/thread.h>
#include <sys/time.h>

#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <future>
#include <mutex>
#include <new>
#include <system_error>
#include <thread>

#include <cxxabi.h>

// Bytes of stack for each std::thread; a game may say otherwise.
extern "C" {
__attribute__((weak)) unsigned tyraPs3ThreadStack = 512 * 1024;
}

namespace {

// --- waiting for a number to change ---

struct Bench {
  sys_mutex_t lock;
  sys_cond_t bell;
  std::atomic<unsigned> waiting;
};

Bench* benches() {
  static Bench all[64];
  static std::atomic<unsigned> ready{0};  // 1: being made, 2: made
  if (ready.load(std::memory_order_acquire) != 2) {
    unsigned none = 0;
    if (ready.compare_exchange_strong(none, 1)) {
      for (Bench& b : all) {
        sys_mutex_attr_t m;
        sysMutexAttrInitialize(m);
        sysMutexCreate(&b.lock, &m);
        sys_cond_attr_t c;
        sysCondAttrInitialize(c);
        c.attr_pshared = SYS_MUTEX_ATTR_NOT_PSHARED;
        sysCondCreate(&b.bell, b.lock, &c);
      }
      ready.store(2, std::memory_order_release);
    } else {
      while (ready.load(std::memory_order_acquire) != 2) sysThreadYield();
    }
  }
  return all;
}

// The first lock is taken before main, with one thread running.
__attribute__((constructor(105))) void makeBenches() { benches(); }

Bench& benchOf(const void* number) {
  const auto at = reinterpret_cast<uintptr_t>(number);
  return benches()[(at >> 2 ^ at >> 9) & 63];
}

unsigned read(unsigned* number) { return __atomic_load_n(number, __ATOMIC_SEQ_CST); }

// Sleeps while the number is `is`; may come back early. False: time is up.
bool sleepWhile(unsigned* number, unsigned is, u64 microseconds = 0) {
  Bench& b = benchOf(number);
  s32 error = 0;
  b.waiting.fetch_add(1);
  sysMutexLock(b.lock, 0);
  if (read(number) == is) error = sysCondWait(b.bell, microseconds);
  sysMutexUnlock(b.lock);
  b.waiting.fetch_sub(1);
  return error == 0;
}

// Others may wait for another number on the same bench, so all look again.
void wake(unsigned* number) {
  Bench& b = benchOf(number);
  if (b.waiting.load() == 0) return;
  sysMutexLock(b.lock, 0);
  sysCondBroadcast(b.bell);
  sysMutexUnlock(b.lock);
}

// --- a lock: 0 free, 1 taken, 2 taken and somebody may be waiting ---

bool tryLock(unsigned* state) {
  unsigned open = 0;
  return __atomic_compare_exchange_n(state, &open, 1, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);
}

void lock(unsigned* state) {
  if (tryLock(state)) return;
  while (__atomic_exchange_n(state, 2, __ATOMIC_ACQUIRE) != 0) sleepWhile(state, 2);
}

// Microseconds from now to a time of day; 0 when it is past.
u64 leftUntil(const __gthread_time_t* until) {
  struct timeval now;
  gettimeofday(&now, nullptr);
  const long long left = (static_cast<long long>(until->tv_sec) - now.tv_sec) * 1000000 +
                         until->tv_nsec / 1000 - now.tv_usec;
  return left > 0 ? static_cast<u64>(left) : 0;
}

bool lockUntil(unsigned* state, const __gthread_time_t* until) {
  if (tryLock(state)) return true;
  while (__atomic_exchange_n(state, 2, __ATOMIC_ACQUIRE) != 0) {
    const u64 left = leftUntil(until);
    if (!left) return false;
    sleepWhile(state, 2, left);
  }
  return true;
}

void unlock(unsigned* state) {
  if (__atomic_exchange_n(state, 0, __ATOMIC_SEQ_CST) == 2) wake(state);
}

// --- something done once: 0 not yet, 1 under way, 2 the same and somebody
// may be waiting, 3 done ---

bool beginOnce(unsigned* state) {
  for (;;) {
    unsigned is = 0;
    if (__atomic_compare_exchange_n(state, &is, 1, false, __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE))
      return true;
    if (is == 3) return false;
    if (is == 1 &&
        !__atomic_compare_exchange_n(state, &is, 2, false, __ATOMIC_SEQ_CST, __ATOMIC_ACQUIRE))
      continue;
    sleepWhile(state, 2);
  }
}

void endOnce(unsigned* state, bool done) {
  if (__atomic_exchange_n(state, done ? 3 : 0, __ATOMIC_SEQ_CST) == 2) wake(state);
}

// --- what a thread leaves to be done when it ends ---

struct Farewell {
  void (*run)(void*);
  void* with;
  Farewell* next;
};
__thread Farewell* farewells;

void sayFarewell() {
  while (Farewell* f = farewells) {
    farewells = f->next;
    f->run(f->with);
    delete f;
  }
}

int leaveBehind(void (*run)(void*), void* with) {
  static unsigned once;
  if (beginOnce(&once)) std::atexit(sayFarewell), endOnce(&once, true);  // the main thread's
  Farewell* f = new (std::nothrow) Farewell{run, with, farewells};
  if (!f) return -1;
  farewells = f;
  return 0;
}

struct Start {
  void* (*run)(void*);
  void* with;
};

void enter(void* p) {
  const Start s = *static_cast<Start*>(p);
  delete static_cast<Start*>(p);
  s.run(s.with);
  sayFarewell();
  sysThreadExit(0);
}

}  // namespace

extern "C" {

int __gthread_create(__gthread_t* thread, void* (*run)(void*), void* with) {
  // One step behind the thread that asks: the frame comes first.
  s32 mine = 1001;
  sys_ppu_thread_t self;
  sysThreadGetId(&self);
  sysThreadGetPriority(self, &mine);
  const s32 priority = mine < 1002 ? 1002 : mine;
  Start* s = new (std::nothrow) Start{run, with};
  if (!s) return ENOMEM;
  sys_ppu_thread_t id = 0;
  static char name[] = "worker";
  if (sysThreadCreate(&id, enter, s, priority, tyraPs3ThreadStack, THREAD_JOINABLE, name) != 0) {
    delete s;
    return EAGAIN;
  }
  *thread = id;
  return 0;
}

int __gthread_join(__gthread_t thread, void** result) {
  u64 code = 0;
  if (result) *result = nullptr;
  return sysThreadJoin(thread, &code) == 0 ? 0 : ESRCH;
}

int __gthread_detach(__gthread_t thread) { return sysThreadDetach(thread) == 0 ? 0 : ESRCH; }

__gthread_t __gthread_self(void) {
  static __thread __gthread_t self;
  if (!self) {
    sys_ppu_thread_t id;
    sysThreadGetId(&id);
    self = id;
  }
  return self;
}

int __gthread_yield(void) {
  sysThreadYield();
  return 0;
}

int __gthread_once(__gthread_once_t* once, void (*run)(void)) {
  if (__atomic_load_n(&once->state, __ATOMIC_ACQUIRE) == 3 || !beginOnce(&once->state)) return 0;
  try {
    run();
  } catch (...) {
    endOnce(&once->state, false);
    throw;
  }
  endOnce(&once->state, true);
  return 0;
}

int __gthread_mutex_lock(__gthread_mutex_t* m) {
  lock(&m->state);
  return 0;
}
int __gthread_mutex_trylock(__gthread_mutex_t* m) { return tryLock(&m->state) ? 0 : EBUSY; }
int __gthread_mutex_unlock(__gthread_mutex_t* m) {
  unlock(&m->state);
  return 0;
}

int __gthread_mutex_timedlock(__gthread_mutex_t* m, const __gthread_time_t* until) {
  return lockUntil(&m->state, until) ? 0 : ETIMEDOUT;
}

// Only the owner can find its own number in `owner`.
int __gthread_recursive_mutex_lock(__gthread_recursive_mutex_t* m) {
  const __gthread_t self = __gthread_self();
  if (__atomic_load_n(&m->owner, __ATOMIC_RELAXED) != self) {
    lock(&m->state);
    __atomic_store_n(&m->owner, self, __ATOMIC_RELAXED);
  }
  ++m->deep;
  return 0;
}
int __gthread_recursive_mutex_trylock(__gthread_recursive_mutex_t* m) {
  const __gthread_t self = __gthread_self();
  if (__atomic_load_n(&m->owner, __ATOMIC_RELAXED) != self) {
    if (!tryLock(&m->state)) return EBUSY;
    __atomic_store_n(&m->owner, self, __ATOMIC_RELAXED);
  }
  ++m->deep;
  return 0;
}
int __gthread_recursive_mutex_timedlock(__gthread_recursive_mutex_t* m,
                                        const __gthread_time_t* until) {
  const __gthread_t self = __gthread_self();
  if (__atomic_load_n(&m->owner, __ATOMIC_RELAXED) != self) {
    if (!lockUntil(&m->state, until)) return ETIMEDOUT;
    __atomic_store_n(&m->owner, self, __ATOMIC_RELAXED);
  }
  ++m->deep;
  return 0;
}
int __gthread_recursive_mutex_unlock(__gthread_recursive_mutex_t* m) {
  if (--m->deep) return 0;
  __atomic_store_n(&m->owner, 0, __ATOMIC_RELAXED);
  unlock(&m->state);
  return 0;
}

int __gthread_cond_wait(__gthread_cond_t* c, __gthread_mutex_t* m) {
  const unsigned turn = read(&c->turn);
  unlock(&m->state);
  sleepWhile(&c->turn, turn);
  lock(&m->state);
  return 0;
}
int __gthread_cond_wait_recursive(__gthread_cond_t* c, __gthread_recursive_mutex_t* m) {
  const unsigned turn = read(&c->turn), deep = m->deep;
  m->deep = 1;
  __gthread_recursive_mutex_unlock(m);
  sleepWhile(&c->turn, turn);
  __gthread_recursive_mutex_lock(m);
  m->deep = deep;
  return 0;
}
int __gthread_cond_timedwait(__gthread_cond_t* c, __gthread_mutex_t* m,
                             const __gthread_time_t* until) {
  const u64 left = leftUntil(until);
  if (!left) return ETIMEDOUT;
  const unsigned turn = read(&c->turn);
  unlock(&m->state);
  const bool rung = sleepWhile(&c->turn, turn, left);
  lock(&m->state);
  return rung ? 0 : ETIMEDOUT;
}
// A bench wakes everybody on it, so one is all; std:: allows waking early.
int __gthread_cond_signal(__gthread_cond_t* c) { return __gthread_cond_broadcast(c); }
int __gthread_cond_broadcast(__gthread_cond_t* c) {
  __atomic_fetch_add(&c->turn, 1, __ATOMIC_SEQ_CST);
  wake(&c->turn);
  return 0;
}

int sem_init(sem_t* s, int, unsigned count) {
  s->count = count;
  return 0;
}
int sem_destroy(sem_t*) { return 0; }
int sem_trywait(sem_t* s) {
  unsigned is = read(&s->count);
  while (is)
    if (__atomic_compare_exchange_n(&s->count, &is, is - 1, false, __ATOMIC_ACQUIRE,
                                    __ATOMIC_ACQUIRE))
      return 0;
  errno = EAGAIN;
  return -1;
}
int sem_wait(sem_t* s) {
  while (sem_trywait(s) != 0) sleepWhile(&s->count, 0);
  return 0;
}
int sem_post(sem_t* s) {
  __atomic_fetch_add(&s->count, 1, __ATOMIC_SEQ_CST);
  wake(&s->count);
  return 0;
}

// `static` variables inside functions, made by whoever comes first. The kit's
// own take a second thread for a mistake. The compiler looks at the first
// byte; the second half of the eight is free for us.
int __cxa_guard_acquire(long long* guard) {
  if (__atomic_load_n(reinterpret_cast<char*>(guard), __ATOMIC_ACQUIRE)) return 0;
  return beginOnce(reinterpret_cast<unsigned*>(guard) + 1);
}
void __cxa_guard_release(long long* guard) {
  __atomic_store_n(reinterpret_cast<char*>(guard), 1, __ATOMIC_RELEASE);
  endOnce(reinterpret_cast<unsigned*>(guard) + 1, true);
}
void __cxa_guard_abort(long long* guard) {
  endOnce(reinterpret_cast<unsigned*>(guard) + 1, false);
}

// Exceptions on their way, for each thread its own.
void* __cxa_get_globals_fast() {
  static __thread struct {
    void* caught;
    unsigned uncaught;
  } mine;
  return &mine;
}
void* __cxa_get_globals() { return __cxa_get_globals_fast(); }

// Where a function's way out for exceptions is written down. The kit's library
// sorts that list at the first throw and thinks itself alone; the linker's
// --wrap (engine.cmake) sends every look through here, one at a time.
const void* __real__Unwind_Find_FDE(void* pc, void* bases);
const void* __wrap__Unwind_Find_FDE(void* pc, void* bases) {
  static unsigned one;
  lock(&one);
  const void* found = __real__Unwind_Find_FDE(pc, bases);
  unlock(&one);
  return found;
}

// thread_local variables that have something to clean up.
int __cxa_thread_atexit(void (*run)(void*), void* with, void*) { return leaveBehind(run, with); }

}  // extern "C"

// --- the parts of the classes that libstdc++ keeps in its library ---

namespace std {

thread::_State::~_State() = default;

void thread::_M_start_thread(_State_ptr state, void (*)()) {
  const int error = __gthread_create(
      &_M_id._M_thread,
      [](void* p) -> void* {
        _State_ptr mine(static_cast<_State*>(p));
        mine->_M_run();
        return nullptr;
      },
      state.get());
  if (error) __throw_system_error(error);
  state.release();
}

void thread::join() {
  const int error = joinable() ? __gthread_join(_M_id._M_thread, nullptr) : EINVAL;
  if (error) __throw_system_error(error);
  _M_id = id();
}

void thread::detach() {
  const int error = joinable() ? __gthread_detach(_M_id._M_thread) : EINVAL;
  if (error) __throw_system_error(error);
  _M_id = id();
}

unsigned thread::hardware_concurrency() noexcept { return 2; }

condition_variable::condition_variable() noexcept = default;
condition_variable::~condition_variable() noexcept = default;
void condition_variable::wait(unique_lock<mutex>& lock) { _M_cond.wait(*lock.mutex()); }
void condition_variable::notify_one() noexcept { _M_cond.notify_one(); }
void condition_variable::notify_all() noexcept { _M_cond.notify_all(); }

__thread void* __once_callable;
__thread void (*__once_call)();
extern "C" void __once_proxy() { __once_call(); }

void __at_thread_exit(__at_thread_exit_elt* last) { leaveBehind(last->_M_cb, last); }

__future_base::_Result_base::_Result_base() = default;
__future_base::_Result_base::~_Result_base() = default;
void __future_base::_State_baseV2::_Make_ready::_S_run(void* p) {
  unique_ptr<_Make_ready> mine(static_cast<_Make_ready*>(p));
  if (auto state = mine->_M_shared_state.lock())
    state->_M_status._M_store_notify_all(_Status::__ready, memory_order_release);
}
void __future_base::_State_baseV2::_Make_ready::_M_set() {
  _M_cb = &_Make_ready::_S_run;
  __at_thread_exit(this);
}

}  // namespace std
