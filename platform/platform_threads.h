#ifndef PLATFORM_THREADS_H
#define PLATFORM_THREADS_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Minimal threading abstraction.
 *
 * Types are opaque. Use the _new / _free pairs to create and release
 * them; the _init / _destroy pairs are for callers that own storage
 * (i.e. the module itself and any future in-place variant). Most
 * callers should use _new / _free.
 *
 *   platform_mutex  *m = platform_mutex_new();
 *   platform_cond   *c = platform_cond_new();
 *   platform_thread *t = platform_thread_new();
 *   ...
 *   platform_thread_free(t);
 *   platform_cond_free(c);
 *   platform_mutex_free(m);
 *
 * Contract:
 *   - _new returns NULL on failure.
 *   - _free is safe on NULL and on already-freed handles (it zeroes
 *     nothing, but calling twice on the same non-NULL pointer is a
 *     use-after-free; don't do that).
 *   - platform_cond_wait must be called with the mutex locked; it
 *     releases the mutex while waiting and reacquires it on return.
 *   - platform_thread_join waits for the thread to finish and releases
 *     its resources. After join, call platform_thread_free.
 */

typedef struct platform_mutex  platform_mutex;
typedef struct platform_cond   platform_cond;
typedef struct platform_thread platform_thread;

/* ---- mutex ---- */

platform_mutex *platform_mutex_new(void);
void            platform_mutex_free(platform_mutex *m);
void            platform_mutex_lock(platform_mutex *m);
void            platform_mutex_unlock(platform_mutex *m);

/* ---- condition variable ---- */

platform_cond *platform_cond_new(void);
void           platform_cond_free(platform_cond *c);
void           platform_cond_wait(platform_cond *c, platform_mutex *m);
void           platform_cond_signal(platform_cond *c);
void           platform_cond_broadcast(platform_cond *c);

/* ---- thread ---- */

typedef void (*platform_thread_fn)(void *arg);

platform_thread *platform_thread_new(void);
void             platform_thread_free(platform_thread *t);
bool             platform_thread_start(platform_thread *t,
                                       platform_thread_fn fn,
                                       void *arg);
void             platform_thread_join(platform_thread *t);

/* ---- time ---- */

unsigned long long platform_now_ms(void);
void               platform_sleep_ms(unsigned long long ms);

/* ---- URL Open ---- */
bool               platform_open_url(const char *url);

#ifdef __cplusplus
}
#endif

#endif /* PLATFORM_THREADS_H */
