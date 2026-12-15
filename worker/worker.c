#include "worker.h"

#include "platform_threads.h"
#include "igdb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WORKER_PAGE_SIZE 20

struct worker {
    app_state       *state;
    igdb_client     *client;
    platform_thread *thread;
    volatile bool    running;
};

/* ---- query building ---- */

static char *escape_search_term(const char *in) {
    if (!in) return NULL;
    size_t len = strlen(in);
    char  *out = malloc(len * 2 + 1);
    if (!out) return NULL;
    size_t j = 0;
    for (size_t i = 0; i < len; i++) {
        if (in[i] == '"' || in[i] == '\\') out[j++] = '\\';
        out[j++] = in[i];
    }
    out[j] = '\0';
    return out;
}

/*
 * Build a where clause from structured filters. Every value is a
 * number, so there is nothing to escape. Returns the number of bytes
 * written (like snprintf), or a negative value on truncation.
 */
static int build_where(const app_filters *f, char *out, size_t cap) {
    size_t w = 0;
    bool first = true;

    if (w < cap) out[w] = '\0';

#define APPEND(...) do {                                            \
        int _n = snprintf(out + w, cap > w ? cap - w : 0, __VA_ARGS__); \
        if (_n < 0) return -1;                                      \
        if ((size_t)_n >= (cap > w ? cap - w : 0)) return -1;        \
        w += (size_t)_n;                                            \
    } while (0)

    if (f->rating_min >= 0.0) {
        APPEND("%srating >= %.2f", first ? "" : " & ", f->rating_min);
        first = false;
    }
    if (f->rating_max >= 0.0) {
        APPEND("%srating <= %.2f", first ? "" : " & ", f->rating_max);
        first = false;
    }
    if (f->year_min > 0) {
        APPEND("%sfirst_release_date >= %lld",
               first ? "" : " & ",
               (long long)f->year_min * 31557600LL);
        first = false;
    }
    if (f->year_max > 0) {
        APPEND("%sfirst_release_date < %lld",
               first ? "" : " & ",
               (long long)(f->year_max + 1) * 31557600LL);
        first = false;
    }
    if (first) {
        APPEND("rating >= 0");
    }

#undef APPEND
    return (int)w;
}

static char *build_query(const app_request *r) {
    char buf[512];
    int  n;

    if (r->kind == APP_SEARCH_BY_TEXT) {
        n = snprintf(buf, sizeof buf,
            "fields name,url,rating,first_release_date,cover.image_id;"
            " search \"%s\";"
            " limit %zu; offset %zu;",
            r->query ? r->query : "",
            r->limit, r->offset);
    } else {
        char where[256];
        if (build_where(&r->filters, where, sizeof where) < 0) return NULL;
        n = snprintf(buf, sizeof buf,
            "fields name,url,rating,first_release_date,cover.image_id;"
            " where %s;"
            " sort rating desc;"
            " limit %zu; offset %zu;",
            where, r->limit, r->offset);
    }

    if (n < 0 || (size_t)n >= sizeof buf) return NULL;
    return strdup(buf);
}

/* ---- response building ---- */

static bool fill_result(igdb_game_list *list, size_t i, app_result *out) {
    memset(out, 0, sizeof *out);
    out->id           = igdb_game_list_id(list, i);
    out->rating       = -1.0;
    out->release_year = 0;

    const char *name = igdb_game_list_str(list, i, "name");
    if (name) {
        out->name = strdup(name);
        if (!out->name) return false;
    } else {
        out->name = strdup("Unknown game");
    }

    const char *url = igdb_game_list_str(list, i, "url");
    if (url) {
        out->url = strdup(url);
        if (!out->url) return false;
    }

    /* Extract cover URL */
    /* IGDB returns nested objects. Depending on how the library handles dotted
     * fields, "cover.image_id" might be accessible directly, or it might return
     * NULL. */
    const char *image_id = igdb_game_list_str(list, i, "cover.image_id");
    if (image_id) {
        printf("DEBUG: Found image_id: %s\n", image_id);
        char cover_buf[256];
        /* usewr t_cover_big (264x374) for high-res display */
        snprintf(cover_buf, sizeof cover_buf, "https://images.igdb.com/igdb/image/upload/t_cover_big/%s.jpg", image_id);
        out->cover_url = strdup(cover_buf);
        if (!out->cover_url) return false;
    } else {
        printf("DEBUG: No image_id found for game %llu (name=%s)\n", (unsigned long long)out->id, out->name ? out->name : "?");
    }

    int ok = 0;
    double rating = igdb_game_list_double(list, i, "rating", &ok);
    if (ok) out->rating = rating;

    double ts = igdb_game_list_double(list, i, "first_release_date", &ok);
    if (ok && ts > 0.0) {
        const double seconds_per_year = 60.0 * 60.0 * 24.0 * 365.2425;
        out->release_year = (int)(1970.0 + ts / seconds_per_year);
    }
    return true;
}

