#ifndef APP_STATE_H
#define APP_STATE_H

#include "app_model.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * app_state is the single rendezvous point between the UI thread and
 * the worker thread. All access is through this API; there are no
 * exposed fields and no exposed locks.
 *
 * Threading:
 *   - All functions are safe to call from any thread.
 *   - app_state_pop_request blocks until a request is available or the
 *     state is shut down; it returns false on shutdown.
 *   - app_state_push_response takes ownership of the response. If the
 *     state is shut down, the response is freed and the function
 *     returns false.
 *   - app_state_poll_response is non-blocking; it returns false if no
 *     response is pending. On success it transfers ownership to the
 *     caller.
 *   - app_state_current returns a borrowed pointer valid until the next
 *     successful poll or shutdown. The UI must not retain it across
 *     frames.
 */

typedef struct app_state app_state;

/* Create/destroy. app_state_new returns NULL on allocation failure. */
app_state *app_state_new(void);
void       app_state_free(app_state *s);

/* ---- UI side ---- */

/* Push a request (copies nothing; takes ownership of `r` on success). */
bool app_state_push_request(app_state *s, app_request *r);

/*
 * Block-free poll for a completed response.
 * Returns a borrowed pointer valid until the next successful poll or
 * shutdown, or NULL if no response is waiting.
 */
const app_response *app_state_poll_response(app_state *s);

/* The most recently polled response, borrowed. NULL if none yet. */
const app_response *app_state_current(const app_state *s);

/* ---- Worker side ---- */

/* Block until a request is available. Returns false on shutdown. */
bool app_state_pop_request(app_state *s, app_request *out);

/* Push a response (takes ownership on success). */
bool app_state_push_response(app_state *s, app_response *r);

/* ---- Lifecycle ---- */

/* Unblock any waiter and reject further pushes. Idempotent. */
void app_state_shutdown(app_state *s);

#ifdef __cplusplus
}
#endif

#endif /* APP_STATE_H */
