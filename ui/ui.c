#include "ui.h"
#include "app_model.h"
#include "app_state.h"
#include "platform_threads.h"
#include "covers.h"

#include "raylib.h"

#include <ctype.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- layout constants ---- */
#define PAD 12
#define SEARCH_BOX_H 44
#define ROW_H 120
#define TITLE_FONT_SIZE 20
#define BODY_FONT_SIZE 16
#define SMALL_FONT_SIZE 14
#define DEBOUNCE_MS 500
#define PAGE_SIZE 20

/* ---- internal state ---- */

typedef enum {
    MODE_TEXT = 0,        /* relevance search; matches APP_SEARCH_BY_TEXT */
    MODE_FILTER,          /* rating/year filter; matches APP_SEARCH_BY_FILTER */
} ui_mode;

typedef struct {
    ui_config     cfg;
    app_state    *state;
    covers       *covers;
    ui_mode       mode;

    /* search box */
    char          search[256];
    size_t        search_len;
    bool          search_focused;
    unsigned long long last_edt_ms;

    /* filter values */
    float         rating_min;      /* -1 ... 100, -1 = unset */
    float         rating_max;
    int           year_min;        /* 0 = unset */
    int           year_max;

    /* pending request: what we last pushed, so we can discard stale
     * responses by comparing against app_state_current()->request. */
    app_request   pending;
    bool          has_pending;
    bool          loading_more;

    /* scroll position of the result list, in rows */
    int           scroll_rows;

    /* status */
    char          status[256];      /* error or "N results"; empty = none */
    float         scroll_speed;

    /* Pagination */
    int           current_page;
} ui_state;

static ui_state g_ui;

/* ---- helpers ---- */

static void set_status(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_ui.status, sizeof g_ui.status, fmt, ap);
    va_end(ap);
}

static app_filters collect_filters(void) {
    app_filters f;
    memset(&f, 0, sizeof f);
    f.rating_min = g_ui.rating_min;
    f.rating_max = g_ui.rating_max;
    f.year_min   = g_ui.year_min;
    f.year_max   = g_ui.year_max;

    return f;
}

static bool remember_pending(const app_request *req) {
    /* Copy into g_ui.pending so we keep a record even after the push
     * transfers ownership */
    app_request_reset(&g_ui.pending);
    g_ui.pending.kind      = req->kind;
    g_ui.pending.limit     = req->limit;
    g_ui.pending.offset    = req->offset;
    g_ui.pending.filters   = req->filters;
    if (req->query) {
        g_ui.pending.query = strdup(req->query);
        if (!g_ui.pending.query) return false;
    }
    g_ui.has_pending = true;
    return true;
}

static void enqueue_search(void) {
    app_request req = {0};
    size_t offset = (size_t)g_ui.current_page * PAGE_SIZE;

    if (g_ui.mode == MODE_TEXT) {
        if (g_ui.search_len == 0) return;   /* nothing to search */
        if (!app_request_init_text(&req, g_ui.search, PAGE_SIZE, offset)) {
            set_status("Out of Memory");
            return;
        }
    } else {
        app_filters f = collect_filters();
        if (!app_request_init_filter(&req, &f, PAGE_SIZE, offset)) {
            set_status("Out of Memory");
            return;
        }
    }

    /* If we already have a pending request that is identical, don't
     * push a duplicate - the worker would just run out the same query. */
    if (g_ui.has_pending && app_request_equals(&g_ui.pending, &req)) {
        app_request_reset(&req);
        return;
    }

    if (!remember_pending(&req)) {
        app_request_reset(&req);
        set_status("Out of Memory");
        return;
    }

    if (!app_state_push_request(g_ui.state, &req)) {
        /* push failed: shutdown in progress. Drop and reset. */
        app_request_reset(&req);
        app_request_reset(&g_ui.pending);
        g_ui.has_pending = false;
        set_status("SHutting down");
        return;
    }
    g_ui.has_pending = true;
    g_ui.scroll_rows = 0;
    set_status("Searching...");
}

static void change_page(int delta) {
    int next_page = g_ui.current_page + delta;
    if (next_page < 0) return;     // Don't go before page 0

    g_ui.current_page = next_page;
    g_ui.scroll_rows = 0;          // Reset scroll when changing pages
    enqueue_search();
}

