#include "reversi.h"
#include "gfx.h"
#include "mem.h"

#define GRID    8
#define CELLS   (GRID * GRID)
#define CELL    44
#define BAR_H   28

#define EMPTY   0
#define BLACK   1   /* human player */
#define WHITE   2   /* AI */

#define C_BOARD  rgb(28, 110, 64)
#define C_GRID   rgb(18, 72, 42)
#define C_BAR    rgb(24, 40, 32)
#define C_BLACK  rgb(24, 24, 28)
#define C_WHITE  rgb(238, 240, 248)
#define C_TEXT   rgb(238, 240, 248)

typedef struct {
    int  board[CELLS];
    int  turn;     /* BLACK or WHITE */
    bool over;
} rev_state_t;

/* The 8 scan directions as (dr, dc) pairs. */
static const int DIRS[8][2] = {
    { -1, -1 }, { -1, 0 }, { -1, 1 },
    {  0, -1 },            {  0, 1 },
    {  1, -1 }, {  1, 0 }, {  1, 1 },
};

static int opponent(int player) {
    return player == BLACK ? WHITE : BLACK;
}

/* True if placing `player` at `pos` would flip at least one opponent line. */
static bool is_legal(const int *board, int pos, int player) {
    if (pos < 0 || pos >= CELLS || board[pos] != EMPTY) return false;
    int r = pos / GRID, c = pos % GRID;
    int opp = opponent(player);
    for (int d = 0; d < 8; d++) {
        int nr = r + DIRS[d][0], nc = c + DIRS[d][1];
        int seen = 0;
        while (nr >= 0 && nr < GRID && nc >= 0 && nc < GRID &&
               board[nr * GRID + nc] == opp) {
            nr += DIRS[d][0];
            nc += DIRS[d][1];
            seen++;
        }
        if (seen > 0 && nr >= 0 && nr < GRID && nc >= 0 && nc < GRID &&
            board[nr * GRID + nc] == player)
            return true;
    }
    return false;
}

/* Place `player` at `pos`, flipping all bracketed opponent lines. Returns the
 * number of discs flipped (0 if the move was not legal). */
static int apply_move(int *board, int pos, int player) {
    if (!is_legal(board, pos, player)) return 0;
    int r = pos / GRID, c = pos % GRID;
    int opp = opponent(player);
    int flipped = 0;
    board[pos] = player;
    for (int d = 0; d < 8; d++) {
        int nr = r + DIRS[d][0], nc = c + DIRS[d][1];
        int run = 0;
        while (nr >= 0 && nr < GRID && nc >= 0 && nc < GRID &&
               board[nr * GRID + nc] == opp) {
            nr += DIRS[d][0];
            nc += DIRS[d][1];
            run++;
        }
        if (run > 0 && nr >= 0 && nr < GRID && nc >= 0 && nc < GRID &&
            board[nr * GRID + nc] == player) {
            /* Walk back from the bracketing disc, flipping the run. */
            int br = r + DIRS[d][0], bc = c + DIRS[d][1];
            for (int i = 0; i < run; i++) {
                board[br * GRID + bc] = player;
                flipped++;
                br += DIRS[d][0];
                bc += DIRS[d][1];
            }
        }
    }
    return flipped;
}

static bool any_legal(const int *board, int player) {
    for (int i = 0; i < CELLS; i++)
        if (is_legal(board, i, player)) return true;
    return false;
}

static void count_discs(const int *board, int *black, int *white) {
    int b = 0, w = 0;
    for (int i = 0; i < CELLS; i++) {
        if (board[i] == BLACK) b++;
        else if (board[i] == WHITE) w++;
    }
    *black = b;
    *white = w;
}

static void new_game(rev_state_t *st) {
    kmemset(st->board, 0, sizeof(st->board));
    st->board[3 * GRID + 3] = WHITE;
    st->board[3 * GRID + 4] = BLACK;
    st->board[4 * GRID + 3] = BLACK;
    st->board[4 * GRID + 4] = WHITE;
    st->turn = BLACK;
    st->over = false;
}

/* Greedy AI: pick the legal move flipping the most discs. */
static int ai_best_move(const int *board) {
    int best = -1, best_flips = -1;
    for (int i = 0; i < CELLS; i++) {
        if (board[i] != EMPTY) continue;
        int dummy[CELLS];
        kmemcpy(dummy, board, sizeof(dummy));
        int f = apply_move(dummy, i, WHITE);
        if (f > best_flips) { best_flips = f; best = i; }
    }
    return best;
}

/* Advance turns: let White play greedily, pass when a side is stuck, and stop
 * once control returns to Black or the game ends. */
static void advance(rev_state_t *st) {
    for (;;) {
        if (!any_legal(st->board, BLACK) && !any_legal(st->board, WHITE)) {
            st->over = true;
            return;
        }
        if (st->turn == BLACK) {
            if (any_legal(st->board, BLACK)) return;  /* wait for the player */
            st->turn = WHITE;                          /* Black passes */
            continue;
        }
        /* White's turn. */
        if (any_legal(st->board, WHITE)) {
            int mv = ai_best_move(st->board);
            if (mv >= 0) apply_move(st->board, mv, WHITE);
        }
        st->turn = BLACK;                              /* hand back to Black */
    }
}

