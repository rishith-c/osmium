#include "tictactoe.h"
#include "gfx.h"
#include "mem.h"

#define CELLS   9
#define CELL    90
#define BAR_H   30

#define EMPTY   0
#define X       1   /* human player */
#define O       2   /* AI */

#define C_BG    rgb(28, 32, 44)
#define C_GRID  rgb(120, 130, 150)
#define C_BAR   rgb(24, 28, 38)
#define C_X     rgb(96, 184, 255)
#define C_O     rgb(236, 100, 110)
#define C_TEXT  rgb(238, 240, 248)

typedef struct {
    int  board[CELLS];   /* 0 empty, 1 X (player), 2 O (AI) */
    bool over;
    int  winner;         /* 0 none/draw, 1 X, 2 O */
} ttt_state_t;

static void new_game(ttt_state_t *st) {
    kmemset(st->board, 0, sizeof(st->board));
    st->over = false;
    st->winner = EMPTY;
}

/* The 8 winning lines (rows, columns, diagonals). */
static const int LINES[8][3] = {
    { 0, 1, 2 }, { 3, 4, 5 }, { 6, 7, 8 },
    { 0, 3, 6 }, { 1, 4, 7 }, { 2, 5, 8 },
    { 0, 4, 8 }, { 2, 4, 6 },
};

/* Return the player (X or O) occupying a completed line, else EMPTY. */
static int line_winner(const int *board) {
    for (int i = 0; i < 8; i++) {
        int a = board[LINES[i][0]], b = board[LINES[i][1]], c = board[LINES[i][2]];
        if (a != EMPTY && a == b && b == c) return a;
    }
    return EMPTY;
}

static bool board_full(const int *board) {
    for (int i = 0; i < CELLS; i++)
        if (board[i] == EMPTY) return false;
    return true;
}

/* Minimax score from O's perspective. O maximizes, X minimizes; depth biases
 * toward faster wins and slower losses. Full search of the tiny game tree. */
static int minimax(int *board, int turn, int depth) {
    int win = line_winner(board);
    if (win == O) return 10 - depth;
    if (win == X) return depth - 10;
    if (board_full(board)) return 0;

    int best = (turn == O) ? -1000 : 1000;
    for (int i = 0; i < CELLS; i++) {
        if (board[i] != EMPTY) continue;
        board[i] = turn;
        int score = minimax(board, turn == O ? X : O, depth + 1);
        board[i] = EMPTY;
        if (turn == O) { if (score > best) best = score; }
        else           { if (score < best) best = score; }
    }
    return best;
}

/* AI (O) picks the move with the best minimax score; -1 if none. */
static int ai_best_move(int *board) {
    int best = -1, best_score = -1000;
    for (int i = 0; i < CELLS; i++) {
        if (board[i] != EMPTY) continue;
        board[i] = O;
        int score = minimax(board, X, 1);
        board[i] = EMPTY;
        if (score > best_score) { best_score = score; best = i; }
    }
    return best;
}

/* Update over/winner after a move. */
static void settle(ttt_state_t *st) {
    int win = line_winner(st->board);
    if (win != EMPTY) {
        st->over = true;
        st->winner = win;
    } else if (board_full(st->board)) {
        st->over = true;
        st->winner = EMPTY;
    }
}

static void ttt_event(window_t *w, const input_event_t *ev) {
    if (ev->type != EV_MOUSE_BUTTON || ev->button != MOUSE_LEFT || !ev->pressed)
        return;
    ttt_state_t *st = (ttt_state_t *)w->user;

    if (st->over) { new_game(st); return; }
    if (ev->my < BAR_H) return;

    int c = ev->mx / CELL;
    int r = (ev->my - BAR_H) / CELL;
    if (c < 0 || c >= 3 || r < 0 || r >= 3) return;
    int pos = r * 3 + c;
    if (pos < 0 || pos >= CELLS || st->board[pos] != EMPTY) return;

    st->board[pos] = X;
    settle(st);
    if (st->over) return;

    int mv = ai_best_move(st->board);
    if (mv >= 0 && mv < CELLS) st->board[mv] = O;
    settle(st);
}

