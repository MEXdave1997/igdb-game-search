#ifndef COVERS_H
#define COVERS_H

#include <stdbool.h>
#include "raylib.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct covers covers;

/* Start the background thread and initialized the cache */
covers *covers_start(void);

/* Stop the thread and free all textures. */
void covers_stop(covers *c);

/* ASk doe a texture by URL. If it's in the cache, returns it immediately.
 * If not, it queues a download in the background and returns an empty texture
 * (id=0). Call this every frame in the UI. */
Texture2D covers_get(covers *c, const char *url);

/* Pull the background thread for newly downloaded images and load them into
 * the GPU. Call this once per frame in the UI. */
void covers_update(covers *c);

#ifdef __cplusplus
}
#endif

#endif
