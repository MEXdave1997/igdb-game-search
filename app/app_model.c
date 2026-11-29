#include "app_model.h"

#include <stdlib.h>
#include <string.h>

/* ---- helpers ---- */

static char *dup_or_null(const char *s)
{
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (!p) return NULL;
    memcpy(p, s, n);
    return p;
}

static bool filters_equal(const app_filters *a, const app_filters *b)
{
    if (a == b) return true;
    if (!a || !b) return false;
    return a->rating_min == b->rating_min
        && a->rating_max == b->rating_max
        && a->year_min   == b->year_min
        && a->year_max   == b->year_max;
}

/* ---- ownership ---- */

void app_request_reset(app_request *r)
{
    if (!r) return;
    free(r->query);
    memset(r, 0, sizeof *r);
}

void app_result_free(app_result *r)
{
    if (!r) return;
    free(r->name);
    free(r->url);
    free(r->cover_url);
    r->name = NULL;
    r->url = NULL;
    r->cover_url = NULL;
}

void app_response_free(app_response *r)
{
    if (!r) return;
    for (size_t i = 0; i < r->count; i++) {
        app_result_free(&r->items[i]);
    }
    free(r->items);
    free(r->error);
    app_request_reset(&r->request);
    memset(r, 0, sizeof *r);
}

/* ---- construction ---- */

static bool init_common(app_request *r, app_search_kind kind,
                        const char *query, const app_filters *filters,
                        size_t limit, size_t offset)
{
    if (!r) return false;
    memset(r, 0, sizeof *r);
    r->kind   = kind;
    r->limit  = limit;
    r->offset = offset;
    if (query) {
        r->query = dup_or_null(query);
        if (!r->query) {
            memset(r, 0, sizeof *r);
            return false;
        }
    }
    if (filters) {
        r->filters = *filters;
    } else {
        memset(&r->filters, 0, sizeof r->filters);
    }
    return true;
}

bool app_request_init_text(app_request *r, const char *query,
                           size_t limit, size_t offset)
{
    return init_common(r, APP_SEARCH_BY_TEXT, query, NULL, limit, offset);
}

bool app_request_init_filter(app_request *r, const app_filters *filters,
                             size_t limit, size_t offset)
{
    return init_common(r, APP_SEARCH_BY_FILTER, NULL, filters,
                       limit, offset);
}

bool app_request_equals(const app_request *a, const app_request *b)
{
    if (a == b) return true;
    if (!a || !b) return false;
    if (a->kind != b->kind || a->limit != b->limit
        || a->offset != b->offset) return false;
    if ((a->query == NULL) != (b->query == NULL)) return false;
    if (a->query && strcmp(a->query, b->query) != 0) return false;
    if (!filters_equal(&a->filters, &b->filters)) return false;
    return true;
}

/* ---- copy ---- */

bool app_response_copy(app_response *dst, const app_response *src)
{
    if (!dst) return false;
    memset(dst, 0, sizeof *dst);
    if (!src) return true;

    /* request: value-copy, then re-own the query */
    dst->request = src->request;
    dst->request.query = NULL;
    if (src->request.query) {
        dst->request.query = dup_or_null(src->request.query);
        if (!dst->request.query) return false;
    }

    if (src->error) {
        dst->error = dup_or_null(src->error);
        if (!dst->error) goto fail;
    }

    if (src->count > 0) {
        dst->items = calloc(src->count, sizeof *dst->items);
        if (!dst->items) goto fail;
        for (size_t i = 0; i < src->count; i++) {
            const app_result *s = &src->items[i];
            app_result       *d = &dst->items[i];
            d->id           = s->id;
            d->rating       = s->rating;
            d->release_year = s->release_year;
            if (s->name) {
                d->name = dup_or_null(s->name);
                if (!d->name) goto fail;
            }
            if (s->url) {
                d->url = dup_or_null(s->url);
                if (!d->url) goto fail;
            }
            if (s->cover_url) {
                d->cover_url = dup_or_null(s->cover_url);
                if (!d->cover_url) goto fail;
            }
            dst->count = i + 1;
        }
    }
    return true;

fail:
    app_response_free(dst);
    return false;
}
