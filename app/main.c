#include "app_state.h"
#include "platform_env.h"
#include "worker.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>

int main(void) {
    /* Load credentials from .env before the worker reads them via
     * getenv(). Missing file is fine; the caller may have set them
     * in the shell instead. */
    platform_env_load(".env");
    
    app_state *state = app_state_new();
    if (!state) { fputs("app_state_new failed\n", stderr); return 1; }

    ui_config cfg = {
        .title      = "Game Search",
        .width      = 1280,
        .height     = 720,
        .target_fps = 60,
    };
    if (!ui_init(&cfg)) {
        fputs("ui_init failed\n", stderr);
        app_state_free(state);
        return 1;
    }

    worker *w = worker_start(state);
    if (!w) {
        fputs("worker_start failed\n", stderr);
        ui_shutdown();
        app_state_free(state);
        return 1;
    }

    while (!ui_should_close()) {
        ui_frame(state);
    }

    worker_stop(w);
    ui_shutdown();
    app_state_free(state);
    return 0;
}
