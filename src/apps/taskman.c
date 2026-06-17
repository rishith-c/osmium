#include "taskman.h"
#include "compositor.h"
#include "gfx.h"
#include "mem.h"

#define HEADER_H 26
#define ROW_H    24
#define PAD      8
#define XBOX     16

#define TM_BG      rgb(238, 239, 244)
#define TM_HEADER  rgb(56, 64, 96)
#define TM_TEXT    rgb(30, 32, 40)
#define TM_TAG     rgb(120, 124, 134)
#define TM_ROWBD   rgb(214, 216, 224)
#define TM_XBG     rgb(208, 64, 64)
#define TM_XBD     rgb(150, 40, 40)
#define TM_WHITE   rgb(255, 255, 255)

/* Append a NUL-terminated string into buf at *o, bounded by cap. */
static void put_str(char *buf, int cap, int *o, const char *s) {
    while (*s && *o < cap - 1) buf[(*o)++] = *s++;
    buf[*o] = 0;
}

/* Append a non-negative integer into buf at *o, bounded by cap. */
static void put_int(char *buf, int cap, int *o, int v) {
    char tmp[12];
    int k = 0;
    if (v == 0) tmp[k++] = '0';
    while (v > 0 && k < (int)sizeof(tmp)) { tmp[k++] = (char)('0' + v % 10); v /= 10; }
    while (k > 0 && *o < cap - 1) buf[(*o)++] = tmp[--k];
    buf[*o] = 0;
}

static void taskman_draw(window_t *w) {
    surface_t *s = &w->content;
    gfx_clear(s, TM_BG);

    /* header: "Open windows: N" */
    gfx_fill_rect(s, 0, 0, s->width, HEADER_H, TM_HEADER);
    char hdr[32];
    int o = 0;
    put_str(hdr, sizeof(hdr), &o, "Open windows: ");
    put_int(hdr, sizeof(hdr), &o, comp_count());
    gfx_text(s, PAD, (HEADER_H - FONT_H) / 2, hdr, TM_WHITE);

    /* one row per window, skipping our own */
    int y = HEADER_H + 4;
    int n = comp_count();
    for (int i = 0; i < n; i++) {
        window_t *win = comp_at(i);
        if (win == w) continue;
        if (y + ROW_H > s->height) break;

        gfx_rect(s, PAD, y, s->width - 2 * PAD, ROW_H, TM_ROWBD);

        int ty = y + (ROW_H - FONT_H) / 2;
        const char *title = win->title ? win->title : "(untitled)";
        gfx_text(s, PAD + 6, ty, title, TM_TEXT);

        const char *tag = !win->visible ? "[min]" : (win->focused ? "[focused]" : "");
        if (tag[0]) {
            int tagx = PAD + 6 + ((int)kstrlen(title) + 1) * FONT_W;
            gfx_text(s, tagx, ty, tag, TM_TAG);
        }

        /* red close box on the right */
        int bx = s->width - PAD - 4 - XBOX;
        int by = y + (ROW_H - XBOX) / 2;
        gfx_fill_rect(s, bx, by, XBOX, XBOX, TM_XBG);
        gfx_rect(s, bx, by, XBOX, XBOX, TM_XBD);
        gfx_text(s, bx + (XBOX - FONT_W) / 2, by + (XBOX - FONT_H) / 2, "X", TM_WHITE);

        y += ROW_H;
    }
}

static void taskman_event(window_t *w, const input_event_t *ev) {
    if (ev->type != EV_MOUSE_BUTTON || ev->button != MOUSE_LEFT || !ev->pressed)
        return;

    surface_t *s = &w->content;
    int y = HEADER_H + 4;
    int n = comp_count();
    for (int i = 0; i < n; i++) {
        window_t *win = comp_at(i);
        if (win == w) continue;
        if (y + ROW_H > s->height) break;

        if (ev->my >= y && ev->my < y + ROW_H) {
            int bx = s->width - PAD - 4 - XBOX;
            int by = y + (ROW_H - XBOX) / 2;
            if (ev->mx >= bx && ev->mx < bx + XBOX &&
                ev->my >= by && ev->my < by + XBOX) {
                /* close box: never our own window (skipped above) */
                comp_remove(win);
                window_destroy(win);
            } else {
                /* elsewhere on row: raise and restore */
                comp_raise(win);
                win->visible = true;
            }
            return;
        }

        y += ROW_H;
    }
}

window_t *taskman_window_create(int x, int y) {
    window_t *w = window_create("Tasks", 360, 300, x, y);
    if (!w) return NULL;
    w->user = NULL;
    w->on_draw = taskman_draw;
    w->on_event = taskman_event;
    return w;
}