static void handle_input(void) {
    /* Text input goes into the search box when focused. Raylib's
     * GetCharPressed drains the input queue once per frame. */
    if (g_ui.search_focused) {
        int c;
        while ((c = GetCharPressed()) != 0) {
            if (c >= 32 && c < 127
                && g_ui.search_len + 1 < sizeof g_ui.search) {
                g_ui.search[g_ui.search_len++] = (char)c;
                g_ui.search[g_ui.search_len]   = '\0';
                g_ui.last_edt_ms = platform_now_ms();
            }
        }
        if (IsKeyPressed(KEY_BACKSPACE) && g_ui.search_len > 0) {
            g_ui.search[--g_ui.search_len] = '\0';
            g_ui.last_edt_ms = platform_now_ms();
        }
        if (IsKeyPressed(KEY_ENTER)) {
            g_ui.current_page = 0;    // Reset to page 1 on new search
            enqueue_search();
            /* Suppress further debounce until the next edit. */
            g_ui.last_edt_ms = 0;
        }
    }

    /* Focus toggle: click inside the box focuses, click outside blurs. */
    Rectangle box = {
        (float)PAD, (float)PAD,
        (float)(g_ui.cfg.width - 2+PAD - 100), SEARCH_BOX_H
    };
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        g_ui.search_focused = CheckCollisionPointRec(GetMousePosition(), box);
    }

    /* Keyboard focus shortcut */
    if (IsKeyPressed(KEY_SLASH) && !g_ui.search_focused) {
        g_ui.search_focused = true;
    }

    /* Mode toggle. */
    if (IsKeyPressed(KEY_TAB)) {
        g_ui.mode = (g_ui.mode == MODE_TEXT) ? MODE_FILTER : MODE_TEXT;
    }

    /* Filter sliders: only meaningful in MODE_FILTER. */
    if (g_ui.mode == MODE_FILTER) {
        int y = PAD + SEARCH_BOX_H + PAD;
        int year_y = y + 60;

        Rectangle rmin = { (float)PAD, (float)(y + 32), 200, 20 };
        Rectangle rmax = { (float)(PAD + 240), (float)(y + 32), 200, 20 };

        /* rating_min slider. */
        if (CheckCollisionPointRec(GetMousePosition(), rmin) && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            g_ui.rating_min = (((float)GetMouseX() - rmin.x) / rmin.width) * 100.0f;
            if (g_ui.rating_min < 0) g_ui.rating_min = 0.0f;
            if (g_ui.rating_min > 100) g_ui.rating_min = 100.0f;
        }
        /* rating_max slider. */
        if (CheckCollisionPointRec(GetMousePosition(), rmax) && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            g_ui.rating_max = (((float)GetMouseX() - rmax.x) / rmax.width) * 100.0f;
            if (g_ui.rating_max < 0) g_ui.rating_max = 0.0f;
            if (g_ui.rating_max > 100) g_ui.rating_max = 100.0f;
        }

        /* Year Sliders (mapped to 1970 - 2030) */
        Rectangle ymin = { (float)PAD, (float)(year_y + 32), 200, 20 };
        Rectangle ymax = { (float)(PAD + 240), (float)(year_y + 32), 200, 20 };

        if (CheckCollisionPointRec(GetMousePosition(), ymin) && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            float ratio = ((float)GetMouseX() - ymin.x) / ymin.width;
            if (ratio < 0.0f) ratio = 0.0f;
            if (ratio > 1.0f) ratio = 1.0f;
            g_ui.year_min = 1970 + (int)(ratio * 60.0f);
        }
        if(CheckCollisionPointRec(GetMousePosition(), ymax) && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            float ratio = ((float)GetMouseX() - ymax.x) / ymax.width;
            if (ratio < 0.0f) ratio = 0.0f;
            if (ratio > 1.0f) ratio = 1.0f;
            g_ui.year_max = 1970 + (int)(ratio * 60.0f);
        }


        /* "Apply" button, so filter changes only on search demand. */
        Rectangle apply = {
            (float)PAD, (float)(year_y + 60), 100, 32
        };
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(), apply)) {
            enqueue_search();
        }
    }

    /* Debounce: if 300 ms have passed since the last keystroke and the
     * box has content, issue a search. Only in MODE_TEXT — filter mode
     * uses the Apply button. */
    if (g_ui.mode == MODE_TEXT && g_ui.search_focused && g_ui.last_edt_ms != 0 && platform_now_ms() - g_ui.last_edt_ms >= DEBOUNCE_MS) {
        g_ui.current_page = 0;    // Reset to page 1 on new search.
        enqueue_search();
        g_ui.last_edt_ms = 0;
    }

    /* Scroll wheel scrolls the results list. */
    float wheel = GetMouseWheelMove();
    if (wheel != 0.0f) {
        g_ui.scroll_rows -= (int)(wheel * 3.0f);
        if (g_ui.scroll_rows < 0) g_ui.scroll_rows = 0;
    }

    /* Escape: clear focus. */
    if (IsKeyPressed(KEY_ESCAPE)) {
        g_ui.search_focused = false;
    }
}

