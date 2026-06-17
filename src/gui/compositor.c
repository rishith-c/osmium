#include "compositor.h"
#include "gfx.h"

#define TITLE_FOCUS   rgb(38, 92, 168)
#define TITLE_BLUR    rgb(86, 86, 96)
#define WIN_BORDER    rgb(18, 18, 24)
#define TITLE_TEXT    rgb(240, 240, 245)
#define CLOSE_BG      rgb(200, 72, 72)

static window_t *g_stack[MAX_WINDOWS];
static int       g_count;
static window_t *g_drag;
static int       g_drag_dx, g_drag_dy;
static int       g_screen_w = 4096, g_screen_h = 4096;

void comp_init(void) {
    g_count = 0;
    g_drag = NULL;
}

int comp_count(void) { return g_count; }
window_t *comp_at(int i) { return (i >= 0 && i < g_count) ? g_stack[i] : NULL; }
window_t *comp_focused(void) { return g_count ? g_stack[g_count - 1] : NULL; }

bool comp_add(window_t *w) {
    if (g_count >= MAX_WINDOWS) return false;
    for (int i = 0; i < g_count; i++) g_stack[i]->focused = false;
    g_stack[g_count++] = w;
    w->focused = true;
    return true;
}

void comp_remove(window_t *w) {
    int i = 0;
    while (i < g_count && g_stack[i] != w) i++;
    if (i == g_count) return;
    for (int j = i; j < g_count - 1; j++) g_stack[j] = g_stack[j + 1];
    g_count--;
    if (g_drag == w) g_drag = NULL;
    if (g_count) g_stack[g_count - 1]->focused = true;
}

void comp_raise(window_t *w) {
    int i = 0;
    while (i < g_count && g_stack[i] != w) i++;
    if (i == g_count) return;
    for (int j = i; j < g_count - 1; j++) g_stack[j] = g_stack[j + 1];
    g_stack[g_count - 1] = w;
    for (int k = 0; k < g_count; k++) g_stack[k]->focused = (g_stack[k] == w);
}

static int close_box(const window_t *w, int *cbx, int *cby, int *cb) {
    int side = TITLEBAR_H - 10;
    *cb = side;
    *cbx = w->x + window_outer_w(w) - side - 7;
    *cby = w->y + (TITLEBAR_H - side) / 2;
    return side;
}

/* minimize box: just left of the close box */
static void min_box(const window_t *w, int *mbx, int *mby, int *mb) {
    int cbx, cby, cb;
    int side = close_box(w, &cbx, &cby, &cb);
    *mb = side; *mby = cby; *mbx = cbx - side - 4;
}

static void focus_top_visible(void) {
    for (int i = g_count - 1; i >= 0; i--)
        if (g_stack[i]->visible) { comp_raise(g_stack[i]); return; }
}

static bool point_in(int px, int py, int x, int y, int w, int h) {
    return px >= x && py >= y && px < x + w && py < y + h;
}

/* topmost window whose outer rect contains the point, or NULL */
static window_t *window_at(int px, int py) {
    for (int i = g_count - 1; i >= 0; i--) {
        window_t *w = g_stack[i];
        if (!w->visible) continue;
        if (point_in(px, py, w->x, w->y, window_outer_w(w), window_outer_h(w)))
            return w;
    }
    return NULL;
}

static void dispatch_local(window_t *w, const input_event_t *ev) {
    if (!w->on_event) return;
    input_event_t local = *ev;
    local.mx = ev->mx - (w->x + BORDER);
    local.my = ev->my - (w->y + TITLEBAR_H);
    w->on_event(w, &local);
}

static void close_window(window_t *w) {
    comp_remove(w);
    window_destroy(w);
}

