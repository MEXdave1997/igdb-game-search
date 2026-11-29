#ifndef WORKER_H
#define WORKER_H

#include "app_state.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct worker worker;

/*
 * Start a worker thread that owns an igdb_client and processes
 * app_requests pushed onto `state`.
 *
 * Threading:
 *   - On success, one background thread is running.
 *   - The worker never touches `state` except through its documented
 *     API (pop_request, push_response).
 *
 * Returns NULL if the client could not be created (bad credentials,
 * network down) or the thread could not be started. On NULL, check
 * stderr — worker_start logs the reason via igdb_last_error().
 *
 * worker_stop is the only way to release the returned handle.
 */
worker *worker_start(app_state *state);

/*
 * Signal the worker to stop and join it. Blocks until the in-flight
 * request (if any) completes. Safe to call with NULL. Idempotent.
 */
void worker_stop(worker *w);

#ifdef __cplusplus
}
#endif

#endif /* WORKER_H */