static bool convert_list_to_response(igdb_game_list *list,
                                     app_response *resp) {
    size_t n = igdb_game_list_count(list);
    resp->items = n ? calloc(n, sizeof *resp->items) : NULL;
    if (n && !resp->items) return false;

    for (size_t i = 0; i < n; i++) {
        if (!fill_result(list, i, &resp->items[resp->count])) {
            app_response_free(resp);
            return false;
        }
        resp->count++;
    }
    return true;
}

/* ---- worker loop ---- */

static void worker_loop(void *arg) {
    worker *w = arg;

    while (w->running) {
        app_request req = {0};
        if (!app_state_pop_request(w->state, &req)) break;
        if (!w->running) { app_request_reset(&req); break; }

        app_response resp = {0};
        resp.request = req;
        memset(&req, 0, sizeof req);

        char *apicalypse = NULL;
        if (resp.request.kind == APP_SEARCH_BY_TEXT) {
            char *escaped = escape_search_term(resp.request.query);
            if (!escaped) {
                resp.error = strdup("out of memory building search");
                goto push;
            }
            app_request tmp = resp.request;
            tmp.query = escaped;
            apicalypse = build_query(&tmp);
            free(escaped);
        } else {
            apicalypse = build_query(&resp.request);
        }

        if (!apicalypse) {
            resp.error = strdup("query too long");
            goto push;
        }

        igdb_game_list *list = NULL;
        igdb_err err = igdb_games_query(w->client, apicalypse, &list);
        free(apicalypse);

        if (err != IGDB_OK) {
            const char *msg = igdb_last_error();
            resp.error = strdup(msg ? msg : "IGDB request failed");
            goto push;
        }

        if (!convert_list_to_response(list, &resp)) {
            resp.error = strdup("out of memory converting results");
        }
        // igdb_game_list_free(list);

    push:
        if (!app_state_push_response(w->state, &resp)) {
            app_response_free(&resp);
            break;
        }
    }
}

/* ---- lifecycle ---- */

worker *worker_start(app_state *state) {
    if (!state) return NULL;

    igdb_credentials creds = {
        .client_id     = getenv("IGDB_CLIENT_ID"),
        .client_secret = getenv("IGDB_CLIENT_SECRET"),
        .access_token  = getenv("IGDB_ACCESS_TOKEN"),
    };

    igdb_client *client = igdb_client_new(&creds);
    if (!client) {
        fprintf(stderr, "worker: igdb_client_new: %s\n", igdb_last_error());
        return NULL;
    }

    worker *w = calloc(1, sizeof *w);
    if (!w) { igdb_client_free(client); return NULL; }
    w->state   = state;
    w->client  = client;
    w->running = true;

    w->thread = platform_thread_new();
    if (!w->thread
        || !platform_thread_start(w->thread, worker_loop, w)) {
        platform_thread_free(w->thread);
        igdb_client_free(client);
        free(w);
        return NULL;
    }
    return w;
}

void worker_stop(worker *w) {
    if (!w) return;
    w->running = false;
    app_state_shutdown(w->state);
    platform_thread_join(w->thread);
    platform_thread_free(w->thread);
    igdb_client_free(w->client);
    free(w);
}