/* Bold diagonal stroke from (x0,y0) to (x1,y1) with a small square brush. */
static void draw_stroke(surface_t *s, int x0, int y0, int x1, int y1,
                        int half, uint32_t col) {
    int dx = x1 - x0, dy = y1 - y0;
    int steps = (dx < 0 ? -dx : dx);
    if ((dy < 0 ? -dy : dy) > steps) steps = (dy < 0 ? -dy : dy);
    if (steps == 0) steps = 1;
    for (int i = 0; i <= steps; i++) {
        int px = x0 + dx * i / steps;
        int py = y0 + dy * i / steps;
        gfx_fill_rect(s, px - half, py - half, half * 2 + 1, half * 2 + 1, col);
    }
}

/* X drawn as two diagonal strokes inside the cell. */
static void draw_x(surface_t *s, int cx, int cy, int half) {
    draw_stroke(s, cx - half, cy - half, cx + half, cy + half, 3, C_X);
    draw_stroke(s, cx + half, cy - half, cx - half, cy + half, 3, C_X);
}

/* O drawn as a ring: filled outer disc minus a filled inner disc. */
static void draw_o(surface_t *s, int cx, int cy, int rad) {
    int inner = rad - 7;
    for (int dy = -rad; dy <= rad; dy++) {
        for (int dx = -rad; dx <= rad; dx++) {
            int d2 = dx * dx + dy * dy;
            if (d2 <= rad * rad && d2 >= inner * inner)
                gfx_put(s, cx + dx, cy + dy, C_O);
        }
    }
}

static void ttt_draw(window_t *w) {
    ttt_state_t *st = (ttt_state_t *)w->user;
    surface_t *s = &w->content;

    /* status bar */
    gfx_fill_rect(s, 0, 0, s->width, BAR_H, C_BAR);
    const char *msg;
    if (st->over) {
        if (st->winner == X)      msg = "X wins!";
        else if (st->winner == O) msg = "O wins!";
        else                      msg = "Draw - click to retry";
    } else {
        msg = "Your turn (X)";
    }
    gfx_text(s, 8, (BAR_H - FONT_H) / 2, msg, C_TEXT);

    /* board background */
    gfx_fill_rect(s, 0, BAR_H, 3 * CELL, 3 * CELL, C_BG);

    /* thick grid lines (3 pixels each) */
    for (int i = 1; i < 3; i++) {
        int gx = i * CELL;
        for (int t = -1; t <= 1; t++) {
            gfx_vline(s, gx + t, BAR_H, 3 * CELL, C_GRID);
            gfx_hline(s, 0, BAR_H + gx + t, 3 * CELL, C_GRID);
        }
    }

    /* marks */
    for (int i = 0; i < CELLS; i++) {
        if (st->board[i] == EMPTY) continue;
        int r = i / 3, c = i % 3;
        int cx = c * CELL + CELL / 2;
        int cy = BAR_H + r * CELL + CELL / 2;
        if (st->board[i] == X) draw_x(s, cx, cy, CELL / 2 - 16);
        else                   draw_o(s, cx, cy, CELL / 2 - 14);
    }
}

static void ttt_close(window_t *w) { kfree(w->user); }

window_t *tictactoe_window_create(int x, int y) {
    window_t *w = window_create("TicTacToe", 3 * CELL, 3 * CELL + BAR_H, x, y);
    if (!w) return NULL;
    ttt_state_t *st = (ttt_state_t *)kmalloc(sizeof(ttt_state_t));
    if (!st) { window_destroy(w); return NULL; }
    new_game(st);
    w->user = st;
    w->on_event = ttt_event;
    w->on_draw = ttt_draw;
    w->on_close = ttt_close;
    return w;
}