static void poll_worker(void) {
    const app_response *resp = app_state_poll_response(g_ui.state);
    if (!resp) return;

    // if (!g_ui.has_pending
    //     || !app_request_equals(&resp->request, &g_ui.pending)) {
    //     /* Stale response; current has been replaced, which is what we
    //      * want — the previous one was more stale still. Nothing to do
    //      * with `resp`; the state owns it. */
    //     printf("DEBUG[ui]: Discarding response because has_pending is false.\n");
    //     return;
    // }
    if (!g_ui.has_pending) {
        return;
    }


    if (!app_request_equals(&resp->request, &g_ui.pending)) {
        return;
    }

    g_ui.has_pending = false;

    if (resp->error) {
        set_status("Error: %s", resp->error);
    } else {
        set_status("%zu results", resp->count);
    }
}

static void draw_search_box(void) {
    Rectangle box = {
        (float)PAD, (float)PAD,
        (float)(g_ui.cfg.width - 2*PAD - 170), SEARCH_BOX_H
    };
    DrawRectangleRec(box, LIGHTGRAY);
    if (g_ui.search_focused) DrawRectangleLinesEx(box, 2, DARKBLUE);

    const char *display = g_ui.search_len ? g_ui.search : "Search games...";
    Color color = g_ui.search_len ? BLACK : GRAY;
    DrawText(display, (int)box.x + 12, (int)box.y + 14,
             TITLE_FONT_SIZE, color);

    /* Right-hand buttons: mode + apply. */
    Rectangle mode_btn = {
        (float)(g_ui.cfg.width - PAD - 90), (float)PAD, 90, SEARCH_BOX_H
    };
    Color mode_col = (g_ui.mode == MODE_TEXT) ? DARKGREEN : DARKBLUE;
    DrawRectangleRec(mode_btn, mode_col);

    const char *btn_text = (g_ui.mode == MODE_TEXT) ? "Open Filters" : "Close Filters";

    /* Measure and center text */
    int text_w = MeasureText(btn_text, SMALL_FONT_SIZE);
    int text_x = (int)mode_btn.x + (int)((mode_btn.width - (float)text_w) / 2);
    int text_y = (int)mode_btn.y + (int)((mode_btn.height - SMALL_FONT_SIZE) / 2);

    DrawText(btn_text, text_x, text_y, SMALL_FONT_SIZE, RAYWHITE);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(), mode_btn)) {
        g_ui.mode = (g_ui.mode == MODE_TEXT) ? MODE_FILTER : MODE_TEXT;

        if (g_ui.mode == MODE_TEXT) {
            g_ui.search_focused = true;
        }
    }
}

static void draw_filters(void) {
    if (g_ui.mode != MODE_FILTER) return;

    int y = PAD + SEARCH_BOX_H + PAD;
    int year_y = y + 60;

    /* ---- Rating Row ----*/
    DrawText("Rating", PAD, y, BODY_FONT_SIZE, DARKGRAY);

    /* Only show the number if it's set to (>= 0), otherwise show "--" */
    const char *min_str = (g_ui.rating_min >= 0.0f) ? TextFormat("%.0f", g_ui.rating_min) : "--";
    const char *max_str = (g_ui.rating_max >= 0.0f) ? TextFormat("%.0f", g_ui.rating_max) : "--";

    DrawText(min_str, PAD, y + 22, SMALL_FONT_SIZE, BLACK);
    DrawText(max_str, PAD + 240, y + 22, SMALL_FONT_SIZE, BLACK);

    /* Tracks */
    DrawRectangle(PAD, y + 32, 200, 4, LIGHTGRAY);
    DrawRectangle(PAD + 240, y + 22, 200, 4, LIGHTGRAY);

    /* Knobs (Only Draw if set) */
    if (g_ui.rating_min >= 0.0f) {
        int kx = PAD + (int)((g_ui.rating_min / 100.0f) * 200.0f);
        DrawCircle(kx, y + 34, 8, DARKBLUE);
    }
    if (g_ui.rating_max >= 0.0f) {
        int kx = PAD + 240 + (int)((g_ui.rating_max / 100.0f) * 200.0f);
        DrawCircle(kx, y + 24, 8, DARKBLUE);
    }

    /*---- Year Row ----*/
    DrawText("Year", PAD, year_y, BODY_FONT_SIZE, DARKGRAY);

    const char *ymin_str = (g_ui.year_min > 0) ? TextFormat("%d", g_ui.year_min) : "--";
    const char *ymax_str = (g_ui.year_max > 0) ? TextFormat("%d", g_ui.year_max) : "--";

    DrawText(ymin_str, PAD, year_y + 22, SMALL_FONT_SIZE, BLACK);
    DrawText(ymax_str, PAD + 240, year_y + 22, SMALL_FONT_SIZE, BLACK);

    /* slider tracks are drawn exactly the same was with the Rating sliders */
    DrawRectangle(PAD, year_y + 32, 200, 4, LIGHTGRAY);
    DrawRectangle(PAD + 240, year_y + 32, 200, 4, LIGHTGRAY);

    /* Year Knobs (Map 0-60 to 1970-2030) */
    if (g_ui.year_min > 0) {
        float ratio = (float)(g_ui.year_min - 1970) / 60.0f;
        int kx = PAD + (int)(ratio * 200.0f);
        DrawCircle(kx, year_y + 34, 8, DARKBLUE);
    }
    if (g_ui.year_max > 0) {
        float ratio = (float)(g_ui.year_max - 1970) / 60.0f;
        int kx = PAD + (int)(ratio * 200.0f);
        DrawCircle(kx, year_y + 34, 8, DARKBLUE);
    }

    /*---- Apply Button ----*/
    Rectangle apply = { (float)PAD, (float)(year_y + 60), 100, 32 };
    DrawRectangleRec(apply, DARKGREEN);
    DrawText("Apply", (int)apply.x + 24, (int)apply.y + 8, BODY_FONT_SIZE, RAYWHITE);
}

