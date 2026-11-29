#include "app_state.h"
#include "app_model.h"
#include "platform_threads.h"

#include <stdlib.h>
#include <string.h>

#define REQ_QUEUE_DEPTH 8
#define RSP_QUEUE_DEPTH 8

struct app_state {
    platform_mutex *lock;
    platform_cond  *req_ready;
    platform_cond  *rsp_ready;

    app_request  req_q[REQ_QUEUE_DEPTH];
    size_t       req_head, req_tail, req_count;

    app_response rsp_q[RSP_QUEUE_DEPTH];
    size_t       rsp_head, rsp_tail, rsp_count;

    app_response current;
    bool         has_current;

    bool         shutting_down;
};

app_state *app_state_new(void)
{
    app_state *s = calloc(1, sizeof *s);
    if (!s) return NULL;

    s->lock      = platform_mutex_new();
    s->req_ready = platform_cond_new();
    s->rsp_ready = platform_cond_new();
    if (!s->lock || !s->req_ready || !s->rsp_ready) {
        platform_cond_free(s->rsp_ready);
        platform_cond_free(s->req_ready);
        platform_mutex_free(s->lock);
        free(s);
        return NULL;
    }
    return s;
}

static void drain_locked(app_state *s)
{
    for (size_t i = 0; i < s->req_count; i++) {
        size_t idx = (s->req_head + i) % REQ_QUEUE_DEPTH;
        app_request_reset(&s->req_q[idx]);
    }
    s->req_head = s->req_tail = s->req_count = 0;

    for (size_t i = 0; i < s->rsp_count; i++) {
        size_t idx = (s->rsp_head + i) % RSP_QUEUE_DEPTH;
        app_response_free(&s->rsp_q[idx]);
    }
    s->rsp_head = s->rsp_tail = s->rsp_count = 0;

    if (s->has_current) {
        app_response_free(&s->current);
        s->has_current = false;
    }
}

void app_state_free(app_state *s)
{
    if (!s) return;
    app_state_shutdown(s);
    platform_mutex_lock(s->lock);
    drain_locked(s);
    platform_mutex_unlock(s->lock);

    platform_cond_free(s->rsp_ready);
    platform_cond_free(s->req_ready);
    platform_mutex_free(s->lock);
    free(s);
}

void app_state_shutdown(app_state *s)
{
    if (!s) return;
    platform_mutex_lock(s->lock);
    s->shutting_down = true;
    platform_cond_broadcast(s->req_ready);
    platform_cond_broadcast(s->rsp_ready);
    platform_mutex_unlock(s->lock);
}

/* ---- UI side ---- */

bool app_state_push_request(app_state *s, app_request *r)
{
    if (!s || !r) return false;
    platform_mutex_lock(s->lock);
    if (s->shutting_down) {
        platform_mutex_unlock(s->lock);
        return false;
    }
    if (s->req_count == REQ_QUEUE_DEPTH) {
        app_request_reset(&s->req_q[s->req_head]);
        s->req_head = (s->req_head + 1) % REQ_QUEUE_DEPTH;
        s->req_count--;
    }
    s->req_q[s->req_tail] = *r;
    memset(r, 0, sizeof *r);
    s->req_tail = (s->req_tail + 1) % REQ_QUEUE_DEPTH;
    s->req_count++;
    platform_cond_signal(s->req_ready);
    platform_mutex_unlock(s->lock);
    return true;
}

const app_response *app_state_poll_response(app_state *s) {
    if (!s) return NULL;

    const app_response *result = NULL;
    platform_mutex_lock(s->lock);
    if (s->rsp_count > 0) {
        /* Replace current with the head of the queue */
        if (s->has_current) app_response_free(&s->current);
        s->current = s->rsp_q[s->rsp_head];
        memset(&s->rsp_q[s->rsp_head], 0, sizeof s->rsp_q[0]);
        s->rsp_head = (s->rsp_head + 1) % RSP_QUEUE_DEPTH;
        s->rsp_count--;
        s->has_current = true;
        result = &s->current;
    }
    platform_mutex_unlock(s->lock);
    return result;
}

const app_response *app_state_current(const app_state *s)
{
    if (!s || !s->has_current) return NULL;
    return &s->current;
}

/* ---- worker side ---- */

bool app_state_pop_request(app_state *s, app_request *out)
{
    if (!s || !out) return false;
    platform_mutex_lock(s->lock);
    while (s->req_count == 0 && !s->shutting_down) {
        platform_cond_wait(s->req_ready, s->lock);
    }
    if (s->shutting_down && s->req_count == 0) {
        platform_mutex_unlock(s->lock);
        return false;
    }
    *out = s->req_q[s->req_head];
    memset(&s->req_q[s->req_head], 0, sizeof s->req_q[0]);
    s->req_head = (s->req_head + 1) % REQ_QUEUE_DEPTH;
    s->req_count--;
    platform_mutex_unlock(s->lock);
    return true;
}

bool app_state_push_response(app_state *s, app_response *r)
{
    if (!s || !r) return false;
    platform_mutex_lock(s->lock);
    if (s->shutting_down) {
        platform_mutex_unlock(s->lock);
        return false;
    }
    if (s->rsp_count == RSP_QUEUE_DEPTH) {
        app_response_free(&s->rsp_q[s->rsp_head]);
        s->rsp_head = (s->rsp_head + 1) % RSP_QUEUE_DEPTH;
        s->rsp_count--;
    }
    s->rsp_q[s->rsp_tail] = *r;
    memset(r, 0, sizeof *r);
    s->rsp_tail = (s->rsp_tail + 1) % RSP_QUEUE_DEPTH;
    s->rsp_count++;
    platform_cond_signal(s->rsp_ready);
    platform_mutex_unlock(s->lock);
    return true;
}
