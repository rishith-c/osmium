#include "snake.h"
#include "gfx.h"
#include "mem.h"

#define COLS    30
#define ROWS    20
#define CELL    16
#define BAR_H   24
#define MAXLEN  (COLS * ROWS)
#define STEP_DT 0.12

#define C_BG    rgb(18, 22, 18)
#define C_GRID  rgb(26, 32, 26)
#define C_BAR   rgb(28, 34, 28)
#define C_TEXT  rgb(228, 240, 228)
#define C_BODY  rgb(70, 170, 80)
#define C_HEAD  rgb(120, 230, 130)
#define C_FOOD  rgb(220, 70, 70)

typedef struct {
    int      sx[MAXLEN];
    int      sy[MAXLEN];
    int      len;
    int      dx, dy;
    int      fx, fy;
    int      score;
    bool     over;
    double   acc;
    uint32_t rng;
} snake_state_t;

/* Advanced once per new game so successive games differ without libc. */
static uint32_t g_seed = 0x1234567u;

static uint32_t xorshift(uint32_t *s) {
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

/* Minimal unsigned itoa into buf (buf must hold enough digits + NUL). */
static void uitoa(unsigned int v, char *buf) {
    char tmp[12];
    int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v) { tmp[n++] = (char)('0' + v % 10); v /= 10; }
    int i = 0;
    while (n) buf[i++] = tmp[--n];
    buf[i] = 0;
}

static bool on_snake(snake_state_t *st, int x, int y) {
    for (int i = 0; i < st->len; i++)
        if (st->sx[i] == x && st->sy[i] == y) return true;
    return false;
}

/* Place food on a free cell. Probe forward from a random start. */
static void place_food(snake_state_t *st) {
    int start = (int)(xorshift(&st->rng) % (uint32_t)MAXLEN);
    for (int k = 0; k < MAXLEN; k++) {
        int idx = (start + k) % MAXLEN;
        int x = idx % COLS, y = idx / COLS;
        if (!on_snake(st, x, y)) { st->fx = x; st->fy = y; return; }
    }
}

static void new_game(snake_state_t *st) {
    g_seed += 0x9E3779B9u;            /* advance per game */
    st->rng = g_seed ? g_seed : 1u;

    st->len = 3;
    int cx = COLS / 2, cy = ROWS / 2;
    for (int i = 0; i < st->len; i++) {
        st->sx[i] = cx - i;           /* head at index 0, tail trailing left */
        st->sy[i] = cy;
    }
    st->dx = 1;
    st->dy = 0;
    st->score = 0;
    st->over = false;
    st->acc = 0.0;
    place_food(st);
}

static void step(snake_state_t *st) {
    int nx = st->sx[0] + st->dx;
    int ny = st->sy[0] + st->dy;

    if (nx < 0 || nx >= COLS || ny < 0 || ny >= ROWS) { st->over = true; return; }

    /* Self collision: ignore the current tail, which will move away unless we
     * grow this step. */
    bool grow = (nx == st->fx && ny == st->fy);
    int check = grow ? st->len : st->len - 1;
    for (int i = 0; i < check; i++)
        if (st->sx[i] == nx && st->sy[i] == ny) { st->over = true; return; }

    if (grow) {
        for (int i = st->len; i > 0; i--) {
            st->sx[i] = st->sx[i - 1];
            st->sy[i] = st->sy[i - 1];
        }
        st->sx[0] = nx;
        st->sy[0] = ny;
        st->len++;
        st->score += 10;
        place_food(st);
    } else {
        for (int i = st->len - 1; i > 0; i--) {
            st->sx[i] = st->sx[i - 1];
            st->sy[i] = st->sy[i - 1];
        }
        st->sx[0] = nx;
        st->sy[0] = ny;
    }
}

static void snake_update(window_t *w, double dt) {
    snake_state_t *st = (snake_state_t *)w->user;
    if (st->over) return;
    st->acc += dt;
    while (st->acc >= STEP_DT) {
        st->acc -= STEP_DT;
        step(st);
        if (st->over) break;
    }
}

static void snake_event(window_t *w, const input_event_t *ev) {
    if (ev->type != EV_KEY_DOWN) return;
    snake_state_t *st = (snake_state_t *)w->user;

    if (st->over) {
        new_game(st); /* any key restarts once dead */
        return;
    }

    int ndx = st->dx, ndy = st->dy;
    switch (ev->key) {
        case KEY_LEFT:  ndx = -1; ndy = 0; break;
        case KEY_RIGHT: ndx = 1;  ndy = 0; break;
        case KEY_UP:    ndx = 0;  ndy = -1; break;
        case KEY_DOWN:  ndx = 0;  ndy = 1; break;
        default: return;
    }

    /* Disallow a 180-degree reversal. */
    if (ndx == -st->dx && ndy == -st->dy) return;
    st->dx = ndx;
    st->dy = ndy;
}

static void snake_draw(window_t *w) {
    snake_state_t *st = (snake_state_t *)w->user;
    surface_t *s = &w->content;

    gfx_clear(s, C_BG);

    /* top bar: "Snake   score: N" (+ game over hint) */
    gfx_fill_rect(s, 0, 0, s->width, BAR_H, C_BAR);
    char num[12];
    uitoa((unsigned int)st->score, num);
    char hdr[64];
    const char *pre = "Snake   score: ";
    const char *suf = st->over ? "   Game Over - press a key" : "";
    int h = 0;
    for (int i = 0; pre[i]; i++) hdr[h++] = pre[i];
    for (int i = 0; num[i]; i++) hdr[h++] = num[i];
    for (int i = 0; suf[i]; i++) hdr[h++] = suf[i];
    hdr[h] = 0;
    gfx_text(s, 4, (BAR_H - FONT_H) / 2, hdr, C_TEXT);

    /* faint grid lines over the play area */
    for (int c = 0; c <= COLS; c++)
        gfx_vline(s, c * CELL, BAR_H, ROWS * CELL, C_GRID);
    for (int r = 0; r <= ROWS; r++)
        gfx_hline(s, 0, BAR_H + r * CELL, COLS * CELL, C_GRID);

    /* food */
    gfx_fill_rect(s, st->fx * CELL + 2, BAR_H + st->fy * CELL + 2,
                  CELL - 4, CELL - 4, C_FOOD);

    /* snake: head brighter than body */
    for (int i = st->len - 1; i >= 0; i--) {
        uint32_t col = (i == 0) ? C_HEAD : C_BODY;
        gfx_fill_rect(s, st->sx[i] * CELL + 1, BAR_H + st->sy[i] * CELL + 1,
                      CELL - 2, CELL - 2, col);
    }
}

static void snake_close(window_t *w) { kfree(w->user); }

window_t *snake_window_create(int x, int y) {
    window_t *w = window_create("Snake", COLS * CELL, ROWS * CELL + BAR_H, x, y);
    if (!w) return NULL;
    snake_state_t *st = (snake_state_t *)kmalloc(sizeof(snake_state_t));
    if (!st) { window_destroy(w); return NULL; }
    kmemset(st, 0, sizeof(*st));
    new_game(st);
    w->user = st;
    w->on_update = snake_update;
    w->on_event = snake_event;
    w->on_draw = snake_draw;
    w->on_close = snake_close;
    return w;
}