static void draw_results(const app_response *resp) {
    int top = PAD + SEARCH_BOX_H + PAD + (g_ui.mode == MODE_FILTER ? 240 : 0);

    if (!resp || resp->count == 0) {
        DrawText(g_ui.status[0] ? g_ui.status : "No Results Yet", PAD,
                 top, BODY_FONT_SIZE, DARKGRAY);
        return;
    }

    int visible_rows = (g_ui.cfg.height - top - PAD) / ROW_H;
    int max_scroll = (int)resp->count - visible_rows;
    if (max_scroll < 0) max_scroll = 0;
    if (g_ui.scroll_rows > max_scroll) g_ui.scroll_rows = max_scroll;

    int first = g_ui.scroll_rows;
    int last = first + visible_rows;
    if (last > (int)resp->count) last = (int)resp->count;

    for (int i = first; i < last; i++) {
        const app_result *r = &resp->items[i];
        int y = top + (i - first) * ROW_H;

        /* Define the clickable area for this row */
        Rectangle row_bounds = { (float)PAD, (float)y, (float)(g_ui.cfg.width - 2*PAD), (float)(ROW_H - 4) };
        bool is_hovered = CheckCollisionPointRec(GetMousePosition(), row_bounds);

        /* Highlight the row if the mouse is over it */
        Color bg_color = is_hovered ? LIGHTGRAY : RAYWHITE;
        Color border_color = is_hovered ? DARKGRAY : LIGHTGRAY;

        DrawRectangle(PAD, y, g_ui.cfg.width - 2*PAD, ROW_H - 4, bg_color);
        DrawRectangleLines(PAD, y, g_ui.cfg.width - 2 *PAD, ROW_H - 4, border_color);

        /* Check for click */
        if (is_hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (r->url) {
                platform_open_url(r->url);
            }
        }

        /* Row Background */
        DrawRectangle(PAD, y, g_ui.cfg.width - 2*PAD, ROW_H - 4, RAYWHITE);
        DrawRectangleLines(PAD, y, g_ui.cfg.width - 2*PAD, ROW_H - 4, LIGHTGRAY);

        /* ---- Cover Art ---- */
        int img_size = ROW_H - 20;     // Fit inside the row with 10px padding
        if (r->cover_url) {
            Texture2D tex = covers_get(g_ui.covers, r->cover_url);
            if (tex.id != 0) {
                Rectangle src = { 0, 0, (float)tex.width, (float)tex.height };
                Rectangle dst = { (float)PAD + 10, (float)y + 10, (float)img_size, (float)img_size };
                DrawTexturePro(tex, src, dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
            } else {
                /* Placeholder while downloading */
                DrawRectangle(PAD + 10, y + 10, img_size, img_size, LIGHTGRAY);
                DrawText("...", PAD + 10 + img_size/2 - 5, y + 10 + img_size/2 - 10, 20, GRAY);
            }
        }

        /* Shift Text to the Right */
        int text_x = PAD + 10 + img_size + 15;    // 15px gap between image and text

        DrawText(r->name ? r->name : "(no title)", text_x, y + 16, TITLE_FONT_SIZE, BLACK);

        char meta[128];
        if (r->release_year > 0) {
            if (r->rating >= 0.0) {
                snprintf(meta, sizeof meta, "%d . %.1f/100", r->release_year, r->rating);
            } else {
                snprintf(meta, sizeof meta, "%d . N/A", r->release_year);
            }
        } else {
            if (r->rating >= 0.0) {
                snprintf(meta, sizeof meta, "%.1f/100", r->rating);
            } else {
                snprintf(meta, sizeof meta, "N/A");
            }
        }
        DrawText(meta, text_x, y + 44, SMALL_FONT_SIZE, DARKGRAY);

        /* IGDB URL as footer */
        if (r->url) {
            int url_width = MeasureText(r->url, 12);
            DrawText(r->url, g_ui.cfg.width - PAD - url_width - 16, y + 76, 12, GRAY);
        }
    }

    int page_y = g_ui.cfg.height - 40;
    int btn_w = 100;
    int btn_h = 30;

    /* Only show pages if results exist (whether in Text or Filter Mode) */
    if (resp->count > 0) {
        Rectangle prev_btn = { (float)PAD, (float)page_y, (float)btn_w, (float)btn_h };
        Rectangle next_btn = { (float)(PAD + btn_w + 20), (float)page_y, (float)btn_w, (float)btn_h };

        /* Draw Prev Button */
        bool has_prev = g_ui.current_page > 0;
        DrawRectangleRec(prev_btn, has_prev ? DARKGRAY : LIGHTGRAY);
        DrawText("< Prev", (int)prev_btn.x + 20, (int)prev_btn.y + 8, SMALL_FONT_SIZE, RAYWHITE);

        /* Draw Page Indicator */
        const char *page_text = TextFormat("Page %d", g_ui.current_page + 1);
        int text_w = MeasureText(page_text, BODY_FONT_SIZE);
        DrawText(page_text, (int)next_btn.x + btn_w + 20 - text_w/2, page_y + 8, BODY_FONT_SIZE, DARKGRAY);

        /* Draw Next Button */
        /* We assume if the page returned exactly PAGE_SIZE results, there might be a next page. */
        bool has_next = (resp->count == PAGE_SIZE);
        DrawRectangleRec(next_btn, has_next ? DARKGRAY : LIGHTGRAY);
        DrawText("Next >", (int)next_btn.x + 20, (int)next_btn.y + 8, SMALL_FONT_SIZE, RAYWHITE);

        /* Handle Clicks */
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (has_prev && CheckCollisionPointRec(GetMousePosition(), prev_btn)) {
                change_page(-1);
            }
            if (has_next && CheckCollisionPointRec(GetMousePosition(), prev_btn)) {
                change_page(1);
            }
        }
    }

    if (max_scroll > 0) {
        const char *hint = TextFormat("scroll %d/%d", g_ui.scroll_rows + 1, max_scroll + 1);
        DrawText(hint, g_ui.cfg.width - PAD - 120, g_ui.cfg.height - 24, SMALL_FONT_SIZE, GRAY);
    }
}

