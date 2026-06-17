#include "sudoku.h"
#include "gfx.h"
#include "mem.h"

#define N      9
#define CELLS  (N * N)
#define CELL   46
#define BAR_H  30

#define C_BG     rgb(244, 244, 238)
#define C_BAR    rgb(40, 44, 56)
#define C_BARTX  rgb(236, 238, 246)
#define C_GRID   rgb(170, 174, 182)
#define C_THICK  rgb(30, 34, 44)
#define C_BOXA   rgb(244, 244, 238)
#define C_BOXB   rgb(232, 234, 240)
#define C_SEL    rgb(180, 214, 250)
#define C_GIVEN  rgb(24, 26, 32)
#define C_USER   rgb(36, 96, 220)
#define C_CONF   rgb(212, 56, 56)

typedef struct {
    int given[CELLS]; /* fixed clues (non-zero = immutable) */
    int grid[CELLS];  /* current values including clues */
    int sel;          /* selected cell index, or -1 */
} sudoku_state_t;

/* Hardcoded puzzles, 0 = blank. A static counter rotates the choice so
 * reopening the app yields a different board. */
static const int g_puzzles[3][CELLS] = {
    {
        5, 3, 0, 0, 7, 0, 0, 0, 0,
        6, 0, 0, 1, 9, 5, 0, 0, 0,
        0, 9, 8, 0, 0, 0, 0, 6, 0,
        8, 0, 0, 0, 6, 0, 0, 0, 3,
        4, 0, 0, 8, 0, 3, 0, 0, 1,
        7, 0, 0, 0, 2, 0, 0, 0, 6,
        0, 6, 0, 0, 0, 0, 2, 8, 0,
        0, 0, 0, 4, 1, 9, 0, 0, 5,
        0, 0, 0, 0, 8, 0, 0, 7, 9
    },
    {
        0, 0, 0, 2, 6, 0, 7, 0, 1,
        6, 8, 0, 0, 7, 0, 0, 9, 0,
        1, 9, 0, 0, 0, 4, 5, 0, 0,
        8, 2, 0, 1, 0, 0, 0, 4, 0,
        0, 0, 4, 6, 0, 2, 9, 0, 0,
        0, 5, 0, 0, 0, 3, 0, 2, 8,
        0, 0, 9, 3, 0, 0, 0, 7, 4,
        0, 4, 0, 0, 5, 0, 0, 3, 6,
        7, 0, 3, 0, 1, 8, 0, 0, 0
    },
    {
        0, 2, 0, 6, 0, 8, 0, 0, 0,
        5, 8, 0, 0, 0, 9, 7, 0, 0,
        0, 0, 0, 0, 4, 0, 0, 0, 0,
        3, 7, 0, 0, 0, 0, 5, 0, 0,
        6, 0, 0, 0, 0, 0, 0, 0, 4,
        0, 0, 8, 0, 0, 0, 0, 1, 3,
        0, 0, 0, 0, 2, 0, 0, 0, 0,
        0, 0, 9, 8, 0, 0, 0, 3, 6,
        0, 0, 0, 3, 0, 6, 0, 9, 0
    }
};

/* Advances once per new board so successive opens differ. */
static unsigned int g_puzzle_counter = 0;

static void new_board(sudoku_state_t *st) {
    int p = (int)(g_puzzle_counter % 3u);
    g_puzzle_counter++;
    for (int i = 0; i < CELLS; i++) {
        st->given[i] = g_puzzles[p][i];
        st->grid[i] = g_puzzles[p][i];
    }
    st->sel = -1;
}

/* True if grid[idx] is non-zero and the same value appears elsewhere in
 * its row, column, or 3x3 box. */
static int is_conflict(const sudoku_state_t *st, int idx) {
    int v = st->grid[idx];
    if (v == 0) return 0;
    int r = idx / N, c = idx % N;

    for (int k = 0; k < N; k++) {
        int ri = r * N + k;
        if (ri != idx && st->grid[ri] == v) return 1;
        int ci = k * N + c;
        if (ci != idx && st->grid[ci] == v) return 1;
    }

    int br = (r / 3) * 3, bc = (c / 3) * 3;
    for (int dr = 0; dr < 3; dr++)
        for (int dc = 0; dc < 3; dc++) {
            int bi = (br + dr) * N + (bc + dc);
            if (bi != idx && st->grid[bi] == v) return 1;
        }
    return 0;
}

/* Solved when every cell is filled and no cell conflicts. */
static int is_solved(const sudoku_state_t *st) {
    for (int i = 0; i < CELLS; i++) {
        if (st->grid[i] == 0) return 0;
        if (is_conflict(st, i)) return 0;
    }
    return 1;
}

