#include "life.h"
#include "gfx.h"
#include "mem.h"

#define GRID_W   48
#define GRID_H   32
#define CELL     8
#define CELLS    (GRID_W * GRID_H)
#define BAR_H    28
#define STEP_DT  0.1   /* seconds between generations while running */

#define C_BG    rgb(18, 20, 26)
#define C_BAR   rgb(36, 38, 48)
#define C_GRID  rgb(30, 32, 40)
#define C_CELL  rgb(110, 230, 140)
#define C_TEXT  rgb(238, 240, 248)
#define C_BTN   rgb(70, 74, 86)
#define C_BTN_HI rgb(96, 100, 112)
#define C_BTN_LO rgb(48, 50, 60)

typedef struct {
    uint8_t  cur[CELLS];
    uint8_t  next[CELLS];
    bool     running;
    double   timer;
    uint32_t rng;
    int      generation;
} life_state_t;

/* Advanced per window so successive Random fills differ without libc. */
static uint32_t g_seed = 0x1234567u;

static uint32_t xorshift(uint32_t *s) {
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

/* Toolbar button layout: a row of labeled rects starting at x=4. */
typedef struct { int x, w; const char *label; } button_t;

static const button_t g_buttons[4] = {
    {   4, 64, "Run" },    /* label swapped to "Pause" while running */
    {  72, 56, "Step" },
    { 132, 64, "Clear" },
    { 200, 76, "Random" },
};

static void clear_grid(life_state_t *st) {
    kmemset(st->cur, 0, sizeof(st->cur));
    st->generation = 0;
}

static void randomize(life_state_t *st) {
    for (int i = 0; i < CELLS; i++)
        st->cur[i] = (xorshift(&st->rng) & 3u) == 0u; /* ~25% alive */
    st->generation = 0;
}

/* Standard Conway rules into next, then swap. Edges treated as dead. */
static void step(life_state_t *st) {
    for (int r = 0; r < GRID_H; r++) {
        for (int c = 0; c < GRID_W; c++) {
            int n = 0;
            for (int dr = -1; dr <= 1; dr++) {
                for (int dc = -1; dc <= 1; dc++) {
                    if (dr == 0 && dc == 0) continue;
                    int nr = r + dr, nc = c + dc;
                    if (nr < 0 || nr >= GRID_H || nc < 0 || nc >= GRID_W)
                        continue;
                    n += st->cur[nr * GRID_W + nc];
                }
            }
            int idx = r * GRID_W + c;
            uint8_t alive = st->cur[idx];
            st->next[idx] = (alive && (n == 2 || n == 3)) || (!alive && n == 3);
        }
    }
    kmemcpy(st->cur, st->next, sizeof(st->cur));
    st->generation++;
}

static void life_update(window_t *w, double dt) {
    life_state_t *st = (life_state_t *)w->user;
    if (!st->running) return;
    st->timer += dt;
    while (st->timer >= STEP_DT) {
        st->timer -= STEP_DT;
        step(st);
    }
}

static void life_event(window_t *w, const input_event_t *ev) {
    if (ev->type != EV_MOUSE_BUTTON || !ev->pressed) return;
    if (ev->button != MOUSE_LEFT) return;
    life_state_t *st = (life_state_t *)w->user;

    if (ev->my < BAR_H) {
        for (int i = 0; i < 4; i++) {
            const button_t *b = &g_buttons[i];
            if (ev->mx < b->x || ev->mx >= b->x + b->w) continue;
            switch (i) {
                case 0: st->running = !st->running; st->timer = 0; break;
                case 1: st->running = false; step(st);           break;
                case 2: st->running = false; clear_grid(st);     break;
                case 3: st->running = false; randomize(st);      break;
            }
            return;
        }
        return;
    }

    /* Grid click: toggle the cell so the user can draw patterns. */
    int c = ev->mx / CELL;
    int r = (ev->my - BAR_H) / CELL;
    if (c < 0 || c >= GRID_W || r < 0 || r >= GRID_H) return;
    int idx = r * GRID_W + c;
    st->cur[idx] = !st->cur[idx];
}

/* Append an unsigned int to buf at offset *p (buf must have room). */
static void append_uint(char *buf, int *p, unsigned int v) {
    char tmp[12];
    int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v) { tmp[n++] = (char)('0' + v % 10); v /= 10; }
    while (n) buf[(*p)++] = tmp[--n];
}

