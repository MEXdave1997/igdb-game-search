#ifndef APP_MODEL_H
#define APP_MODEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- result type ---- */

typedef struct {
    uint64_t id;
    char    *name;          /* owned, never NULL on a valid result */
    char    *url;           /* owned, may be NULL */
    char    *cover_url;      /* Ownded; e.g., "https://images/igdb.com/..." */
    double   rating;        /* 0.0 .. 100.0, or < 0 if absent */
    int      release_year;  /* 0 if absent */
} app_result;

/* ---- request type ---- */

typedef enum {
    APP_SEARCH_BY_TEXT = 0,  /* relevance search; no sort clause */
    APP_SEARCH_BY_FILTER,    /* structured filters; where + sort by worker */
} app_search_kind;

typedef struct {
    double rating_min;       /* 0 .. 100; negative = unset */
    double rating_max;       /* 0 .. 100; negative = unset */
    int    year_min;         /* 0 = unset */
    int    year_max;         /* 0 = unset */
} app_filters;

typedef struct {
    app_search_kind kind;
    char           *query;     /* owned; text term for TEXT, NULL for FILTER */
    app_filters     filters;   /* ignored for TEXT mode */
    size_t          limit;
    size_t          offset;
} app_request;

/* ---- response type ---- */

typedef struct {
    app_request  request;   /* echo of what was asked */
    app_result  *items;     /* owned; array of count items */
    size_t       count;
    char        *error;     /* owned, NULL on success */
} app_response;

/* ---- ownership ---- */

void app_request_reset(app_request *r);
void app_result_free(app_result *r);
void app_response_free(app_response *r);

/* ---- construction ---- */

bool app_request_init_text(app_request *r, const char *query,
                           size_t limit, size_t offset);

bool app_request_init_filter(app_request *r, const app_filters *filters,
                             size_t limit, size_t offset);

bool app_response_copy(app_response *dst, const app_response *src);

bool app_request_equals(const app_request *a, const app_request *b);

#ifdef __cplusplus
}
#endif

#endif /* APP_MODEL_H */
