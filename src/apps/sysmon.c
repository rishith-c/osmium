#include "sysmon.h"
#include "compositor.h"
#include "gfx.h"
#include "mem.h"
#include "clock.h"

#define SM_BG    rgb(18, 20, 28)
#define SM_TITLE rgb(232, 234, 242)
#define SM_LABEL rgb(150, 156, 170)
#define SM_VALUE rgb(210, 214, 224)
#define SM_GRAPH rgb(90, 200, 160)
#define SM_AXIS  rgb(52, 56, 68)

#define SM_W 360
#define SM_H 300

#define HIST_LEN 120
#define FPS_MAX  60.0f

typedef struct {
    double uptime;
    float  fps_hist[HIST_LEN];
    int    hist_pos;
} sysmon_state_t;

/* Append a 2-digit, zero-padded integer to buf at *pos. */
static void put_2d(char *buf, int *pos, int v) {
    if (v < 0) v = 0;
    buf[(*pos)++] = (char)('0' + (v / 10) % 10);
    buf[(*pos)++] = (char)('0' + v % 10);
}

/* Append an unsigned integer (>= 1 digit) to buf at *pos. */
static void put_uint(char *buf, int *pos, int v) {
    if (v < 0) v = 0;
    char tmp[12];
    int n = 0;
    do {
        tmp[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v > 0);
    while (n > 0) buf[(*pos)++] = tmp[--n];
}

static void sysmon_update(window_t *w, double dt) {
    sysmon_state_t *st = (sysmon_state_t *)w->user;
    st->uptime += dt;

    float fps = 0.0f;
    if (dt > 0.0) {
        fps = (float)(1.0 / dt);
        fps = CLAMP(fps, 0.0f, 999.0f);
    }
    st->fps_hist[st->hist_pos] = fps;
    st->hist_pos = (st->hist_pos + 1) % HIST_LEN;
}

static void sysmon_draw(window_t *w) {
    surface_t *s = &w->content;
    sysmon_state_t *st = (sysmon_state_t *)w->user;
    gfx_clear(s, SM_BG);

    int y = 12;

    gfx_text(s, 12, y, OS_NAME " OS " OS_VERSION, SM_TITLE);
    y += FONT_H + 8;

    /* Date / time. */
    clock_time_t t;
    char buf[48];
    int p = 0;
    if (clock_now(&t)) {
        put_uint(buf, &p, t.year);
        buf[p++] = '-';
        put_2d(buf, &p, t.month);
        buf[p++] = '-';
        put_2d(buf, &p, t.day);
        buf[p++] = ' ';
        put_2d(buf, &p, t.hour);
        buf[p++] = ':';
        put_2d(buf, &p, t.min);
        buf[p++] = ':';
        put_2d(buf, &p, t.sec);
        buf[p] = 0;
    } else {
        kstrcpy(buf, "(no clock)");
    }
    gfx_text(s, 12, y, "Time", SM_LABEL);
    gfx_text(s, 120, y, buf, SM_VALUE);
    y += FONT_H + 4;

    /* Uptime MM:SS. */
    int total = (int)st->uptime;
    int mm = total / 60;
    int ss = total % 60;
    p = 0;
    put_2d(buf, &p, mm);
    buf[p++] = ':';
    put_2d(buf, &p, ss);
    buf[p] = 0;
    gfx_text(s, 12, y, "Uptime", SM_LABEL);
    gfx_text(s, 120, y, buf, SM_VALUE);
    y += FONT_H + 4;

    /* Windows open. */
    p = 0;
    put_uint(buf, &p, comp_count());
    buf[p] = 0;
    gfx_text(s, 12, y, "Windows open", SM_LABEL);
    gfx_text(s, 120, y, buf, SM_VALUE);
    y += FONT_H + 4;

    /* Content size. */
    p = 0;
    put_uint(buf, &p, w->content_w);
    buf[p++] = 'x';
    put_uint(buf, &p, w->content_h);
    buf[p] = 0;
    gfx_text(s, 12, y, "Window size", SM_LABEL);
    gfx_text(s, 120, y, buf, SM_VALUE);
    y += FONT_H + 12;

    /* Frame-rate graph across the bottom half. */
    gfx_text(s, 12, y, "frame rate", SM_LABEL);
    y += FONT_H + 4;

    int gx = 12;
    int gy = y;
    int gw = s->width - 24;
    int gh = s->height - gy - 12;
    if (gw < 1) gw = 1;
    if (gh < 1) gh = 1;
    gfx_fill_rect(s, gx, gy, gw, gh, rgb(12, 14, 20));
    gfx_rect(s, gx, gy, gw, gh, SM_AXIS);

    int bars = MIN(HIST_LEN, gw);
    int bw = gw / bars;
    if (bw < 1) bw = 1;
    for (int i = 0; i < bars; i++) {
        /* Walk newest-to-oldest from the ring; draw oldest at left. */
        int idx = (st->hist_pos - bars + i + HIST_LEN) % HIST_LEN;
        float v = st->fps_hist[idx];
        float frac = CLAMP(v / FPS_MAX, 0.0f, 1.0f);
        int bh = (int)(frac * (float)(gh - 2));
        if (bh < 0) bh = 0;
        int bx = gx + 1 + i * bw;
        int by = gy + gh - 1 - bh;
        gfx_fill_rect(s, bx, by, MAX(1, bw - 1), bh, SM_GRAPH);
    }
}

static void sysmon_close(window_t *w) {
    if (w->user) {
        kfree(w->user);
        w->user = NULL;
    }
}

window_t *sysmon_window_create(int x, int y) {
    window_t *w = window_create("System", SM_W, SM_H, x, y);
    if (!w) return NULL;

    sysmon_state_t *st = (sysmon_state_t *)kmalloc(sizeof(sysmon_state_t));
    if (!st) {
        window_destroy(w);
        return NULL;
    }
    kmemset(st, 0, sizeof(sysmon_state_t));

    w->user = st;
    w->on_update = sysmon_update;
    w->on_draw = sysmon_draw;
    w->on_close = sysmon_close;
    return w;
}