static void rev_event(window_t *w, const input_event_t *ev) {
    if (ev->type != EV_MOUSE_BUTTON || ev->button != MOUSE_LEFT || !ev->pressed)
        return;
    rev_state_t *st = (rev_state_t *)w->user;

    if (st->over) { new_game(st); return; }
    if (st->turn != BLACK) return;
    if (ev->my < BAR_H) return;

    int c = ev->mx / CELL;
    int r = (ev->my - BAR_H) / CELL;
    if (c < 0 || c >= GRID || r < 0 || r >= GRID) return;
    int pos = r * GRID + c;

    if (!is_legal(st->board, pos, BLACK)) return;
    apply_move(st->board, pos, BLACK);
    st->turn = WHITE;
    advance(st);
}

/* Append a non-negative integer to buf at *n (no libc). */
static void append_uint(char *buf, int *n, int v) {
    char tmp[12];
    int t = 0;
    if (v < 0) v = 0;
    if (v == 0) tmp[t++] = '0';
    while (v > 0 && t < 11) { tmp[t++] = (char)('0' + v % 10); v /= 10; }
    while (t > 0) buf[(*n)++] = tmp[--t];
}

static void append_str(char *buf, int *n, const char *s) {
    while (*s) buf[(*n)++] = *s++;
}

/* Filled disc approximated with a midpoint-circle fill. */
static void draw_disc(surface_t *s, int cx, int cy, int rad, uint32_t col) {
    for (int dy = -rad; dy <= rad; dy++) {
        for (int dx = -rad; dx <= rad; dx++) {
            if (dx * dx + dy * dy <= rad * rad)
                gfx_put(s, cx + dx, cy + dy, col);
        }
    }
}

static void rev_draw(window_t *w) {
    rev_state_t *st = (rev_state_t *)w->user;
    surface_t *s = &w->content;

    int black, white;
    count_discs(st->board, &black, &white);

    /* status bar */
    gfx_fill_rect(s, 0, 0, s->width, BAR_H, C_BAR);

    char line[48];
    int n = 0;
    if (st->over) {
        append_str(line, &n, "Game over - ");
        if (black > white)      append_str(line, &n, "Black wins!");
        else if (white > black) append_str(line, &n, "White wins!");
        else                    append_str(line, &n, "Tie!");
    } else if (st->turn == BLACK) {
        append_str(line, &n, "Your turn (Black)");
    } else {
        append_str(line, &n, "White thinking");
    }
    line[n] = 0;
    gfx_text(s, 8, (BAR_H - FONT_H) / 2, line, C_TEXT);

    char score[20];
    n = 0;
    append_str(score, &n, "B:");
    append_uint(score, &n, black);
    append_str(score, &n, " W:");
    append_uint(score, &n, white);
    score[n] = 0;
    gfx_text(s, s->width - (int)kstrlen(score) * FONT_W - 8,
             (BAR_H - FONT_H) / 2, score, C_TEXT);

    /* board */
    gfx_fill_rect(s, 0, BAR_H, GRID * CELL, GRID * CELL, C_BOARD);
    for (int i = 0; i <= GRID; i++) {
        gfx_hline(s, 0, BAR_H + i * CELL, GRID * CELL, C_GRID);
        gfx_vline(s, i * CELL, BAR_H, GRID * CELL, C_GRID);
    }

    for (int i = 0; i < CELLS; i++) {
        if (st->board[i] == EMPTY) continue;
        int r = i / GRID, c = i % GRID;
        int cx = c * CELL + CELL / 2;
        int cy = BAR_H + r * CELL + CELL / 2;
        draw_disc(s, cx, cy, CELL / 2 - 5,
                  st->board[i] == BLACK ? C_BLACK : C_WHITE);
    }

    /* hint dots on the player's legal moves */
    if (!st->over && st->turn == BLACK) {
        for (int i = 0; i < CELLS; i++) {
            if (!is_legal(st->board, i, BLACK)) continue;
            int r = i / GRID, c = i % GRID;
            int cx = c * CELL + CELL / 2;
            int cy = BAR_H + r * CELL + CELL / 2;
            draw_disc(s, cx, cy, 3, C_GRID);
        }
    }
}

static void rev_close(window_t *w) { kfree(w->user); }

window_t *reversi_window_create(int x, int y) {
    window_t *w = window_create("Reversi", GRID * CELL, GRID * CELL + BAR_H,
                                x, y);
    if (!w) return NULL;
    rev_state_t *st = (rev_state_t *)kmalloc(sizeof(rev_state_t));
    if (!st) { window_destroy(w); return NULL; }
    new_game(st);
    w->user = st;
    w->on_event = rev_event;
    w->on_draw = rev_draw;
    w->on_close = rev_close;
    return w;
}
