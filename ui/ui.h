#ifndef UI_H
#define UI_H

#include "app_state.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  const char *title;
  int         width;
  int         height;
  int         target_fps;
} ui_config;

/*
 * ui owns the raylib window. Every function here must be called from
 * the same thread (the "UI thread"), which is the one that calls
 * ui_frame. main() is that thread.
 *
 * ui_frame:
 *   - reads app_state_current() and renders it
 *   - polls for a new response once per frame (non-blocking)
 *   - pushes an app_request when the user submits a search or when
 *     a debounced text change has settled
 *   - never blocks on the worker
 */

bool ui_init(const ui_config *cfg);
bool ui_should_close(void);
void ui_frame(app_state *state);
void ui_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif
