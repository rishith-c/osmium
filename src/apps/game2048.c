#include "game2048.h"
#include "gfx.h"
#include "mem.h"

#define TILE   78
#define GAP    6
#define BAR_H  22
#define MARGIN 2

#define C_BG    rgb(38, 36, 32)
#define C_BAR   rgb(28, 26, 22)
#define C_SLOT  rgb(58, 54, 48)
#define C_TEXT  rgb(238, 240, 248)
#define C_DARK  rgb(60, 56, 50)
#define C_OVER  rgb(20, 18, 16)

typedef struct {
    int      board[16];
    int      score;
    bool     won;
    bool     over;
    uint32_t rng;
} game_state_t;

/* Advanced once per new game so successive games differ without libc. */
static uint32_t g_seed_counter = 0x1234567u;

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

static void spawn_tile(game_state_t *st) {
    int empty[16];
    int count = 0;
    for (int i = 0; i < 16; i++)
        if (st->board[i] == 0) empty[count++] = i;
    if (count == 0) return;
    int slot = (int)(xorshift(&st->rng) % (uint32_t)count);
    int val = (xorshift(&st->rng) % 10u == 0u) ? 4 : 2;
    st->board[empty[slot]] = val;
}

static void new_game(game_state_t *st) {
    kmemset(st->board, 0, sizeof(st->board));
    st->score = 0;
    st->won = false;
    st->over = false;
    st->rng = g_seed_counter;
    if (st->rng == 0) st->rng = 1;
    g_seed_counter += 0x9E3779B9u;
    spawn_tile(st);
    spawn_tile(st);
}

/* Slide+merge a line of 4 cells toward index 0. Returns 1 if it changed. */
static int slide_line(int *cells, int *score) {
    int tmp[4];
    int n = 0;
    for (int i = 0; i < 4; i++)
        if (cells[i] != 0) tmp[n++] = cells[i];
    int out[4] = { 0, 0, 0, 0 };
    int o = 0;
    for (int i = 0; i < n; i++) {
        if (i + 1 < n && tmp[i] == tmp[i + 1]) {
            int merged = tmp[i] * 2;
            out[o++] = merged;
            *score += merged;
            i++; /* consume the pair */
        } else {
            out[o++] = tmp[i];
        }
    }
    int changed = 0;
    for (int i = 0; i < 4; i++) {
        if (cells[i] != out[i]) changed = 1;
        cells[i] = out[i];
    }
    return changed;
}

/*
 * Gather a row/column into a 4-cell buffer, slide, scatter back.
 * dir: 0=left, 1=right, 2=up, 3=down. Returns 1 if board changed.
 */
static int move_board(game_state_t *st, int dir) {
    int changed = 0;
    for (int k = 0; k < 4; k++) {
        int idx[4];
        for (int i = 0; i < 4; i++) {
            int r, c;
            switch (dir) {
                case 0: r = k; c = i;     break; /* left:  row k, L->R */
                case 1: r = k; c = 3 - i; break; /* right: row k, R->L */
                case 2: r = i; c = k;     break; /* up:    col k, T->B */
                default: r = 3 - i; c = k; break; /* down: col k, B->T */
            }
            idx[i] = r * 4 + c;
        }
        int cells[4];
        for (int i = 0; i < 4; i++) cells[i] = st->board[idx[i]];
        if (slide_line(cells, &st->score)) changed = 1;
        for (int i = 0; i < 4; i++) st->board[idx[i]] = cells[i];
    }
    return changed;
}

static int any_moves(const game_state_t *st) {
    for (int i = 0; i < 16; i++) {
        if (st->board[i] == 0) return 1;
        int r = i / 4, c = i % 4;
        if (c < 3 && st->board[i] == st->board[i + 1]) return 1;
        if (r < 3 && st->board[i] == st->board[i + 4]) return 1;
    }
    return 0;
}

static void check_state(game_state_t *st) {
    for (int i = 0; i < 16; i++)
        if (st->board[i] >= 2048) st->won = true;
    if (!any_moves(st)) st->over = true;
}

static void game_event(window_t *w, const input_event_t *ev) {
    if (ev->type != EV_KEY_DOWN) return;
    game_state_t *st = (game_state_t *)w->user;

    if (st->over) {
        new_game(st); /* any key restarts once the board is dead */
        return;
    }
    if (ev->ch == 'r' || ev->ch == 'R') { new_game(st); return; }

    int dir = -1;
    switch (ev->key) {
        case KEY_LEFT:  dir = 0; break;
        case KEY_RIGHT: dir = 1; break;
        case KEY_UP:    dir = 2; break;
        case KEY_DOWN:  dir = 3; break;
        default: return;
    }

    if (move_board(st, dir)) {
        spawn_tile(st);
        check_state(st);
    }
}

/* Classic 2048 palette keyed by tile value. */
static uint32_t tile_color(int v) {
    switch (v) {
        case 2:    return rgb(238, 228, 218);
        case 4:    return rgb(237, 224, 200);
        case 8:    return rgb(242, 177, 121);
        case 16:   return rgb(245, 149, 99);
        case 32:   return rgb(246, 124, 95);
        case 64:   return rgb(246, 94, 59);
        case 128:  return rgb(237, 207, 114);
        case 256:  return rgb(237, 204, 97);
        case 512:  return rgb(237, 200, 80);
        case 1024: return rgb(237, 197, 63);
        default:   return rgb(237, 194, 46); /* 2048+ */
    }
}

static uint32_t tile_text_color(int v) {
    return (v <= 4) ? rgb(60, 56, 50) : rgb(248, 246, 242);
}

static void game_draw(window_t *w) {
    game_state_t *st = (game_state_t *)w->user;
    surface_t *s = &w->content;
    gfx_clear(s, C_BG);

    /* top bar: "2048   score: N" */
    gfx_fill_rect(s, 0, 0, s->width, BAR_H, C_BAR);
    char num[12];
    uitoa((unsigned int)st->score, num);
    char hdr[40];
    const char *pre = "2048   score: ";
    int h = 0;
    for (int i = 0; pre[i]; i++) hdr[h++] = pre[i];
    for (int i = 0; num[i]; i++) hdr[h++] = num[i];
    hdr[h] = 0;
    gfx_text(s, MARGIN, (BAR_H - FONT_H) / 2, hdr, C_TEXT);

    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            int x = MARGIN + c * (TILE + GAP);
            int y = BAR_H + GAP + r * (TILE + GAP);
            int v = st->board[r * 4 + c];
            if (v == 0) {
                gfx_fill_rect(s, x, y, TILE, TILE, C_SLOT);
                continue;
            }
            gfx_fill_rect(s, x, y, TILE, TILE, tile_color(v));
            char tb[12];
            uitoa((unsigned int)v, tb);
            int len = 0;
            while (tb[len]) len++;
            int tx = x + (TILE - len * FONT_W) / 2;
            int ty = y + (TILE - FONT_H) / 2;
            gfx_text(s, tx, ty, tb, tile_text_color(v));
        }
    }

    if (st->over) {
        gfx_fill_rect_blend(s, 0, BAR_H, s->width, s->height - BAR_H, C_OVER, 180);
        const char *msg = "Game Over";
        int len = 0;
        while (msg[len]) len++;
        int tx = (s->width - len * FONT_W) / 2;
        int ty = BAR_H + (s->height - BAR_H - FONT_H) / 2;
        gfx_text(s, tx, ty, msg, rgb(245, 240, 232));
    }
}

static void game_close(window_t *w) { kfree(w->user); }

window_t *game2048_window_create(int x, int y) {
    window_t *w = window_create("2048", 4 * 78 + 20, 4 * 78 + 48, x, y);
    if (!w) return NULL;
    game_state_t *st = (game_state_t *)kmalloc(sizeof(game_state_t));
    if (!st) { window_destroy(w); return NULL; }
    kmemset(st, 0, sizeof(*st));
    new_game(st);
    w->user = st;
    w->on_event = game_event;
    w->on_draw = game_draw;
    w->on_close = game_close;
    return w;
}
