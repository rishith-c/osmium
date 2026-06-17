#include "memory.h"
#include "gfx.h"
#include "mem.h"

#define COLS    4
#define ROWS    4
#define CARDS   (COLS * ROWS)
#define PAIRS   (CARDS / 2)
#define CELL    84
#define PAD     6
#define BAR_H   28

#define FLIP_SECS 0.7

#define C_BG     rgb(40, 42, 52)
#define C_BAR    rgb(28, 30, 40)
#define C_TEXT   rgb(236, 238, 246)
#define C_BACK   rgb(70, 96, 150)
#define C_BACK_HI rgb(110, 140, 200)
#define C_FACE   rgb(54, 56, 68)
#define C_MARK   rgb(120, 200, 130)

typedef struct {
    int      value[CARDS];   /* symbol/color id 0..PAIRS-1, each twice */
    bool     matched[CARDS];
    int      first;          /* index of first flipped card, or -1 */
    int      second;         /* index of second flipped card, or -1 */
    int      moves;
    int      pairs_found;
    double   flip_timer;     /* > 0 while showing a non-matching pair */
    uint32_t rng;
} memory_state_t;

/* A static counter that advances each new game so the layout varies. */
static uint32_t g_seed = 0x2468ACEu;

static uint32_t xorshift(uint32_t *s) {
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

/* The eight distinct colours, one per value id. */
static uint32_t value_color(int id) {
    switch (id) {
        case 0:  return rgb(230, 90, 90);
        case 1:  return rgb(90, 160, 240);
        case 2:  return rgb(90, 200, 120);
        case 3:  return rgb(230, 190, 80);
        case 4:  return rgb(180, 110, 220);
        case 5:  return rgb(80, 200, 200);
        case 6:  return rgb(240, 140, 70);
        default: return rgb(210, 210, 220); /* 7 */
    }
}

/* A short label per value id, drawn on the face. */
static const char *value_label(int id) {
    switch (id) {
        case 0:  return "A";
        case 1:  return "B";
        case 2:  return "C";
        case 3:  return "D";
        case 4:  return "E";
        case 5:  return "F";
        case 6:  return "G";
        default: return "H"; /* 7 */
    }
}

static void new_game(memory_state_t *st) {
    g_seed += 0x9E3779B9u;             /* advance per game */
    st->rng = g_seed ? g_seed : 1u;

    /* Assign the eight pairs, then Fisher-Yates shuffle. */
    for (int i = 0; i < CARDS; i++)
        st->value[i] = i / 2;
    for (int i = CARDS - 1; i > 0; i--) {
        int j = (int)(xorshift(&st->rng) % (uint32_t)(i + 1));
        int tmp = st->value[i];
        st->value[i] = st->value[j];
        st->value[j] = tmp;
    }

    kmemset(st->matched, 0, sizeof(st->matched));
    st->first = -1;
    st->second = -1;
    st->moves = 0;
    st->pairs_found = 0;
    st->flip_timer = 0.0;
}

static void memory_event(window_t *w, const input_event_t *ev) {
    memory_state_t *st = (memory_state_t *)w->user;
    if (ev->type != EV_MOUSE_BUTTON || !ev->pressed) return;
    if (ev->button != MOUSE_LEFT) return;

    /* After a win, any click starts a fresh game. */
    if (st->pairs_found == PAIRS) {
        new_game(st);
        return;
    }

    /* Ignore clicks while a non-matching pair is shown (waiting to flip back). */
    if (st->flip_timer > 0.0) return;

    if (ev->my < BAR_H) return;
    int c = ev->mx / CELL;
    int r = (ev->my - BAR_H) / CELL;
    if (c < 0 || c >= COLS || r < 0 || r >= ROWS) return;
    int idx = r * COLS + c;

    /* Only face-down, unmatched cards respond, and not the already-first one. */
    if (st->matched[idx] || idx == st->first) return;

    if (st->first < 0) {
        st->first = idx;
        return;
    }

    st->second = idx;
    st->moves++;
    if (st->value[st->first] == st->value[st->second]) {
        st->matched[st->first] = true;
        st->matched[st->second] = true;
        st->pairs_found++;
        st->first = -1;
        st->second = -1;
    } else {
        st->flip_timer = FLIP_SECS;  /* show both, then flip back in update */
    }
}

static void memory_update(window_t *w, double dt) {
    memory_state_t *st = (memory_state_t *)w->user;
    if (st->flip_timer > 0.0) {
        st->flip_timer -= dt;
        if (st->flip_timer <= 0.0) {
            st->flip_timer = 0.0;
            st->first = -1;
            st->second = -1;
        }
    }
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

static void put_str(char *buf, int *pos, const char *s) {
    while (*s) buf[(*pos)++] = *s++;
}

static void draw_card(surface_t *s, memory_state_t *st, int idx) {
    int r = idx / COLS, c = idx % COLS;
    int x = c * CELL + PAD;
    int y = BAR_H + r * CELL + PAD;
    int sz = CELL - 2 * PAD;
    int cx = x + (sz - FONT_W) / 2;
    int cy = y + (sz - FONT_H) / 2;

    bool face_up = st->matched[idx] || idx == st->first || idx == st->second;

    if (!face_up) {
        /* Face-down: a rounded-ish blue tile with a "?". */
        gfx_fill_rect(s, x, y, sz, sz, C_BACK);
        gfx_fill_rect(s, x + 1, y + 1, sz - 2, 2, C_BACK_HI);
        gfx_fill_rect(s, x + 1, y + 1, 2, sz - 2, C_BACK_HI);
        gfx_put(s, x, y, C_BG);
        gfx_put(s, x + sz - 1, y, C_BG);
        gfx_put(s, x, y + sz - 1, C_BG);
        gfx_put(s, x + sz - 1, y + sz - 1, C_BG);
        gfx_text(s, cx, cy, "?", C_TEXT);
        return;
    }

    /* Face-up / matched: coloured tile with the value's label. */
    uint32_t col = value_color(st->value[idx]);
    gfx_fill_rect(s, x, y, sz, sz, C_FACE);
    gfx_fill_rect(s, x + 4, y + 4, sz - 8, sz - 8, col);
    gfx_rect(s, x, y, sz, sz, col);
    gfx_text(s, cx, cy, value_label(st->value[idx]), rgb(30, 32, 40));

    if (st->matched[idx]) {
        /* Mark matched cards with a small corner tick. */
        gfx_fill_rect(s, x + 4, y + 4, 6, 6, C_MARK);
    }
}

static void memory_draw(window_t *w) {
    memory_state_t *st = (memory_state_t *)w->user;
    surface_t *s = &w->content;

    gfx_clear(s, C_BG);

    /* Status bar. */
    gfx_fill_rect(s, 0, 0, s->width, BAR_H, C_BAR);
    char buf[48];
    int p = 0;
    if (st->pairs_found == PAIRS) {
        put_str(buf, &p, "You win in ");
        put_uint(buf, &p, st->moves);
        put_str(buf, &p, " moves!");
    } else {
        put_str(buf, &p, "moves: ");
        put_uint(buf, &p, st->moves);
        put_str(buf, &p, "  pairs: ");
        put_uint(buf, &p, st->pairs_found);
        put_str(buf, &p, "/");
        put_uint(buf, &p, PAIRS);
    }
    buf[p] = 0;
    gfx_text(s, 8, (BAR_H - FONT_H) / 2, buf, C_TEXT);

    for (int i = 0; i < CARDS; i++)
        draw_card(s, st, i);
}

static void memory_close(window_t *w) {
    if (w->user) {
        kfree(w->user);
        w->user = NULL;
    }
}

window_t *memory_window_create(int x, int y) {
    window_t *w = window_create("Memory", COLS * CELL, ROWS * CELL + BAR_H, x, y);
    if (!w) return NULL;

    memory_state_t *st = (memory_state_t *)kmalloc(sizeof(memory_state_t));
    if (!st) {
        window_destroy(w);
        return NULL;
    }
    new_game(st);

    w->user = st;
    w->on_event = memory_event;
    w->on_update = memory_update;
    w->on_draw = memory_draw;
    w->on_close = memory_close;
    return w;
}
