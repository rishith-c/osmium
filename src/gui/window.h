#ifndef OSMIUM_WINDOW_H
#define OSMIUM_WINDOW_H

#include "surface.h"
#include "input.h"

#define TITLEBAR_H 24
#define BORDER     1

typedef struct window {
    int      x, y;             /* outer top-left on screen */
    int      content_w;
    int      content_h;
    surface_t content;         /* owned content pixel buffer */
    const char *title;
    bool     visible;
    bool     focused;
    bool     maximized;
    int      workspace;        /* virtual desktop this window lives on */
    int      restore_x, restore_y, restore_cw, restore_ch;

    /* App callbacks (any may be NULL). */
    void (*on_event)(struct window *w, const input_event_t *local);
    void (*on_update)(struct window *w, double dt);
    void (*on_draw)(struct window *w);   /* render into w->content */
    void (*on_close)(struct window *w);

    void *user;                /* app-private state */
} window_t;

window_t *window_create(const char *title, int content_w, int content_h,
                        int x, int y);
void      window_destroy(window_t *w);

/* Outer dimensions including titlebar + borders. */
static inline int window_outer_w(const window_t *w) {
    return w->content_w + 2 * BORDER;
}
static inline int window_outer_h(const window_t *w) {
    return w->content_h + TITLEBAR_H + BORDER;
}

#endif /* OSMIUM_WINDOW_H */
