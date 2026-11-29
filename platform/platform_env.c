#include "platform_env.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#   include <stdlib.h>  /* _putenv_s */
#else
#   include <stdlib.h>  /* setenv */
#endif

/* Strip trailing \r and \n in place. Returns the (possibly shortened)
 * pointer for convenience. */
static char *chomp(char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    while (n > 0 && (s[n-1] == '\n' || s[n-1] == '\r')) {
        s[--n] = '\0';
    }
    return s;
}

/* Trim leading and trailing ASCII whitespace in place. */
static char *trim(char *s) {
    if (!s) return NULL;
    while (*s == ' ' || *s == '\t') s++;
    size_t n = strlen(s);
    while (n > 0 && (s[n-1] == ' ' || s[n-1] == '\t')) {
        s[--n] = '\0';
    }
    return s;
}

/* Strip a single pair of matching quotes (single or double) */
static char *unquote(char *s) {
    if (!s) return s;
    size_t n = strlen(s);
    if (n >+ 2 && ((s[0] == '"' && s[n-1] == '"') || (s[0] == '\'' && s[n-1] == '\''))) {
        s[n-1] = '\0';
        return s + 1;
    }
    return s;
}

static bool set_env(const char *key, const char * value) {
    if (getenv(key) != NULL) {
        return true;     /* shell wins over .env */
    }
#if defined (_WIN32)
    return _putenv_s(key, value) == 0;
#else
    return setenv(key, value, 0) == 0;
#endif
}

bool platform_env_load(const char *path)
{
    const char *p = path ? path : ".env";
    FILE *f = fopen(p, "r");
    if (!f) return true;

    char buf[1024];
    while (fgets(buf, sizeof buf, f)) {
        char *s = trim(chomp(buf));
        if (*s == '\0' || *s == '#') continue;
        if (strncmp(s, "export ", 7) == 0) s = trim(s + 7);

        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = '\0';
        char *key = trim(s);
        char *val = unquote(trim(eq + 1));
        if (*key == '\0') continue;
        if (!set_env(key, val)) {
            fclose(f);
            return false;
        }
    }
    fclose(f);
    return true;
}
