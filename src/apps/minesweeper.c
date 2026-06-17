#include "minesweeper.h"
#include "gfx.h"
#include "mem.h"

#define GRID    9
#define CELLS   (GRID * GRID)
#define MINES   10
#define CELL    26
#define BAR_H   28

#define ST_PLAYING 0
#define ST_WON     1
#define ST_LOST    2

#define C_BG     rgb(50, 52, 60)
#define C_BAR    rgb(36, 38, 48)
#define C_COVER  rgb(150, 154, 164)
#define C_HI     rgb(200, 204, 214)
#define C_LO     rgb(92, 96, 106)
#define C_OPEN   rgb(74, 76, 86)
#define C_GRID   rgb(40, 42, 50)
#define C_TEXT   rgb(238, 240, 248)
#define C_MINE   rgb(232, 96, 96)
#define C_FLAG   rgb(230, 200, 80)

typedef struct {
    uint8_t mine[CELLS];
    uint8_t revealed[CELLS];
    uint8_t flagged[CELLS];
    int8_t  adj[CELLS];
    int     state;
    int     mines_left;
    uint32_t rng;
} mine_state_t;

/* A static counter that advances each new game so the layout varies. */
static uint32_t g_seed = 0x1234567u;

static uint32_t xorshift(uint32_t *s) {
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

static void compute_adjacency(mine_state_t *st) {
    for (int i = 0; i < CELLS; i++) {
        if (st->mine[i]) { st->adj[i] = 0; continue; }
        int r = i / GRID, c = i % GRID, n = 0;
        for (int dr = -1; dr <= 1; dr++)
            for (int dc = -1; dc <= 1; dc++) {
                if (dr == 0 && dc == 0) continue;
                int nr = r + dr, nc = c + dc;
                if (nr < 0 || nr >= GRID || nc < 0 || nc >= GRID) continue;
                if (st->mine[nr * GRID + nc]) n++;
            }
        st->adj[i] = (int8_t)n;
    }
}

static void new_game(mine_state_t *st) {
    kmemset(st->mine, 0, sizeof(st->mine));
    kmemset(st->revealed, 0, sizeof(st->revealed));
    kmemset(st->flagged, 0, sizeof(st->flagged));
    st->state = ST_PLAYING;
    st->mines_left = MINES;

    g_seed += 0x9E3779B9u;            /* advance per game */
    st->rng = g_seed ? g_seed : 1u;

    int placed = 0;
    while (placed < MINES) {
        int idx = (int)(xorshift(&st->rng) % CELLS);
        if (!st->mine[idx]) { st->mine[idx] = 1; placed++; }
    }
    compute_adjacency(st);
}

/* Flood-fill reveal: open the cell and, if it has no adjacent mines,
 * recurse into its neighbours. */
static void reveal(mine_state_t *st, int idx) {
    if (st->revealed[idx] || st->flagged[idx]) return;
    st->revealed[idx] = 1;
    if (st->adj[idx] != 0) return;
    int r = idx / GRID, c = idx % GRID;
    for (int dr = -1; dr <= 1; dr++)
        for (int dc = -1; dc <= 1; dc++) {
            if (dr == 0 && dc == 0) continue;
            int nr = r + dr, nc = c + dc;
            if (nr < 0 || nr >= GRID || nc < 0 || nc >= GRID) continue;
            reveal(st, nr * GRID + nc);
        }
}

static void check_win(mine_state_t *st) {
    int covered = 0;
    for (int i = 0; i < CELLS; i++)
        if (!st->revealed[i]) covered++;
    if (covered == MINES) st->state = ST_WON;
}

static void mine_event(window_t *w, const input_event_t *ev) {
    if (ev->type != EV_MOUSE_BUTTON || !ev->pressed) return;
    mine_state_t *st = (mine_state_t *)w->user;

    /* Click on the status bar, or any click after game over, starts fresh. */
    if (ev->my < BAR_H || st->state != ST_PLAYING) {
        new_game(st);
        return;
    }

    int c = ev->mx / CELL;
    int r = (ev->my - BAR_H) / CELL;
    if (c < 0 || c >= GRID || r < 0 || r >= GRID) return;
    int idx = r * GRID + c;

    if (ev->button == MOUSE_RIGHT) {
        if (st->revealed[idx]) return;
        if (st->flagged[idx]) { st->flagged[idx] = 0; st->mines_left++; }
        else if (st->mines_left > 0) { st->flagged[idx] = 1; st->mines_left--; }
        return;
    }

    if (ev->button != MOUSE_LEFT) return;
    if (st->flagged[idx] || st->revealed[idx]) return;

    if (st->mine[idx]) {
        st->state = ST_LOST;
        for (int i = 0; i < CELLS; i++)
            if (st->mine[i]) st->revealed[i] = 1;
        return;
    }
    reveal(st, idx);
    check_win(st);
}

/* Render a non-negative integer right-aligned ending at (x,y). No libc. */
static void draw_uint(surface_t *s, int x, int y, int v, uint32_t col) {
    char buf[12];
    int n = 0;
    if (v < 0) v = 0;
    if (v == 0) buf[n++] = '0';
    while (v > 0 && n < 11) { buf[n++] = (char)('0' + v % 10); v /= 10; }
    int px = x - n * FONT_W;
    for (int i = n - 1; i >= 0; i--) {
        char c[2] = { buf[i], 0 };
        gfx_text(s, px, y, c, col);
        px += FONT_W;
    }
}

static uint32_t number_color(int n) {
    switch (n) {
        case 1:  return rgb(90, 140, 240);
        case 2:  return rgb(80, 180, 90);
        case 3:  return rgb(230, 90, 90);
        case 4:  return rgb(150, 90, 200);
        case 5:  return rgb(200, 120, 60);
        case 6:  return rgb(70, 190, 200);
        case 7:  return rgb(210, 210, 210);
        default: return rgb(180, 120, 120); /* 8 */
    }
}

static void draw_cell(surface_t *s, mine_state_t *st, int idx) {
    int r = idx / GRID, c = idx % GRID;
    int x = c * CELL, y = BAR_H + r * CELL;
    int cx = x + (CELL - FONT_W) / 2;
    int cy = y + (CELL - FONT_H) / 2;

    if (!st->revealed[idx]) {
        gfx_fill_rect(s, x, y, CELL, CELL, C_COVER);
        gfx_hline(s, x, y, CELL, C_HI);
        gfx_vline(s, x, y, CELL, C_HI);
        gfx_hline(s, x, y + CELL - 1, CELL, C_LO);
        gfx_vline(s, x + CELL - 1, y, CELL, C_LO);
        if (st->flagged[idx]) gfx_text(s, cx, cy, "F", C_FLAG);
        return;
    }

    gfx_fill_rect(s, x, y, CELL, CELL, C_OPEN);
    gfx_rect(s, x, y, CELL, CELL, C_GRID);
    if (st->mine[idx]) {
        gfx_text(s, cx, cy, "*", C_MINE);
    } else if (st->adj[idx] > 0) {
        char c2[2] = { (char)('0' + st->adj[idx]), 0 };
        gfx_text(s, cx, cy, c2, number_color(st->adj[idx]));
    }
}

static void mine_draw(window_t *w) {
    mine_state_t *st = (mine_state_t *)w->user;
    surface_t *s = &w->content;

    gfx_clear(s, C_BG);

    /* status bar */
    gfx_fill_rect(s, 0, 0, s->width, BAR_H, C_BAR);
    const char *msg = "Playing";
    if (st->state == ST_WON)  msg = "You win!";
    if (st->state == ST_LOST) msg = "Boom! click to retry";
    gfx_text(s, 8, (BAR_H - FONT_H) / 2, msg, C_TEXT);
    draw_uint(s, s->width - 8, (BAR_H - FONT_H) / 2, st->mines_left, C_FLAG);

    for (int i = 0; i < CELLS; i++)
        draw_cell(s, st, i);
}

static void mine_close(window_t *w) { kfree(w->user); }

window_t *minesweeper_window_create(int x, int y) {
    window_t *w = window_create("Mines", GRID * CELL, GRID * CELL + BAR_H, x, y);
    if (!w) return NULL;
    mine_state_t *st = (mine_state_t *)kmalloc(sizeof(mine_state_t));
    if (!st) { window_destroy(w); return NULL; }
    new_game(st);
    w->user = st;
    w->on_event = mine_event;
    w->on_draw = mine_draw;
    w->on_close = mine_close;
    return w;
}
