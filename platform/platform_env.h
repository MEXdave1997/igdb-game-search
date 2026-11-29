#ifndef PLATFORM_ENV_H
#define PLATFORM_ENV_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Load key=value pairs from a .env file into the process environment.
 *
 * Behavior:
 *   - If `path` is NULL, ".env" is used.
 *   - Missing file: returns true (not an error; the app can run on
 *     already-set environment variables alone).
 *   - Existing variables in the environment are NOT overwritten. The
 *     shell wins over the file, so `IGDB_CLIENT_ID=x ./game-search`
 *     beats whatever .env says.
 *   - Lines may be blank, or start with `#` (comments).
 *   - `export KEY=value` is accepted and treated the same as `KEY=value`.
 *   - Values may be wrapped in single or double quotes; the quotes are
 *     stripped.
 *   - Trailing `\r` (Windows line endings) is stripped.
 *
 * Returns false only on a genuine error (unreadable file, allocation
 * failure). Parse errors on individual lines are skipped silently,
 * which matches the behavior of most .env loaders (docker-compose,
 * direnv) — a malformed line is not worth aborting startup for.
 */
bool platform_env_load(const char *path);

#ifdef __cplusplus
}
#endif

#endif /* PLATFORM_ENV_H */
