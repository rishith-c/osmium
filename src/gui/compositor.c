#include "compositor.h"
#include "gfx.h"
#include "theme.h"
#include "mem.h"

#define CLOSE_BG      rgb(200, 72, 72)   /* close box stays red across themes */

static window_t *g_stack[MAX_WINDOWS];
static int       g_count;
static int       g_ws;        /* current virtual desktop */
static window_t *g_drag;
static int       g_drag_dx, g_drag_dy;
static window_t *g_resize;                            /* window being corner-resized */
static int       g_rs_mx, g_rs_my, g_rs_cw, g_rs_ch;  /* cursor + content size at resize start */
static window_t *g_sd_saved[MAX_WINDOWS];             /* windows hidden by "show desktop" */
static int       g_sd_n;
static bool      g_sd_active;
static double    g_time;                              /* accumulated wall time (for double-click) */
static double    g_last_click_t;
static window_t *g_last_click_win;
static int       g_screen_w = 4096, g_screen_h = 4096;
static int       g_work_w = 4096, g_work_h = 4096;
static int       g_ds_x, g_ds_y, g_ds_cw, g_ds_ch;   /* window rect at drag start */

void comp_set_workarea(int w, int h) { g_work_w = w; g_work_h = h; }

void comp_init(void) {
    g_count = 0;
    g_ws = 0;
    g_drag = NULL;
    g_resize = NULL;
    g_time = 0;
    g_last_click_win = NULL;
}

int comp_count(void) { return g_count; }
window_t *comp_at(int i) { return (i >= 0 && i < g_count) ? g_stack[i] : NULL; }
int comp_workspace(void) { return g_ws; }

/* topmost window on the current workspace (for key focus), or NULL */
window_t *comp_focused(void) {
    for (int i = g_count - 1; i >= 0; i--)
        if (g_stack[i]->workspace == g_ws) return g_stack[i];
    return NULL;
}

bool comp_add(window_t *w) {
    if (g_count >= MAX_WINDOWS) return false;
    for (int i = 0; i < g_count; i++) g_stack[i]->focused = false;
    w->workspace = g_ws;
    g_stack[g_count++] = w;
    w->focused = true;
    g_sd_active = false; g_sd_n = 0;   /* window set changed: forget show-desktop state */
    return true;
}