static void sudoku_event(window_t *w, const input_event_t *ev) {
    sudoku_state_t *st = (sudoku_state_t *)w->user;

    if (ev->type == EV_MOUSE_BUTTON) {
        if (!ev->pressed || ev->button != MOUSE_LEFT) return;
        if (ev->my < BAR_H) return; /* status bar, not the grid */
        int c = ev->mx / CELL;
        int r = (ev->my - BAR_H) / CELL;
        if (c < 0 || c >= N || r < 0 || r >= N) return;
        st->sel = r * N + c;
        return;
    }

    if (ev->type == EV_KEY_DOWN) {
        /* Arrow keys move the selection (optional convenience). */
        if (ev->key == KEY_LEFT || ev->key == KEY_RIGHT ||
            ev->key == KEY_UP || ev->key == KEY_DOWN) {
            int s = st->sel < 0 ? 0 : st->sel;
            int r = s / N, c = s % N;
            if (ev->key == KEY_LEFT && c > 0) c--;
            else if (ev->key == KEY_RIGHT && c < N - 1) c++;
            else if (ev->key == KEY_UP && r > 0) r--;
            else if (ev->key == KEY_DOWN && r < N - 1) r++;
            st->sel = r * N + c;
            return;
        }

        if (st->sel < 0 || st->sel >= CELLS) return;
        if (st->given[st->sel] != 0) return; /* clues are immutable */

        if (ev->ch >= '1' && ev->ch <= '9') {
            st->grid[st->sel] = ev->ch - '0';
        } else if (ev->ch == '0' || ev->key == KEY_DELETE ||
                   ev->key == KEY_BACKSPACE) {
            st->grid[st->sel] = 0;
        }
    }
}

static void draw_digit(surface_t *s, int idx, int v, uint32_t col) {
    int r = idx / N, c = idx % N;
    int x = c * CELL, y = BAR_H + r * CELL;
    int cx = x + (CELL - FONT_W) / 2;
    int cy = y + (CELL - FONT_H) / 2;
    char buf[2] = { (char)('0' + v), 0 };
    gfx_text(s, cx, cy, buf, col);
    /* Clues drawn doubly to read as bold. */
    if (col == C_GIVEN) gfx_text(s, cx + 1, cy, buf, col);
}

static void sudoku_draw(window_t *w) {
    sudoku_state_t *st = (sudoku_state_t *)w->user;
    surface_t *s = &w->content;

    gfx_clear(s, C_BG);

    /* status bar */
    gfx_fill_rect(s, 0, 0, s->width, BAR_H, C_BAR);
    const char *msg = is_solved(st) ? "Solved!"
                                     : "Sudoku - click a cell, type 1-9";
    gfx_text(s, 8, (BAR_H - FONT_H) / 2, msg, C_BARTX);

    /* box shading + selection highlight */
    for (int i = 0; i < CELLS; i++) {
        int r = i / N, c = i % N;
        int x = c * CELL, y = BAR_H + r * CELL;
        int box = (r / 3) + (c / 3);
        uint32_t bg = (box & 1) ? C_BOXB : C_BOXA;
        if (i == st->sel) bg = C_SEL;
        gfx_fill_rect(s, x, y, CELL, CELL, bg);
    }

    /* thin grid lines */
    for (int k = 0; k <= N; k++) {
        gfx_hline(s, 0, BAR_H + k * CELL, N * CELL, C_GRID);
        gfx_vline(s, k * CELL, BAR_H, N * CELL, C_GRID);
    }

    /* thick lines between the 3x3 boxes */
    for (int k = 0; k <= N; k += 3) {
        int gy = BAR_H + k * CELL;
        gfx_hline(s, 0, gy - 1, N * CELL, C_THICK);
        gfx_hline(s, 0, gy, N * CELL, C_THICK);
        gfx_hline(s, 0, gy + 1, N * CELL, C_THICK);
        int gx = k * CELL;
        gfx_vline(s, gx - 1, BAR_H, N * CELL, C_THICK);
        gfx_vline(s, gx, BAR_H, N * CELL, C_THICK);
        gfx_vline(s, gx + 1, BAR_H, N * CELL, C_THICK);
    }

    /* digits */
    for (int i = 0; i < CELLS; i++) {
        int v = st->grid[i];
        if (v == 0) continue;
        uint32_t col;
        if (is_conflict(st, i)) col = C_CONF;
        else if (st->given[i] != 0) col = C_GIVEN;
        else col = C_USER;
        draw_digit(s, i, v, col);
    }
}

static void sudoku_close(window_t *w) { kfree(w->user); }

window_t *sudoku_window_create(int x, int y) {
    window_t *w = window_create("Sudoku", N * CELL, N * CELL + BAR_H, x, y);
    if (!w) return NULL;
    sudoku_state_t *st = (sudoku_state_t *)kmalloc(sizeof(sudoku_state_t));
    if (!st) { window_destroy(w); return NULL; }
    new_board(st);
    w->user = st;
    w->on_event = sudoku_event;
    w->on_draw = sudoku_draw;
    w->on_close = sudoku_close;
    return w;
}
