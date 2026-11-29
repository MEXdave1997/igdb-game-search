#include "covers.h"
#include "platform_threads.h"
#include "raylib.h"
#include <curl/curl.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define MAX_CACHE 100
#define MAX_QUEUE 100

typedef struct {
    char *url;
    unsigned char *data;
    size_t len;
} cover_job;

typedef struct {
    char *url;
    Texture2D texture;
    bool loading;
} cover_entry;

struct covers {
    platform_mutex *lock;
    platform_cond *cond;
    platform_thread *thread;
    volatile bool running;

    cover_job request_queue[MAX_QUEUE];
    int request_head, request_tail;

    cover_job completed_queue[MAX_QUEUE];
    int completed_head, completed_tail;

    cover_entry cache[MAX_CACHE];
    int cache_count;
};

/* ---- Curl Callback ---- */
static size_t write_cb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    cover_job *job = userdata;
    size_t total = size * nmemb;
    unsigned char *new_data = reallocf(job->data, job->len + total + 1);
    if (!new_data) return 0;
    job->data = new_data;
    memcpy(job->data + job->len, ptr, total);
    job->len += total;
    job->data[job->len] = '\0';
    return total;
}

/* ---- Background Thread ---- */
static void worker_loop(void *arg) {
    covers *c = arg;
    CURL *curl = curl_easy_init();
    if (!curl) return;

    while (c->running) {
        cover_job job = {0};

        /* Pop from request queue */
        platform_mutex_lock(c->lock);
        while (c->request_head == c->request_tail && c->running) {
            platform_cond_wait(c->cond, c->lock);
        }
        if (!c->running) { platform_mutex_unlock(c->lock); break; }

        job = c->request_queue[c->request_head];
        memset(&c->request_queue[c->request_head], 0, sizeof(cover_job));
        c->request_head = (c->request_head + 1) % MAX_QUEUE;
        platform_mutex_unlock(c->lock);

        /* Download */
        curl_easy_setopt(curl, CURLOPT_URL, job.url);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &job);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

        CURLcode res = curl_easy_perform(curl);
        if (res != CURLE_OK) {
            free(job.url);
            free(job.data);
            continue;
        }

        /* Push to completed queue */
        platform_mutex_lock(c->lock);
        int next = (c->completed_tail + 1) % MAX_QUEUE;
        if (next != c->completed_head) {
            c->completed_queue[c->completed_tail] = job;
            c->completed_tail = next;
            platform_cond_signal(c->cond);  // Wake up main thread if waiting
        } else {
            /* Queue full, drop */
            free(job.url);
            free(job.data);
        }
        platform_mutex_unlock(c->lock);
    }
    curl_easy_cleanup(curl);
}

/* ---- Public API ---- */

covers *covers_start(void) {
    covers *c = calloc(1, sizeof *c);
    if (!c) return NULL;

    c->lock = platform_mutex_new();
    c->cond = platform_cond_new();
    c->thread = platform_thread_new();
    c->running = true;

    if (!c->lock || !c->cond || !c->thread || !platform_thread_start(c->thread, worker_loop, c)) {
        covers_stop(c);
        return NULL;
    }
    return c;
}

void covers_stop(covers *c) {
    if (!c) return;
    c->running = false;
    platform_mutex_lock(c->lock);
    platform_cond_signal(c->cond);
    platform_mutex_unlock(c->lock);

    platform_thread_join(c->thread);

    /* Free everything. */
    int curr = c->request_head;
    while (curr != c->request_tail) {
        free(c->request_queue[curr].url);
        free(c->request_queue[curr].data);
        curr = (curr + 1) % MAX_QUEUE;
    }

    /* Free remaining completed queue items */
    curr = c->completed_head;
    while (curr != c->completed_tail) {
        free(c->completed_queue[curr].url);
        free(c->completed_queue[curr].data);
        curr = (curr + 1) % MAX_QUEUE;
    }

    /* Free the cache */
    for (int i = 0; i < c->cache_count; i++) {
        free(c->cache[i].url);
        if (IsWindowReady()) {
            UnloadTexture(c->cache[i].texture);
        }
    }

    platform_mutex_free(c->lock);
    platform_cond_free(c->cond);
    platform_thread_free(c->thread);
    free(c);
}

void covers_update(covers *c) {
    platform_mutex_lock(c->lock);
    while (c->completed_head != c->completed_tail) {
        cover_job job = c->completed_queue[c->completed_head];
        memset(&c->completed_queue[c->completed_head], 0, sizeof(cover_job));
        c->completed_head = (c->completed_head + 1) % MAX_QUEUE;

        /* Find in cache. */
        for (int i = 0; i < c->cache_count; i++) {
            if (strcmp(c->cache[i].url, job.url) == 0) {
                /* Already cached, load texture */
                Image img = LoadImageFromMemory(".jpg", job.data, (int)job.len);
                if (img.data) {
                    c->cache[i].texture = LoadTextureFromImage(img);
                    UnloadImage(img);
                }
                c->cache[i].loading = false;
                break;
            }
        }
        free(job.url);
        free(job.data);
    }
    platform_mutex_unlock(c->lock);
}

Texture2D covers_get(covers *c, const char *url) {
    Texture2D empty = {0};
    if (!c || !url) return empty;

    platform_mutex_lock(c->lock);

    /* Search cache */
    for (int i = 0; i < c->cache_count; i++) {
        if (strcmp(c->cache[i].url, url) == 0) {
            Texture2D tex = c->cache[i].texture;
            platform_mutex_unlock(c->lock);
            return tex;
        }
    }

    /* Not in cache, add in cache and request queue */
    if (c->cache_count < MAX_CACHE) {
        int idx = c->cache_count++;
        c->cache[idx].url = strdup(url);
        c->cache[idx].loading = true;

        int next = (c->request_tail + 1) % MAX_QUEUE;
        if (next != c->request_head) {
            c->request_queue[c->request_tail].url = strdup(url);
            c->request_tail = next;
            platform_cond_signal(c->cond);
        }
    }

    platform_mutex_unlock(c->lock);
    return empty;
}