static void draw_button(surface_t *s, const button_t *b, const char *label,
                        bool active) {
    int y = (BAR_H - FONT_H) / 2 - 3;
    int h = FONT_H + 4;
    gfx_fill_rect(s, b->x, y, b->w, h, active ? C_CELL : C_BTN);
    gfx_hline(s, b->x, y, b->w, C_BTN_HI);
    gfx_vline(s, b->x, y, h, C_BTN_HI);
    gfx_hline(s, b->x, y + h - 1, b->w, C_BTN_LO);
    gfx_vline(s, b->x + b->w - 1, y, h, C_BTN_LO);

    int len = (int)kstrlen(label);
    int tx = b->x + (b->w - len * FONT_W) / 2;
    int ty = (BAR_H - FONT_H) / 2;
    gfx_text(s, tx, ty, label, active ? rgb(18, 24, 18) : C_TEXT);
}

static void life_draw(window_t *w) {
    life_state_t *st = (life_state_t *)w->user;
    surface_t *s = &w->content;

    gfx_clear(s, C_BG);

    /* Grid background + faint gridlines. */
    gfx_fill_rect(s, 0, BAR_H, GRID_W * CELL, GRID_H * CELL, C_BG);
    for (int c = 0; c <= GRID_W; c++)
        gfx_vline(s, c * CELL, BAR_H, GRID_H * CELL, C_GRID);
    for (int r = 0; r <= GRID_H; r++)
        gfx_hline(s, 0, BAR_H + r * CELL, GRID_W * CELL, C_GRID);

    /* Alive cells. */
    for (int r = 0; r < GRID_H; r++)
        for (int c = 0; c < GRID_W; c++)
            if (st->cur[r * GRID_W + c])
                gfx_fill_rect(s, c * CELL + 1, BAR_H + r * CELL + 1,
                              CELL - 1, CELL - 1, C_CELL);

    /* Toolbar on top. */
    gfx_fill_rect(s, 0, 0, s->width, BAR_H, C_BAR);
    draw_button(s, &g_buttons[0], st->running ? "Pause" : "Run", st->running);
    draw_button(s, &g_buttons[1], g_buttons[1].label, false);
    draw_button(s, &g_buttons[2], g_buttons[2].label, false);
    draw_button(s, &g_buttons[3], g_buttons[3].label, false);

    char gen[20];
    int p = 0;
    const char *pre = "gen: ";
    for (int i = 0; pre[i]; i++) gen[p++] = pre[i];
    append_uint(gen, &p, (unsigned int)st->generation);
    gen[p] = 0;
    int gx = s->width - (int)kstrlen(gen) * FONT_W - 6;
    gfx_text(s, gx, (BAR_H - FONT_H) / 2, gen, C_TEXT);
}

static void life_close(window_t *w) { kfree(w->user); }

window_t *life_window_create(int x, int y) {
    window_t *w = window_create("Life", GRID_W * CELL, GRID_H * CELL + BAR_H,
                                x, y);
    if (!w) return NULL;
    life_state_t *st = (life_state_t *)kmalloc(sizeof(life_state_t));
    if (!st) { window_destroy(w); return NULL; }
    kmemset(st, 0, sizeof(*st));
    st->rng = g_seed ? g_seed : 1u;
    g_seed += 0x9E3779B9u;
    st->running = false;
    st->timer = 0;
    st->generation = 0;
    randomize(st);
    w->user = st;
    w->on_event = life_event;
    w->on_update = life_update;
    w->on_draw = life_draw;
    w->on_close = life_close;
    return w;
}
