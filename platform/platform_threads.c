#include "platform_threads.h"

#include <stdlib.h>
#include <stdio.h>

#if defined(_WIN32)

/* ====================================================================
 * Windows
 * ==================================================================== */

#include <windows.h>

struct platform_mutex { SRWLOCK lock; };
struct platform_cond  { CONDITION_VARIABLE cv; };
struct platform_thread {
    HANDLE handle;
    platform_thread_fn fn;
    void *arg;
};

platform_mutex *platform_mutex_new(void)
{
    platform_mutex *m = malloc(sizeof *m);
    if (!m) return NULL;
    InitializeSRWLock(&m->lock);
    return m;
}

void platform_mutex_free(platform_mutex *m)
{
    free(m);   /* SRW locks need no destruction */
}

void platform_mutex_lock(platform_mutex *m)
{
    AcquireSRWLockExclusive(&m->lock);
}

void platform_mutex_unlock(platform_mutex *m)
{
    ReleaseSRWLockExclusive(&m->lock);
}

platform_cond *platform_cond_new(void)
{
    platform_cond *c = malloc(sizeof *c);
    if (!c) return NULL;
    InitializeConditionVariable(&c->cv);
    return c;
}

void platform_cond_free(platform_cond *c)
{
    free(c);   /* condition variables need no destruction */
}

void platform_cond_wait(platform_cond *c, platform_mutex *m)
{
    SleepConditionVariableSRW(&c->cv, &m->lock, INFINITE, 0);
}

void platform_cond_signal(platform_cond *c)
{
    WakeConditionVariable(&c->cv);
}

void platform_cond_broadcast(platform_cond *c)
{
    WakeAllConditionVariable(&c->cv);
}

static DWORD WINAPI thread_entry(LPVOID param)
{
    platform_thread *t = param;
    t->fn(t->arg);
    return 0;
}

platform_thread *platform_thread_new(void)
{
    return calloc(1, sizeof(platform_thread));
}

void platform_thread_free(platform_thread *t)
{
    free(t);
}

bool platform_thread_start(platform_thread *t,
                           platform_thread_fn fn,
                           void *arg)
{
    if (!t || !fn) return false;
    t->fn = fn;
    t->arg = arg;
    t->handle = CreateThread(NULL, 0, thread_entry, t, 0, NULL);
    return t->handle != NULL;
}

void platform_thread_join(platform_thread *t)
{
    if (!t || !t->handle) return;
    WaitForSingleObject(t->handle, INFINITE);
    CloseHandle(t->handle);
    t->handle = NULL;
}

unsigned long long platform_now_ms(void)
{
    return (unsigned long long)GetTickCount64();
}

void platform_sleep_ms(unsigned long long ms)
{
    Sleep((DWORD)ms);
}

#else

/* ====================================================================
 * POSIX
 * ==================================================================== */

#include <pthread.h>
#include <time.h>
#include <errno.h>

struct platform_mutex { pthread_mutex_t m; };
struct platform_cond  { pthread_cond_t  c; };
struct platform_thread {
    pthread_t          id;
    bool               started;
    platform_thread_fn fn;
    void              *arg;
};

platform_mutex *platform_mutex_new(void)
{
    platform_mutex *m = malloc(sizeof *m);
    if (!m) return NULL;
    if (pthread_mutex_init(&m->m, NULL) != 0) {
        free(m);
        return NULL;
    }
    return m;
}

void platform_mutex_free(platform_mutex *m)
{
    if (!m) return;
    pthread_mutex_destroy(&m->m);
    free(m);
}

void platform_mutex_lock(platform_mutex *m)
{
    pthread_mutex_lock(&m->m);
}

void platform_mutex_unlock(platform_mutex *m)
{
    pthread_mutex_unlock(&m->m);
}

platform_cond *platform_cond_new(void)
{
    platform_cond *c = malloc(sizeof *c);
    if (!c) return NULL;
    if (pthread_cond_init(&c->c, NULL) != 0) {
        free(c);
        return NULL;
    }
    return c;
}

void platform_cond_free(platform_cond *c)
{
    if (!c) return;
    pthread_cond_destroy(&c->c);
    free(c);
}

void platform_cond_wait(platform_cond *c, platform_mutex *m)
{
    pthread_cond_wait(&c->c, &m->m);
}

void platform_cond_signal(platform_cond *c)
{
    pthread_cond_signal(&c->c);
}

void platform_cond_broadcast(platform_cond *c)
{
    pthread_cond_broadcast(&c->c);
}

static void *thread_entry(void *param)
{
    platform_thread *t = param;
    t->fn(t->arg);
    return NULL;
}

platform_thread *platform_thread_new(void)
{
    return calloc(1, sizeof(platform_thread));
}

void platform_thread_free(platform_thread *t)
{
    free(t);
}

bool platform_thread_start(platform_thread *t,
                           platform_thread_fn fn,
                           void *arg)
{
    if (!t || !fn) return false;
    t->fn = fn;
    t->arg = arg;
    if (pthread_create(&t->id, NULL, thread_entry, t) != 0) {
        t->started = false;
        return false;
    }
    t->started = true;
    return true;
}

void platform_thread_join(platform_thread *t)
{
    if (!t || !t->started) return;
    pthread_join(t->id, NULL);
    t->started = false;
}

unsigned long long platform_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000ULL
         + (unsigned long long)(ts.tv_nsec / 1000000);
}

void platform_sleep_ms(unsigned long long ms)
{
    struct timespec ts;
    ts.tv_sec  = (time_t)(ms / 1000ULL);
    ts.tv_nsec = (long)((ms % 1000ULL) * 1000000ULL);
    while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {
        /* interrupted; resume with remaining time */
    }
}

#if defined(_WIN32)
#  include <windows.h>
#  include <shellapi.h>
#endif

bool platform_open_url(const char *url) {
    if (!url) return false;
#if defined(_WIN32)
    /* Windows */
    HINSTANCE result = ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
    return (INT_PTR)result > 32;
#elif defined(__APPLE__)
    /* macOS */
    char cmd[1024];
    snprintf(cmd, sizeof cmd, "open \"%s\"", url);
    return system(cmd) == 0;
#else
    /* Linux */
    char cmd[1024];
    snprintf(cmd, sizeof cmd, "xdg-open \"%s\"", url);
    return system(cmd) == 0;
#endif

}

#endif /* _WIN32 */