bool ui_init(const ui_config *cfg) {
    if (!cfg) return false;
    g_ui.cfg = *cfg;
    g_ui.state = NULL;
    g_ui.mode = MODE_TEXT;
    g_ui.search[0] = '\0';
    g_ui.search_len = 0;
    g_ui.search_focused = false;
    g_ui.rating_min = -1.0f;
    g_ui.rating_max = -1.0f;
    g_ui.year_min = 0;
    g_ui.year_max = 0;
    g_ui.has_pending = false;
    g_ui.scroll_rows = 0;
    g_ui.status[0] = '\0';
    g_ui.covers = covers_start();
    g_ui.current_page = 0;

    if (!g_ui.covers) {
        fprintf(stderr, "Failed to start covers module\n");
        return false;
    }

    SetConfigFlags(FLAG_VSYNC_HINT);
    InitWindow(cfg->width, cfg->height, cfg->title);
    SetTargetFPS(cfg->target_fps);
    if (!IsWindowReady()) return false;
    return true;
}

bool ui_should_close(void) {
    return WindowShouldClose();
}

void ui_frame(app_state *state) {
    g_ui.state = state;

    poll_worker();
    handle_input();
    covers_update(g_ui.covers);

    BeginDrawing();
    ClearBackground(RAYWHITE);

    draw_search_box();
    draw_filters();
    draw_results(app_state_current(state));

    EndDrawing();
}

void ui_shutdown(void) {
    covers_stop(g_ui.covers);
    app_request_reset(&g_ui.pending);
    CloseWindow();
}
