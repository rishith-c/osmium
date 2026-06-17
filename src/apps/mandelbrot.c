#include "mandelbrot.h"
#include "gfx.h"
#include "mem.h"

#define WIN_W   420
#define WIN_H   340
#define INFO_H  24
#define MAXITER 120

#define C_BAR   rgb(36, 38, 48)
#define C_BORDER rgb(20, 22, 28)
#define C_TEXT  rgb(238, 240, 248)

typedef struct {
    double    center_x;
    double    center_y;
    double    scale;     /* complex units per pixel */
    uint32_t *img;       /* view-area pixel buffer, view_w * view_h */
    int       view_w;
    int       view_h;
    bool      dirty;
} mandel_state_t;

/* Map an iteration count to an RGB color; in-set points (count == MAXITER)
 * render black. A cheap multi-channel gradient gives a smooth-ish palette. */
static uint32_t palette(int iter) {
    if (iter >= MAXITER) return rgb(0, 0, 0);
    /* t in 0..255 across the escape band */
    int t = (iter * 255) / MAXITER;
    int r = (t * 9) % 256;
    int g = (t * 5) % 256;
    int b = (t * 13 + 40) % 256;
    return rgb((uint8_t)r, (uint8_t)g, (uint8_t)b);
}

/* Escape-time iteration for a single pixel. */
static int escape(double cx, double cy) {
    double zx = 0.0, zy = 0.0;
    int i = 0;
    while (i < MAXITER && zx * zx + zy * zy <= 4.0) {
        double nx = zx * zx - zy * zy + cx;
        double ny = 2.0 * zx * zy + cy;
        zx = nx;
        zy = ny;
        i++;
    }
    return i;
}

static void render(mandel_state_t *st) {
    int vw = st->view_w, vh = st->view_h;
    for (int py = 0; py < vh; py++) {
        double cy = st->center_y + (py - vh / 2) * st->scale;
        uint32_t *row = st->img + (size_t)py * vw;
        for (int px = 0; px < vw; px++) {
            double cx = st->center_x + (px - vw / 2) * st->scale;
            row[px] = palette(escape(cx, cy));
        }
    }
}

static void mandel_event(window_t *w, const input_event_t *ev) {
    mandel_state_t *st = (mandel_state_t *)w->user;

    if (ev->type == EV_MOUSE_BUTTON && ev->pressed) {
        if (ev->my < INFO_H) return;          /* clicks on the info bar ignored */
        if (ev->button == MOUSE_LEFT) {
            /* recenter on the clicked complex point, then zoom in */
            int px = ev->mx;
            int py = ev->my - INFO_H;
            st->center_x += (px - st->view_w / 2) * st->scale;
            st->center_y += (py - st->view_h / 2) * st->scale;
            st->scale *= 0.5;
            st->dirty = true;
        } else if (ev->button == MOUSE_RIGHT) {
            st->scale *= 2.0;
            st->dirty = true;
        }
        return;
    }

    if (ev->type == EV_KEY_DOWN && (ev->ch == 'r' || ev->ch == 'R')) {
        st->center_x = -0.5;
        st->center_y = 0.0;
        st->scale = 3.0 / st->view_w;
        st->dirty = true;
    }
}

static void mandel_draw(window_t *w) {
    mandel_state_t *st = (mandel_state_t *)w->user;
    surface_t *s = &w->content;

    if (st->dirty) {
        render(st);
        st->dirty = false;
    }

    /* Blit the fractal buffer into the view area, below the info bar. */
    for (int y = 0; y < st->view_h; y++) {
        uint32_t *dst = s->pixels + (size_t)(y + INFO_H) * s->pitch;
        uint32_t *src = st->img + (size_t)y * st->view_w;
        kmemcpy(dst, src, (size_t)st->view_w * sizeof(uint32_t));
    }

    /* Info bar with a static hint (no libc / printf available). */
    gfx_fill_rect(s, 0, 0, s->width, INFO_H, C_BAR);
    gfx_hline(s, 0, INFO_H - 1, s->width, C_BORDER);
    gfx_text(s, 6, (INFO_H - FONT_H) / 2,
             "Mandelbrot - click to zoom in, right-click out, r=reset", C_TEXT);
}

static void mandel_close(window_t *w) {
    mandel_state_t *st = (mandel_state_t *)w->user;
    if (st) {
        kfree(st->img);
        kfree(st);
    }
}

window_t *mandelbrot_window_create(int x, int y) {
    window_t *w = window_create("Mandelbrot", WIN_W, WIN_H, x, y);
    if (!w) return NULL;

    mandel_state_t *st = (mandel_state_t *)kmalloc(sizeof(mandel_state_t));
    if (!st) { window_destroy(w); return NULL; }
    kmemset(st, 0, sizeof(*st));

    st->view_w = w->content_w;
    st->view_h = w->content_h - INFO_H;
    st->img = (uint32_t *)kmalloc((size_t)st->view_w * st->view_h * sizeof(uint32_t));
    if (!st->img) { kfree(st); window_destroy(w); return NULL; }

    st->center_x = -0.5;
    st->center_y = 0.0;
    st->scale = 3.0 / st->view_w;  /* whole set visible */
    st->dirty = true;

    w->user = st;
    w->on_event = mandel_event;
    w->on_draw = mandel_draw;
    w->on_close = mandel_close;
    return w;
}
