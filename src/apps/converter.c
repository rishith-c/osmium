#include "converter.h"
#include "gfx.h"
#include "mem.h"

#define CV_BG    rgb(34, 38, 46)
#define CV_TAB   rgb(58, 64, 80)
#define CV_TABA  rgb(90, 130, 200)
#define CV_BTN   rgb(64, 70, 88)
#define CV_DISP  rgb(20, 22, 28)
#define CV_TEXT  rgb(236, 240, 248)
#define CV_DIM   rgb(150, 160, 178)
#define CV_BD    rgb(110, 116, 130)

#define CAT_LENGTH 0
#define CAT_TEMP   1
#define CAT_WEIGHT 2

#define TAB_Y   8
#define TAB_H   30
#define VAL_Y   50
#define VAL_H   34
#define LIST_Y  100
#define ROW_H   28

typedef struct {
    int    category;
    double value;
} conv_state_t;

static const char *const TABS[3] = { "Length", "Temp", "Weight" };

static double default_for(int cat) {
    if (cat == CAT_TEMP) return 20.0;
    return 1.0; /* Length (m) and Weight (kg) */
}

/* Format a double into `out` with sign, integer part and 2 fractional digits. */
static void fmt(double v, char *out) {
    int o = 0;
    if (v < 0) { out[o++] = '-'; v = -v; }
    /* round to 2 decimals */
    long scaled = (long)(v * 100.0 + 0.5);
    long ip = scaled / 100;
    int  fp = (int)(scaled % 100);

    /* integer part */
    char tmp[24];
    int n = 0;
    if (ip == 0) tmp[n++] = '0';
    while (ip > 0) { tmp[n++] = (char)('0' + ip % 10); ip /= 10; }
    while (n > 0) out[o++] = tmp[--n];

    /* fractional part, always 2 digits */
    out[o++] = '.';
    out[o++] = (char)('0' + fp / 10);
    out[o++] = (char)('0' + fp % 10);
    out[o] = 0;
}

/* Build "prefix" + formatted(v) into out. */
static void label(const char *prefix, double v, char *out) {
    int o = 0;
    for (int i = 0; prefix[i]; i++) out[o++] = prefix[i];
    fmt(v, out + o);
}

static bool hit(const input_event_t *e, int x, int y, int w, int h) {
    return e->mx >= x && e->mx < x + w && e->my >= y && e->my < y + h;
}

static void tab_rect(surface_t *s, int i, int *x, int *y, int *w, int *h) {
    int gap = 6;
    int tw = (s->width - gap * 4) / 3;
    *x = gap + i * (tw + gap);
    *y = TAB_Y;
    *w = tw;
    *h = TAB_H;
}

/* Four value-adjust buttons: [/10] [-] [+] [x10]. */
static void adj_rect(surface_t *s, int i, int *x, int *y, int *w, int *h) {
    int gap = 6;
    int bw = 40;
    *x = s->width - (4 - i) * (bw + gap);
    *y = VAL_Y;
    *w = bw;
    *h = VAL_H;
}

static void conv_event(window_t *w, const input_event_t *ev) {
    if (ev->type != EV_MOUSE_BUTTON || ev->button != MOUSE_LEFT || !ev->pressed)
        return;
    conv_state_t *st = (conv_state_t *)w->user;
    surface_t *s = &w->content;

    for (int i = 0; i < 3; i++) {
        int x, y, bw, bh; tab_rect(s, i, &x, &y, &bw, &bh);
        if (hit(ev, x, y, bw, bh)) {
            st->category = i;
            st->value = default_for(i);
            return;
        }
    }
    for (int i = 0; i < 4; i++) {
        int x, y, bw, bh; adj_rect(s, i, &x, &y, &bw, &bh);
        if (hit(ev, x, y, bw, bh)) {
            if (i == 0) st->value /= 10.0;
            else if (i == 1) st->value -= 1.0;
            else if (i == 2) st->value += 1.0;
            else st->value *= 10.0;
            return;
        }
    }
}

static void draw_button(surface_t *s, int x, int y, int w, int h,
                        const char *lbl, uint32_t bg) {
    gfx_fill_rect(s, x, y, w, h, bg);
    gfx_rect(s, x, y, w, h, CV_BD);
    int tw = (int)kstrlen(lbl) * FONT_W;
    gfx_text(s, x + (w - tw) / 2, y + (h - FONT_H) / 2, lbl, CV_TEXT);
}

static void draw_row(surface_t *s, int row, const char *prefix, double v) {
    char buf[40];
    label(prefix, v, buf);
    gfx_text(s, 16, LIST_Y + row * ROW_H, buf, CV_TEXT);
}

static void conv_draw(window_t *w) {
    conv_state_t *st = (conv_state_t *)w->user;
    surface_t *s = &w->content;
    gfx_clear(s, CV_BG);

    /* tabs */
    for (int i = 0; i < 3; i++) {
        int x, y, bw, bh; tab_rect(s, i, &x, &y, &bw, &bh);
        draw_button(s, x, y, bw, bh, TABS[i],
                    i == st->category ? CV_TABA : CV_TAB);
    }

    /* base value display + adjust buttons */
    gfx_fill_rect(s, 16, VAL_Y, 110, VAL_H, CV_DISP);
    gfx_rect(s, 16, VAL_Y, 110, VAL_H, CV_BD);
    char vbuf[40];
    fmt(st->value, vbuf);
    gfx_text(s, 24, VAL_Y + (VAL_H - FONT_H) / 2, vbuf, CV_TEXT);

    const char *adj_lbl[4] = { "/10", "-", "+", "x10" };
    for (int i = 0; i < 4; i++) {
        int x, y, bw, bh; adj_rect(s, i, &x, &y, &bw, &bh);
        draw_button(s, x, y, bw, bh, adj_lbl[i], CV_BTN);
    }

    /* unit label for the base value */
    const char *unit = st->category == CAT_LENGTH ? "meters"
                     : st->category == CAT_TEMP   ? "Celsius"
                                                  : "kilograms";
    gfx_text(s, 16, LIST_Y - 22, unit, CV_DIM);

    /* conversions */
    if (st->category == CAT_LENGTH) {
        double m = st->value;
        draw_row(s, 0, "feet:   ", m * 3.28084);
        draw_row(s, 1, "inches: ", m * 39.3701);
        draw_row(s, 2, "km:     ", m / 1000.0);
        draw_row(s, 3, "miles:  ", m / 1609.344);
    } else if (st->category == CAT_TEMP) {
        double c = st->value;
        draw_row(s, 0, "F: ", c * 9.0 / 5.0 + 32.0);
        draw_row(s, 1, "K: ", c + 273.15);
    } else {
        double kg = st->value;
        draw_row(s, 0, "pounds: ", kg * 2.20462);
        draw_row(s, 1, "ounces: ", kg * 35.274);
        draw_row(s, 2, "grams:  ", kg * 1000.0);
    }
}

static void conv_close(window_t *w) { kfree(w->user); }

window_t *converter_window_create(int x, int y) {
    window_t *w = window_create("Converter", 320, 300, x, y);
    if (!w) return NULL;
    conv_state_t *st = (conv_state_t *)kmalloc(sizeof(conv_state_t));
    kmemset(st, 0, sizeof(*st));
    st->category = CAT_LENGTH;
    st->value = default_for(CAT_LENGTH);
    w->user = st;
    w->on_event = conv_event;
    w->on_draw = conv_draw;
    w->on_close = conv_close;
    return w;
}
