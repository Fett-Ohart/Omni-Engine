/* TyraX PS3 target: threads for the homebrew kit's libstdc++. The kit builds
 * GCC with the "single" thread model, which leaves std::thread, std::mutex,
 * std::condition_variable and std::future out of the headers. This file stands
 * in for the kit's own of the same name and, with the switches at the top of
 * ps3_compat.h, puts them back: the classes are libstdc++'s, what they call is
 * in src/ps3_threads.cpp. C code sees nothing of it. */
#pragma once
#ifdef __cplusplus
#include <time.h>
#define __GTHREADS 1
#define __GTHREADS_CXX0X 1
#define __GTHREAD_HAS_COND 1
#define __GTHREAD_ONCE_INIT {0}
#define __GTHREAD_MUTEX_INIT {0}
#define __GTHREAD_RECURSIVE_MUTEX_INIT {0, 0, 0}
#define __GTHREAD_COND_INIT {0}

extern "C" {
typedef unsigned long long __gthread_t; /* the kernel's thread number */
typedef struct { unsigned state; } __gthread_once_t;
typedef struct { unsigned state; } __gthread_mutex_t;
typedef struct {
  unsigned state, deep;
  __gthread_t owner;
} __gthread_recursive_mutex_t;
typedef struct { unsigned turn; } __gthread_cond_t;
typedef struct timespec __gthread_time_t;

int __gthread_create(__gthread_t* thread, void* (*run)(void*), void* with);
int __gthread_join(__gthread_t thread, void** result);
int __gthread_detach(__gthread_t thread);
__gthread_t __gthread_self(void);
int __gthread_yield(void);
int __gthread_once(__gthread_once_t* once, void (*run)(void));
int __gthread_mutex_lock(__gthread_mutex_t* m);
int __gthread_mutex_trylock(__gthread_mutex_t* m);
int __gthread_mutex_unlock(__gthread_mutex_t* m);
int __gthread_recursive_mutex_lock(__gthread_recursive_mutex_t* m);
int __gthread_recursive_mutex_trylock(__gthread_recursive_mutex_t* m);
int __gthread_recursive_mutex_unlock(__gthread_recursive_mutex_t* m);
int __gthread_mutex_timedlock(__gthread_mutex_t* m, const __gthread_time_t* until);
int __gthread_recursive_mutex_timedlock(__gthread_recursive_mutex_t* m,
                                        const __gthread_time_t* until);
int __gthread_cond_wait(__gthread_cond_t* c, __gthread_mutex_t* m);
int __gthread_cond_wait_recursive(__gthread_cond_t* c, __gthread_recursive_mutex_t* m);
int __gthread_cond_timedwait(__gthread_cond_t* c, __gthread_mutex_t* m,
                             const __gthread_time_t* until);
int __gthread_cond_signal(__gthread_cond_t* c);
int __gthread_cond_broadcast(__gthread_cond_t* c);
}
static inline int __gthread_active_p(void) { return 1; }
static inline int __gthread_equal(__gthread_t a, __gthread_t b) { return a == b; }
static inline int __gthread_mutex_destroy(__gthread_mutex_t*) { return 0; }
static inline int __gthread_recursive_mutex_destroy(__gthread_recursive_mutex_t*) { return 0; }
static inline int __gthread_cond_destroy(__gthread_cond_t*) { return 0; }
#endif
