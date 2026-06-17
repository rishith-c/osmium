#include "calculator.h"
#include "pylite.h"
#include "gfx.h"
#include "mem.h"

#define DISP_H 46
#define COLS 4
#define ROWS 5

#define C_BG     rgb(36, 38, 48)
#define C_DISP   rgb(18, 20, 26)
#define C_BTN    rgb(64, 68, 84)
#define C_OP     rgb(90, 100, 140)
#define C_EQ     rgb(70, 150, 90)
#define C_TEXT   rgb(238, 240, 248)

static const char *const KEYS[ROWS][COLS] = {
    { "7", "8", "9", "/" },
    { "4", "5", "6", "*" },
    { "1", "2", "3", "-" },
    { "0", ".", "=", "+" },
    { "C", "(", ")", "%" },
};

typedef struct {
    char expr[80];
    int  len;
    char result[40];
    int  just_evaled;
} calc_state_t;

typedef struct { char buf[64]; int len; } capture_t;

static void calc_out(void *ctx, const char *s) {
    capture_t *c = (capture_t *)ctx;
    for (const char *p = s; *p; p++) if (c->len < 63) c->buf[c->len++] = *p;
    c->buf[c->len] = 0;
}

static int contains_error(const char *s) {
    for (const char *p = s; *p; p++)
        if (p[0] == 'r' && p[1] == 'r' && p[2] == 'o' && p[3] == 'r') return 1; /* "Error" */
    return 0;
}

static void evaluate(calc_state_t *st) {
    if (st->len == 0) return;
    char src[96];
    int o = 0;
    const char *pre = "print(";
    for (int i = 0; pre[i]; i++) src[o++] = pre[i];
    for (int i = 0; i < st->len && o < 92; i++) src[o++] = st->expr[i];
    src[o++] = ')'; src[o] = 0;

    capture_t cap; cap.len = 0; cap.buf[0] = 0;
    pylite *p = pylite_new(calc_out, &cap);
    pylite_exec(p, src);
    pylite_free(p);

    while (cap.len > 0 && (cap.buf[cap.len - 1] == '\n' || cap.buf[cap.len - 1] == '\r'))
        cap.buf[--cap.len] = 0;

    if (cap.len == 0 || contains_error(cap.buf)) {
        kstrcpy(st->result, "error");
    } else {
        int i = 0; for (; cap.buf[i] && i < 39; i++) st->result[i] = cap.buf[i]; st->result[i] = 0;
    }
    st->just_evaled = 1;
}

static void press(calc_state_t *st, const char *key) {
    if (key[0] == 'C' && key[1] == 0) { st->len = 0; st->expr[0] = 0; st->result[0] = 0; st->just_evaled = 0; return; }
    if (key[0] == '=' && key[1] == 0) { evaluate(st); return; }

    int is_digit_or_open = (key[0] >= '0' && key[0] <= '9') || key[0] == '(' || key[0] == '.';
    if (st->just_evaled) {
        st->just_evaled = 0;
        if (is_digit_or_open) { st->len = 0; st->expr[0] = 0; }
        else {
            /* continue from the result, e.g. 3 = then + */
            st->len = 0;
            for (int i = 0; st->result[i] && st->len < 79; i++) st->expr[st->len++] = st->result[i];
        }
        st->result[0] = 0;
    }
    for (int i = 0; key[i] && st->len < 79; i++) st->expr[st->len++] = key[i];
    st->expr[st->len] = 0;
}

static void btn_rect(surface_t *s, int r, int c, int *x, int *y, int *w, int *h) {
    int gap = 4;
    int bw = (s->width - gap * (COLS + 1)) / COLS;
    int bh = (s->height - DISP_H - gap * (ROWS + 1)) / ROWS;
    *x = gap + c * (bw + gap);
    *y = DISP_H + gap + r * (bh + gap);
    *w = bw; *h = bh;
}

static void calc_event(window_t *w, const input_event_t *ev) {
    if (ev->type != EV_MOUSE_BUTTON || ev->button != MOUSE_LEFT || !ev->pressed) return;
    calc_state_t *st = (calc_state_t *)w->user;
    surface_t *s = &w->content;
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            int x, y, bw, bh; btn_rect(s, r, c, &x, &y, &bw, &bh);
            if (ev->mx >= x && ev->mx < x + bw && ev->my >= y && ev->my < y + bh) {
                press(st, KEYS[r][c]);
                return;
            }
        }
}

static void calc_draw(window_t *w) {
    calc_state_t *st = (calc_state_t *)w->user;
    surface_t *s = &w->content;
    gfx_clear(s, C_BG);

    /* display: expression on top, result below */
    gfx_fill_rect(s, 4, 4, s->width - 8, DISP_H - 8, C_DISP);
    gfx_text(s, 10, 8, st->expr, rgb(150, 160, 180));
    const char *res = st->result[0] ? st->result : "0";
    gfx_text(s, s->width - (int)kstrlen(res) * FONT_W - 12, 8 + FONT_H, res, C_TEXT);

    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            int x, y, bw, bh; btn_rect(s, r, c, &x, &y, &bw, &bh);
            const char *k = KEYS[r][c];
            uint32_t col = C_BTN;
            if (k[0] == '=') col = C_EQ;
            else if (k[0] == '/' || k[0] == '*' || k[0] == '-' || k[0] == '+' || k[0] == '%') col = C_OP;
            else if (k[0] == 'C') col = rgb(150, 80, 80);
            gfx_fill_rect(s, x, y, bw, bh, col);
            gfx_text(s, x + (bw - FONT_W) / 2, y + (bh - FONT_H) / 2, k, C_TEXT);
        }
}

static void calc_close(window_t *w) { kfree(w->user); }

window_t *calculator_window_create(int x, int y) {
    window_t *w = window_create("Calculator", 220, 300, x, y);
    if (!w) return NULL;
    calc_state_t *st = (calc_state_t *)kmalloc(sizeof(calc_state_t));
    kmemset(st, 0, sizeof(*st));
    w->user = st;
    w->on_event = calc_event;
    w->on_draw = calc_draw;
    w->on_close = calc_close;
    return w;
}
