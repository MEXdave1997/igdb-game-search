#include "platform_threads.h"

#include <stdio.h>
#include <stdlib.h>

static platform_mutex *g_m;
static platform_cond  *g_c;
static int             g_flag = 0;

static void waiter(void *arg)
{
    (void)arg;
    platform_mutex_lock(g_m);
    while (!g_flag) {
        platform_cond_wait(g_c, g_m);
    }
    platform_mutex_unlock(g_m);
    puts("waiter: woke up");
}

int main(void)
{
    int rc = 1;
    platform_thread *t = NULL;

    g_m = platform_mutex_new();
    g_c = platform_cond_new();
    if (!g_m || !g_c) {
        fputs("platform primitive creation failed\n", stderr);
        goto out;
    }

    t = platform_thread_new();
    if (!t) {
        fputs("thread alloc failed\n", stderr);
        goto out;
    }
    if (!platform_thread_start(t, waiter, NULL)) {
        fputs("thread_start failed\n", stderr);
        goto out;
    }

    platform_sleep_ms(50);

    platform_mutex_lock(g_m);
    g_flag = 1;
    platform_cond_signal(g_c);
    platform_mutex_unlock(g_m);

    platform_thread_join(t);
    rc = 0;

out:
    platform_thread_free(t);
    platform_cond_free(g_c);
    platform_mutex_free(g_m);
    return rc;
}