bool comp_handle_event(const input_event_t *ev) {
    switch (ev->type) {
    case EV_MOUSE_BUTTON:
        if (ev->button == MOUSE_LEFT && ev->pressed) {
            window_t *w = window_at(ev->mx, ev->my);
            if (!w) return false;
            comp_raise(w);
            int cbx, cby, cb;
            close_box(w, &cbx, &cby, &cb);
            if (point_in(ev->mx, ev->my, cbx, cby, cb, cb)) {
                close_window(w);
                return true;
            }
            int mbx, mby, mb;
            min_box(w, &mbx, &mby, &mb);
            if (point_in(ev->mx, ev->my, mbx, mby, mb, mb)) {
                w->visible = false;             /* minimize; taskbar restores it */
                focus_top_visible();
                return true;
            }
            if (ev->my < w->y + TITLEBAR_H) {   /* titlebar -> drag */
                g_drag = w;
                g_drag_dx = ev->mx - w->x;
                g_drag_dy = ev->my - w->y;
                return true;
            }
            dispatch_local(w, ev);              /* content */
            return true;
        }
        if (ev->button == MOUSE_LEFT && !ev->pressed) {
            if (g_drag) { g_drag = NULL; return true; }
        }
        {
            window_t *w = window_at(ev->mx, ev->my);
            if (w && ev->my >= w->y + TITLEBAR_H) { dispatch_local(w, ev); return true; }
        }
        return false;

    case EV_MOUSE_MOVE:
        if (g_drag) {
            int nx = ev->mx - g_drag_dx;
            int ny = ev->my - g_drag_dy;
            g_drag->x = CLAMP(nx, -(window_outer_w(g_drag) - 48), g_screen_w - 48);
            g_drag->y = CLAMP(ny, 0, g_screen_h - TITLEBAR_H);
            return true;
        }
        {
            window_t *w = window_at(ev->mx, ev->my);
            if (w && ev->my >= w->y + TITLEBAR_H) { dispatch_local(w, ev); return true; }
        }
        return false;

    case EV_KEY_DOWN:
    case EV_KEY_UP: {
        window_t *w = comp_focused();
        if (w && w->on_event) { w->on_event(w, ev); return true; }
        return false;
    }
    }
    return false;
}

void comp_update(double dt) {
    for (int i = 0; i < g_count; i++)
        if (g_stack[i]->visible && g_stack[i]->on_update)
            g_stack[i]->on_update(g_stack[i], dt);
}

static void draw_frame(surface_t *scr, window_t *w) {
    int ow = window_outer_w(w), oh = window_outer_h(w);
    uint32_t tcol = w->focused ? TITLE_FOCUS : TITLE_BLUR;

    /* soft drop shadow */
    gfx_fill_rect_blend(scr, w->x + 4, w->y + 4, ow, oh, rgb(0, 0, 0), 70);

    gfx_fill_rect(scr, w->x, w->y, ow, TITLEBAR_H, tcol);          /* titlebar */
    gfx_text(scr, w->x + 8, w->y + (TITLEBAR_H - FONT_H) / 2, w->title, TITLE_TEXT);

    int cbx, cby, cb;
    close_box(w, &cbx, &cby, &cb);
    gfx_fill_rect(scr, cbx, cby, cb, cb, CLOSE_BG);
    for (int k = 3; k < cb - 3; k++) {
        gfx_put(scr, cbx + k, cby + k, rgb(255, 255, 255));
        gfx_put(scr, cbx + cb - 1 - k, cby + k, rgb(255, 255, 255));
    }

    int mbx, mby, mb;
    min_box(w, &mbx, &mby, &mb);
    gfx_fill_rect(scr, mbx, mby, mb, mb, rgb(92, 112, 142));
    gfx_fill_rect(scr, mbx + 3, mby + mb - 5, mb - 6, 2, rgb(255, 255, 255));

    gfx_rect(scr, w->x, w->y, ow, oh, WIN_BORDER);                 /* outline */
}

void comp_render(surface_t *screen) {
    g_screen_w = screen->width;
    g_screen_h = screen->height;
    for (int i = 0; i < g_count; i++) {
        window_t *w = g_stack[i];
        if (!w->visible) continue;
        if (w->on_draw) w->on_draw(w);
        draw_frame(screen, w);
        gfx_blit(screen, &w->content, w->x + BORDER, w->y + TITLEBAR_H);
    }
}
