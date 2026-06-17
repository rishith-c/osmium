#include "connect4.h"
#include "gfx.h"
#include "mem.h"

#define COLS    7
#define ROWS    6
#define CELLS   (COLS * ROWS)
#define CELL    56
#define BAR_H   30

#define EMPTY   0
#define RED     1   /* human player */
#define YELLOW  2   /* AI */

#define C_BOARD  rgb(36, 72, 180)
#define C_DARK   rgb(18, 36, 96)
#define C_BAR    rgb(24, 30, 56)
#define C_RED    rgb(228, 64, 64)
#define C_YELLOW rgb(236, 208, 64)
#define C_TEXT   rgb(238, 240, 248)

typedef struct {
    int  board[CELLS];   /* row-major, board[r * COLS + c] */
    int  turn;           /* RED or YELLOW */
    bool over;
    int  winner;         /* EMPTY (none / draw), RED, or YELLOW */
} c4_state_t;

static void new_game(c4_state_t *st) {
    kmemset(st->board, 0, sizeof(st->board));
    st->turn = RED;
    st->over = false;
    st->winner = EMPTY;
}

/* Lowest empty row in a column, or -1 if the column is full. */
static int drop_row(const int *board, int col) {
    if (col < 0 || col >= COLS) return -1;
    for (int r = ROWS - 1; r >= 0; r--)
        if (board[r * COLS + col] == EMPTY) return r;
    return -1;
}

/* Drop a disc; returns the row it landed in, or -1 if the column was full. */
static int drop_disc(int *board, int col, int player) {
    int r = drop_row(board, col);
    if (r < 0) return -1;
    board[r * COLS + col] = player;
    return r;
}

static bool board_full(const int *board) {
    for (int c = 0; c < COLS; c++)
        if (drop_row(board, c) >= 0) return false;
    return true;
}

/* Count consecutive `player` discs from (row,col) stepping (dr,dc), exclusive
 * of the origin. Bounds-checked so we never read outside [0,CELLS). */
static int run_len(const int *board, int row, int col, int dr, int dc,
                   int player) {
    int n = 0;
    int r = row + dr, c = col + dc;
    while (r >= 0 && r < ROWS && c >= 0 && c < COLS &&
           board[r * COLS + c] == player) {
        n++;
        r += dr;
        c += dc;
    }
    return n;
}

/* True if the disc just placed at (row,col) by `player` completes 4-in-a-row
 * along any of the four axes (horizontal, vertical, both diagonals). */
static bool is_win(const int *board, int row, int col, int player) {
    static const int AXES[4][2] = {
        { 0, 1 },   /* horizontal */
        { 1, 0 },   /* vertical   */
        { 1, 1 },   /* diagonal down-right */
        { 1, -1 },  /* diagonal down-left  */
    };
    for (int a = 0; a < 4; a++) {
        int dr = AXES[a][0], dc = AXES[a][1];
        int total = 1 + run_len(board, row, col, dr, dc, player)
                      + run_len(board, row, col, -dr, -dc, player);
        if (total >= 4) return true;
    }
    return false;
}

/* Simulate dropping `player` into `col` and report whether it wins outright. */
static bool wins_if_drop(const int *board, int col, int player) {
    int tmp[CELLS];
    kmemcpy(tmp, board, sizeof(tmp));
    int r = drop_disc(tmp, col, player);
    if (r < 0) return false;
    return is_win(tmp, r, col, player);
}

/* Simple AI: take an immediate win; otherwise block the player's immediate
 * win; otherwise prefer the most central legal column. */
static int ai_pick(const int *board) {
    for (int c = 0; c < COLS; c++)
        if (drop_row(board, c) >= 0 && wins_if_drop(board, c, YELLOW))
            return c;

    for (int c = 0; c < COLS; c++)
        if (drop_row(board, c) >= 0 && wins_if_drop(board, c, RED))
            return c;

    /* Center-out preference: 3, 2, 4, 1, 5, 0, 6. */
    static const int ORDER[COLS] = { 3, 2, 4, 1, 5, 0, 6 };
    for (int i = 0; i < COLS; i++)
        if (drop_row(board, ORDER[i]) >= 0) return ORDER[i];

    return -1;
}

/* Resolve the end-of-move state for the disc that landed at (row,col). */
static void settle(c4_state_t *st, int row, int col, int player) {
    if (is_win(st->board, row, col, player)) {
        st->over = true;
        st->winner = player;
    } else if (board_full(st->board)) {
        st->over = true;
        st->winner = EMPTY;
    }
}

static void c4_event(window_t *w, const input_event_t *ev) {
    if (ev->type != EV_MOUSE_BUTTON || ev->button != MOUSE_LEFT || !ev->pressed)
        return;
    c4_state_t *st = (c4_state_t *)w->user;

    if (st->over) { new_game(st); return; }
    if (st->turn != RED) return;

    int col = ev->mx / CELL;
    if (col < 0 || col >= COLS) return;

    int row = drop_disc(st->board, col, RED);
    if (row < 0) return;                 /* column full: ignore */
    settle(st, row, col, RED);
    if (st->over) return;

    int ac = ai_pick(st->board);
    if (ac < 0) return;
    int ar = drop_disc(st->board, ac, YELLOW);
    if (ar < 0) return;
    settle(st, ar, ac, YELLOW);
    st->turn = RED;
}

/* Filled disc approximated with a radius test (matches reversi style). */
static void draw_disc(surface_t *s, int cx, int cy, int rad, uint32_t col) {
    for (int dy = -rad; dy <= rad; dy++)
        for (int dx = -rad; dx <= rad; dx++)
            if (dx * dx + dy * dy <= rad * rad)
                gfx_put(s, cx + dx, cy + dy, col);
}

static void c4_draw(window_t *w) {
    c4_state_t *st = (c4_state_t *)w->user;
    surface_t *s = &w->content;

    /* status bar */
    gfx_fill_rect(s, 0, 0, s->width, BAR_H, C_BAR);
    const char *msg;
    if (st->over) {
        if (st->winner == RED)         msg = "Red wins!";
        else if (st->winner == YELLOW) msg = "Yellow wins!";
        else                           msg = "Draw";
    } else if (st->turn == RED) {
        msg = "Your turn (Red)";
    } else {
        msg = "AI thinking";
    }
    gfx_text(s, 8, (BAR_H - FONT_H) / 2, msg, C_TEXT);

    /* board */
    gfx_fill_rect(s, 0, BAR_H, COLS * CELL, ROWS * CELL, C_BOARD);
    for (int i = 0; i < CELLS; i++) {
        int r = i / COLS, c = i % COLS;
        int cx = c * CELL + CELL / 2;
        int cy = BAR_H + r * CELL + CELL / 2;
        uint32_t col = C_DARK;
        if (st->board[i] == RED)         col = C_RED;
        else if (st->board[i] == YELLOW) col = C_YELLOW;
        draw_disc(s, cx, cy, CELL / 2 - 5, col);
    }
}

static void c4_close(window_t *w) { kfree(w->user); }

window_t *connect4_window_create(int x, int y) {
    window_t *w = window_create("Connect4", COLS * CELL, ROWS * CELL + BAR_H,
                                x, y);
    if (!w) return NULL;
    c4_state_t *st = (c4_state_t *)kmalloc(sizeof(c4_state_t));
    if (!st) { window_destroy(w); return NULL; }
    new_game(st);
    w->user = st;
    w->on_event = c4_event;
    w->on_draw = c4_draw;
    w->on_close = c4_close;
    return w;
}
