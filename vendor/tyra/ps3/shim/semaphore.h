/* TyraX PS3 target: counting semaphores between a game's own threads, which
 * the homebrew kit's newlib lacks (src/ps3_threads.cpp). Physics libraries
 * use them. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { unsigned count; } sem_t;
int sem_init(sem_t* s, int shared, unsigned count);
int sem_destroy(sem_t* s);
int sem_post(sem_t* s);
int sem_wait(sem_t* s);
int sem_trywait(sem_t* s);
#ifdef __cplusplus
}
#endif
