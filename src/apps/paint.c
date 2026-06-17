#include "paint.h"
#include "gfx.h"
#include "mem.h"

#define WIN_W   420
#define WIN_H   320
#define TOOLBAR 28
#define SWATCH  22
#define SW_GAP  4
#define NCOLORS 6

#define C_TOOLBAR rgb(48, 50, 60)
#define C_BORDER  rgb(20, 22, 28)
#define C_TEXT    rgb(238, 240, 248)
#define C_WHITE   rgb(255, 255, 255)

static const uint32_t PALETTE[NCOLORS] = {
    RGB(0, 0, 0),
    RGB(220, 60, 60),
    RGB(70, 150, 90),
    RGB(70, 110, 200),
    RGB(230, 200, 60),
    RGB(255, 255, 255),
};

typedef struct {
    uint32_t *canvas;     /* persistent drawing buffer, canvas_w * canvas_h */
    int       canvas_w;
    int       canvas_h;
    uint32_t  color;
    int       radius;
    int       last_x, last_y;
    bool      drawing;
} paint_state_t;

/* Rectangle of color swatch `i` within the toolbar. */
static void swatch_rect(int i, int *x, int *y, int *w, int *h) {
    *x = SW_GAP + i * (SWATCH + SW_GAP);
    *y = (TOOLBAR - SWATCH) / 2;
    *w = SWATCH;
    *h = SWATCH;
}

/* Rectangle of the "Clear" button at the right edge of the toolbar. */
static void clear_rect(int *x, int *y, int *w, int *h) {
    *w = 6 * FONT_W + 8;
    *h = SWATCH;
    *x = WIN_W - *w - SW_GAP;
    *y = (TOOLBAR - SWATCH) / 2;
}

static void canvas_fill(paint_state_t *st, uint32_t color) {
    int n = st->canvas_w * st->canvas_h;
    for (int i = 0; i < n; i++) st->canvas[i] = color;
}

/* Stamp a filled square of the brush at canvas coords (cx, cy). */
static void stamp(paint_state_t *st, int cx, int cy) {
    int r = st->radius;
    for (int dy = -r; dy <= r; dy++) {
        int y = cy + dy;
        if (y < 0 || y >= st->canvas_h) continue;
        for (int dx = -r; dx <= r; dx++) {
            int x = cx + dx;
            if (x < 0 || x >= st->canvas_w) continue;
            st->canvas[y * st->canvas_w + x] = st->color;
        }
    }
}

/* Stamp along the line from (x0,y0) to (x1,y1) for continuous strokes. */
static void stamp_line(paint_state_t *st, int x0, int y0, int x1, int y1) {
    int dx = x1 - x0, dy = y1 - y0;
    int adx = dx < 0 ? -dx : dx;
    int ady = dy < 0 ? -dy : dy;
    int steps = adx > ady ? adx : ady;
    if (steps == 0) { stamp(st, x1, y1); return; }
    for (int i = 0; i <= steps; i++) {
        int x = x0 + dx * i / steps;
        int y = y0 + dy * i / steps;
        stamp(st, x, y);
    }
}

static void paint_event(window_t *w, const input_event_t *ev) {
    paint_state_t *st = (paint_state_t *)w->user;

    if (ev->type == EV_MOUSE_BUTTON && ev->button == MOUSE_LEFT) {
        if (!ev->pressed) { st->drawing = false; return; }

        if (ev->my < TOOLBAR) {
            /* toolbar: select a swatch or hit Clear */
            for (int i = 0; i < NCOLORS; i++) {
                int x, y, sw, sh; swatch_rect(i, &x, &y, &sw, &sh);
                if (ev->mx >= x && ev->mx < x + sw &&
                    ev->my >= y && ev->my < y + sh) {
                    st->color = PALETTE[i];
                    return;
                }
            }
            int cx, cy, cw, ch; clear_rect(&cx, &cy, &cw, &ch);
            if (ev->mx >= cx && ev->mx < cx + cw &&
                ev->my >= cy && ev->my < cy + ch) {
                canvas_fill(st, C_WHITE);
            }
            return;
        }

        /* canvas area: begin a stroke */
        int cx = ev->mx;
        int cy = ev->my - TOOLBAR;
        stamp(st, cx, cy);
        st->drawing = true;
        st->last_x = cx;
        st->last_y = cy;
        return;
    }

    if (ev->type == EV_MOUSE_MOVE && st->drawing) {
        if (ev->my < TOOLBAR) return;
        int cx = ev->mx;
        int cy = ev->my - TOOLBAR;
        stamp_line(st, st->last_x, st->last_y, cx, cy);
        st->last_x = cx;
        st->last_y = cy;
    }
}

static void paint_draw(window_t *w) {
    paint_state_t *st = (paint_state_t *)w->user;
    surface_t *s = &w->content;

    /* Copy the persistent canvas into the content surface, row by row. */
    for (int y = 0; y < st->canvas_h; y++) {
        uint32_t *dst = s->pixels + (size_t)(y + TOOLBAR) * s->pitch;
        uint32_t *src = st->canvas + (size_t)y * st->canvas_w;
        kmemcpy(dst, src, (size_t)st->canvas_w * sizeof(uint32_t));
    }

    /* Toolbar background and separator. */
    gfx_fill_rect(s, 0, 0, s->width, TOOLBAR, C_TOOLBAR);
    gfx_hline(s, 0, TOOLBAR - 1, s->width, C_BORDER);

    /* Color swatches, highlighting the selected one. */
    for (int i = 0; i < NCOLORS; i++) {
        int x, y, sw, sh; swatch_rect(i, &x, &y, &sw, &sh);
        gfx_fill_rect(s, x, y, sw, sh, PALETTE[i]);
        uint32_t edge = (PALETTE[i] == st->color) ? C_TEXT : C_BORDER;
        gfx_rect(s, x, y, sw, sh, edge);
        if (PALETTE[i] == st->color) gfx_rect(s, x - 1, y - 1, sw + 2, sh + 2, edge);
    }

    /* Clear button. */
    int cx, cy, cw, ch; clear_rect(&cx, &cy, &cw, &ch);
    gfx_fill_rect(s, cx, cy, cw, ch, rgb(90, 70, 70));
    gfx_rect(s, cx, cy, cw, ch, C_BORDER);
    gfx_text(s, cx + 4, cy + (ch - FONT_H) / 2, "Clear", C_TEXT);
}

static void paint_close(window_t *w) {
    paint_state_t *st = (paint_state_t *)w->user;
    if (st) {
        kfree(st->canvas);
        kfree(st);
    }
}

window_t *paint_window_create(int x, int y) {
    window_t *w = window_create("Paint", WIN_W, WIN_H, x, y);
    if (!w) return NULL;

    paint_state_t *st = (paint_state_t *)kmalloc(sizeof(paint_state_t));
    if (!st) { window_destroy(w); return NULL; }
    kmemset(st, 0, sizeof(*st));

    st->canvas_w = w->content_w;
    st->canvas_h = w->content_h - TOOLBAR;
    st->canvas = (uint32_t *)kmalloc((size_t)st->canvas_w * st->canvas_h * sizeof(uint32_t));
    if (!st->canvas) { kfree(st); window_destroy(w); return NULL; }
    canvas_fill(st, C_WHITE);

    st->color = PALETTE[0];
    st->radius = 2;
    st->drawing = false;

    w->user = st;
    w->on_event = paint_event;
    w->on_draw = paint_draw;
    w->on_close = paint_close;
    return w;
}
