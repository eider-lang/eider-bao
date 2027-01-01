// What Node's test addons use of libuv's threads, in place of libuv: bao has none, and addons of Node-API need none.
#pragma once
#include <pthread.h>
#include <stdint.h>
#include <time.h>
typedef pthread_t uv_thread_t;
typedef pthread_mutex_t uv_mutex_t;
struct uv_start { void (*run)(void*); void* data; };
#include <stdlib.h>
static void* uv_run_start(void* p) { struct uv_start s = *(struct uv_start*)p; free(p); s.run(s.data); return 0; }
static inline int uv_thread_create(uv_thread_t* thread, void (*run)(void*), void* data) {
  struct uv_start* s = (struct uv_start*)malloc(sizeof *s);
  s->run = run; s->data = data;
  return -pthread_create(thread, 0, uv_run_start, s);
}
static inline int uv_thread_join(uv_thread_t* thread) { return -pthread_join(*thread, 0); }
static inline int uv_mutex_init(uv_mutex_t* m) { return -pthread_mutex_init(m, 0); }
static inline void uv_mutex_lock(uv_mutex_t* m) { pthread_mutex_lock(m); }
static inline void uv_mutex_unlock(uv_mutex_t* m) { pthread_mutex_unlock(m); }
static inline void uv_mutex_destroy(uv_mutex_t* m) { pthread_mutex_destroy(m); }
static inline void uv_sleep(unsigned ms) { struct timespec t = { ms / 1000, (ms % 1000) * 1000000L }; nanosleep(&t, 0); }
static inline uint64_t uv_hrtime(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ull + t.tv_nsec; }