void comp_remove(window_t *w) {
    int i = 0;
    while (i < g_count && g_stack[i] != w) i++;
    if (i == g_count) return;
    for (int j = i; j < g_count - 1; j++) g_stack[j] = g_stack[j + 1];
    g_count--;
    if (g_drag == w) g_drag = NULL;
    if (g_resize == w) g_resize = NULL;
    if (g_last_click_win == w) g_last_click_win = NULL;
    g_sd_active = false; g_sd_n = 0;   /* window set changed: forget show-desktop state */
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

/* Alt+Tab: bring the bottom-most visible window to the top (round-robins). */
void comp_cycle_focus(void) {
    for (int i = 0; i < g_count; i++)
        if (g_stack[i]->visible && g_stack[i]->workspace == g_ws) { comp_raise(g_stack[i]); return; }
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
        if (g_stack[i]->visible && g_stack[i]->workspace == g_ws) { comp_raise(g_stack[i]); return; }
}

void comp_set_workspace(int n) {
    if (n < 0 || n >= WORKSPACES || n == g_ws) return;
    g_ws = n;
    g_drag = NULL;          /* don't carry a drag across desktops */
    focus_top_visible();    /* focus a window on the newly shown desktop */
}

void comp_send_to_workspace(window_t *w, int n) {
    if (!w || n < 0 || n >= WORKSPACES) return;
    w->workspace = n;
}

/* minimize every visible window on the current desktop; toggle restores them */
void comp_toggle_show_desktop(void) {
    if (!g_sd_active) {
        g_sd_n = 0;
        for (int i = 0; i < g_count; i++)
            if (g_stack[i]->workspace == g_ws && g_stack[i]->visible) {
                g_stack[i]->visible = false;
                g_sd_saved[g_sd_n++] = g_stack[i];
            }
        g_sd_active = true;
    } else {
        for (int i = 0; i < g_sd_n; i++) g_sd_saved[i]->visible = true;
        g_sd_n = 0;
        g_sd_active = false;
        focus_top_visible();
    }
}
bool comp_show_desktop_active(void) { return g_sd_active; }

/* maximize box: left of the minimize box */
static void max_box(const window_t *w, int *mxx, int *mxy, int *mxs) {
    int mbx, mby, mb; min_box(w, &mbx, &mby, &mb);
    *mxs = mb; *mxy = mby; *mxx = mbx - mb - 4;
}

/* reallocate a window's content surface to a new size (drawing clips to bounds,
 * so apps adapt automatically) */
static void resize_content(window_t *w, int nw, int nh) {
    uint32_t *np = (uint32_t *)kmalloc((size_t)nw * nh * 4);
    if (!np) return;
    kmemset(np, 0, (size_t)nw * nh * 4);
    kfree(w->content.pixels);
    w->content.pixels = np;
    w->content.width = nw; w->content.height = nh; w->content.pitch = nw;
    w->content_w = nw; w->content_h = nh;
}

/* snap a dragged window to an edge; the maximize button restores the pre-drag rect */
static void snap_to(window_t *w, int nx, int ny, int ncw, int nch) {
    w->restore_x = g_ds_x; w->restore_y = g_ds_y;
    w->restore_cw = g_ds_cw; w->restore_ch = g_ds_ch;
    w->x = nx; w->y = ny;
    resize_content(w, ncw, nch);
    w->maximized = true;
}

static void toggle_maximize(window_t *w) {
    if (!w->maximized) {
        w->restore_x = w->x; w->restore_y = w->y;
        w->restore_cw = w->content_w; w->restore_ch = w->content_h;
        w->x = 0; w->y = 0;
        resize_content(w, g_work_w - 2 * BORDER, g_work_h - TITLEBAR_H - BORDER);
        w->maximized = true;
    } else {
        resize_content(w, w->restore_cw, w->restore_ch);
        w->x = w->restore_x; w->y = w->restore_y;
        w->maximized = false;
    }
}

static bool point_in(int px, int py, int x, int y, int w, int h) {
    return px >= x && py >= y && px < x + w && py < y + h;
}

/* topmost window whose outer rect contains the point, or NULL */
static window_t *window_at(int px, int py) {
    for (int i = g_count - 1; i >= 0; i--) {
        window_t *w = g_stack[i];
        if (!w->visible || w->workspace != g_ws) continue;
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
            int xx, yy, ss;
            max_box(w, &xx, &yy, &ss);
            if (point_in(ev->mx, ev->my, xx, yy, ss, ss)) {
                toggle_maximize(w);
                return true;
            }
            if (!w->maximized) {                                 /* bottom-right grip -> resize */
                int ow = window_outer_w(w), oh = window_outer_h(w);
                if (point_in(ev->mx, ev->my, w->x + ow - 14, w->y + oh - 14, 14, 14)) {
                    g_resize = w;
                    g_rs_mx = ev->mx; g_rs_my = ev->my;
                    g_rs_cw = w->content_w; g_rs_ch = w->content_h;
                    return true;
                }
            }
            if (ev->my < w->y + TITLEBAR_H) {                    /* titlebar */
                if (w == g_last_click_win && (g_time - g_last_click_t) < 0.4) {
                    toggle_maximize(w);          /* double-click -> maximize / restore */
                    g_last_click_win = NULL;
                    return true;
                }
                g_last_click_win = w; g_last_click_t = g_time;
                if (!w->maximized) {             /* single click -> start a move-drag */
                    g_drag = w;
                    g_drag_dx = ev->mx - w->x;
                    g_drag_dy = ev->my - w->y;
                    g_ds_x = w->x; g_ds_y = w->y;
                    g_ds_cw = w->content_w; g_ds_ch = w->content_h;
                }
                return true;
            }
            dispatch_local(w, ev);              /* content */
            return true;
        }
        if (ev->button == MOUSE_LEFT && !ev->pressed) {
            if (g_resize) { g_resize = NULL; return true; }
            if (g_drag) {
                window_t *d = g_drag; g_drag = NULL;
                int ww = g_work_w, wh = g_work_h, half = ww / 2, mid = wh / 2;
                int ch = wh - TITLEBAR_H - BORDER;          /* full-height content */
                int qh = mid - TITLEBAR_H - BORDER;         /* half-height (quarter tile) */
                int CZ = 40;                                /* corner zone */
                bool nL = ev->mx <= CZ, nR = ev->mx >= g_screen_w - CZ;
                bool nT = ev->my <= CZ, nB = ev->my >= wh - CZ;
                if (nT && nL)                          /* corners -> quarter tiles */
                    snap_to(d, 0, 0, half - 2 * BORDER, qh);
                else if (nT && nR)
                    snap_to(d, half, 0, (ww - half) - 2 * BORDER, qh);
                else if (nB && nL)
                    snap_to(d, 0, mid, half - 2 * BORDER, qh);
                else if (nB && nR)
                    snap_to(d, half, mid, (ww - half) - 2 * BORDER, qh);
                else if (ev->my <= 4)                  /* top edge -> maximize */
                    snap_to(d, 0, 0, ww - 2 * BORDER, ch);
                else if (ev->mx <= 4)                  /* left edge -> left half */
                    snap_to(d, 0, 0, half - 2 * BORDER, ch);
                else if (ev->mx >= g_screen_w - 4)     /* right edge -> right half */
                    snap_to(d, half, 0, (ww - half) - 2 * BORDER, ch);
                return true;
            }
        }
        {
            window_t *w = window_at(ev->mx, ev->my);
            if (w && ev->my >= w->y + TITLEBAR_H) { dispatch_local(w, ev); return true; }
        }
        return false;

    case EV_MOUSE_MOVE:
        if (g_resize) {
            int nw = g_rs_cw + (ev->mx - g_rs_mx);
            int nh = g_rs_ch + (ev->my - g_rs_my);
            int maxw = g_screen_w - g_resize->x - 2 * BORDER;
            int maxh = g_screen_h - g_resize->y - TITLEBAR_H - BORDER;
            if (nw > maxw) nw = maxw;
            if (nh > maxh) nh = maxh;
            if (nw < 160) nw = 160;
            if (nh < 100) nh = 100;
            resize_content(g_resize, nw, nh);
            return true;
        }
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
    g_time += dt;
    for (int i = 0; i < g_count; i++)
        if (g_stack[i]->visible && g_stack[i]->on_update)
            g_stack[i]->on_update(g_stack[i], dt);
}

static void draw_frame(surface_t *scr, window_t *w) {
    int ow = window_outer_w(w), oh = window_outer_h(w);
    const theme_t *th = theme();
    uint32_t tcol = w->focused ? th->title_focus : th->title_blur;

    /* soft drop shadow */
    gfx_fill_rect_blend(scr, w->x + 4, w->y + 4, ow, oh, rgb(0, 0, 0), 70);

    gfx_fill_rect(scr, w->x, w->y, ow, TITLEBAR_H, tcol);          /* titlebar */
    gfx_text(scr, w->x + 8, w->y + (TITLEBAR_H - FONT_H) / 2, w->title, th->title_text);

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

    int xx, yy, ss;                                               /* maximize box */
    max_box(w, &xx, &yy, &ss);
    gfx_fill_rect(scr, xx, yy, ss, ss, rgb(92, 112, 142));
    gfx_rect(scr, xx + 3, yy + 3, ss - 6, ss - 6, rgb(255, 255, 255));

    gfx_rect(scr, w->x, w->y, ow, oh, th->win_border);            /* outline */

    if (!w->maximized) {                                          /* resize grip (corner dots) */
        uint32_t gc = rgb(180, 184, 196);
        int rx = w->x + ow - 3, ry = w->y + oh - 3;
        gfx_put(scr, rx, ry, gc);
        gfx_put(scr, rx, ry - 4, gc); gfx_put(scr, rx - 4, ry, gc);
        gfx_put(scr, rx, ry - 8, gc); gfx_put(scr, rx - 4, ry - 4, gc); gfx_put(scr, rx - 8, ry, gc);
    }
}

void comp_render(surface_t *screen) {
    g_screen_w = screen->width;
    g_screen_h = screen->height;
    for (int i = 0; i < g_count; i++) {
        window_t *w = g_stack[i];
        if (!w->visible || w->workspace != g_ws) continue;
        if (w->on_draw) w->on_draw(w);
        draw_frame(screen, w);
        gfx_blit(screen, &w->content, w->x + BORDER, w->y + TITLEBAR_H);
    }
}
