#include "stopwatch.h"
#include "gfx.h"
#include "mem.h"

#define SW_W 300
#define SW_H 240

#define SW_BG     rgb(28, 30, 40)
#define SW_DISP   rgb(16, 18, 24)
#define SW_TIME   rgb(238, 240, 248)
#define SW_LABEL  rgb(150, 156, 170)
#define SW_LAP    rgb(206, 212, 224)
#define SW_BTN    rgb(64, 68, 84)
#define SW_START  rgb(70, 150, 90)
#define SW_STOP   rgb(170, 90, 80)
#define SW_RESET  rgb(96, 100, 120)
#define SW_LAPBTN rgb(80, 110, 150)
#define SW_TEXT   rgb(238, 240, 248)

#define MAX_LAPS  8
#define DISP_H    72
#define BTN_Y     88
#define BTN_H     34
#define BTN_GAP   8

typedef struct {
    double elapsed;
    bool   running;
    double laps[MAX_LAPS];
    int    nlaps;
} stopwatch_state_t;

/* Append a 2-digit, zero-padded integer. */
static void put_2d(char *buf, int *pos, int v) {
    if (v < 0) v = 0;
    buf[(*pos)++] = (char)('0' + (v / 10) % 10);
    buf[(*pos)++] = (char)('0' + v % 10);
}

/* Format a time in seconds as MM:SS.t (tenths) into buf. */
static void fmt_time(char *buf, double secs) {
    if (secs < 0.0) secs = 0.0;
    int total_tenths = (int)(secs * 10.0 + 0.0001);
    int tenths = total_tenths % 10;
    int total_secs = total_tenths / 10;
    int mm = total_secs / 60;
    int ss = total_secs % 60;
    if (mm > 99) mm = 99;
    int p = 0;
    put_2d(buf, &p, mm);
    buf[p++] = ':';
    put_2d(buf, &p, ss);
    buf[p++] = '.';
    buf[p++] = (char)('0' + tenths);
    buf[p] = 0;
}

/* The three button rectangles, laid out in a row. */
static void btn_rect(surface_t *s, int i, int *x, int *y, int *w, int *h) {
    int bw = (s->width - BTN_GAP * 4) / 3;
    *x = BTN_GAP + i * (bw + BTN_GAP);
    *y = BTN_Y;
    *w = bw;
    *h = BTN_H;
}

static void sw_update(window_t *w, double dt) {
    stopwatch_state_t *st = (stopwatch_state_t *)w->user;
    if (st->running) st->elapsed += dt;
}

static void sw_event(window_t *w, const input_event_t *ev) {
    if (ev->type != EV_MOUSE_BUTTON || ev->button != MOUSE_LEFT || !ev->pressed)
        return;
    stopwatch_state_t *st = (stopwatch_state_t *)w->user;
    surface_t *s = &w->content;
    for (int i = 0; i < 3; i++) {
        int x, y, bw, bh;
        btn_rect(s, i, &x, &y, &bw, &bh);
        if (ev->mx >= x && ev->mx < x + bw && ev->my >= y && ev->my < y + bh) {
            if (i == 0) {
                st->running = !st->running;
            } else if (i == 1) {
                st->elapsed = 0.0;
                st->running = false;
                st->nlaps = 0;
            } else {
                if (st->running && st->nlaps < MAX_LAPS)
                    st->laps[st->nlaps++] = st->elapsed;
            }
            return;
        }
    }
}

static void sw_draw(window_t *w) {
    stopwatch_state_t *st = (stopwatch_state_t *)w->user;
    surface_t *s = &w->content;
    gfx_clear(s, SW_BG);

    char buf[16];
    fmt_time(buf, st->elapsed);

    /* Big-ish centered time display panel. */
    gfx_fill_rect(s, BTN_GAP, BTN_GAP, s->width - BTN_GAP * 2, DISP_H, SW_DISP);
    int tw = (int)kstrlen(buf) * FONT_W;
    int tx = (s->width - tw) / 2;
    int ty = BTN_GAP + (DISP_H - FONT_H) / 2;
    gfx_text(s, tx, ty, buf, SW_TIME);

    /* Buttons. */
    const char *labels[3];
    labels[0] = st->running ? "Stop" : "Start";
    labels[1] = "Reset";
    labels[2] = "Lap";
    uint32_t cols[3];
    cols[0] = st->running ? SW_STOP : SW_START;
    cols[1] = SW_RESET;
    cols[2] = st->running ? SW_LAPBTN : SW_BTN;
    for (int i = 0; i < 3; i++) {
        int x, y, bw, bh;
        btn_rect(s, i, &x, &y, &bw, &bh);
        gfx_fill_rect(s, x, y, bw, bh, cols[i]);
        int lw = (int)kstrlen(labels[i]) * FONT_W;
        gfx_text(s, x + (bw - lw) / 2, y + (bh - FONT_H) / 2, labels[i], SW_TEXT);
    }

    /* Lap list. */
    int ly = BTN_Y + BTN_H + 12;
    gfx_text(s, BTN_GAP, ly, "Laps", SW_LABEL);
    ly += FONT_H + 4;
    for (int i = 0; i < st->nlaps; i++) {
        char line[24];
        int p = 0;
        const char *pre = "Lap ";
        for (int k = 0; pre[k]; k++) line[p++] = pre[k];
        line[p++] = (char)('0' + (i + 1));
        line[p++] = ':';
        line[p++] = ' ';
        char t[16];
        fmt_time(t, st->laps[i]);
        for (int k = 0; t[k]; k++) line[p++] = t[k];
        line[p] = 0;
        gfx_text(s, BTN_GAP + 8, ly, line, SW_LAP);
        ly += FONT_H + 2;
    }
}

static void sw_close(window_t *w) {
    if (w->user) {
        kfree(w->user);
        w->user = NULL;
    }
}

window_t *stopwatch_window_create(int x, int y) {
    window_t *w = window_create("Stopwatch", SW_W, SW_H, x, y);
    if (!w) return NULL;

    stopwatch_state_t *st =
        (stopwatch_state_t *)kmalloc(sizeof(stopwatch_state_t));
    if (!st) {
        window_destroy(w);
        return NULL;
    }
    kmemset(st, 0, sizeof(stopwatch_state_t));

    w->user = st;
    w->on_update = sw_update;
    w->on_event = sw_event;
    w->on_draw = sw_draw;
    w->on_close = sw_close;
    return w;
}
