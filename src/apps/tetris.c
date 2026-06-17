#include "tetris.h"
#include "gfx.h"
#include "mem.h"

#define COLS    10
#define ROWS    20
#define CELL    22
#define PANEL   90
#define PAD     4

#define FALL_INTERVAL 0.5

#define C_BG    rgb(24, 26, 34)
#define C_GRID  rgb(40, 43, 54)
#define C_PANEL rgb(32, 34, 44)
#define C_TEXT  rgb(232, 236, 246)
#define C_OVER  rgb(16, 14, 20)

typedef struct {
    int      board[ROWS][COLS];   /* 0 empty, else color index 1..7 */
    int      type;                /* current piece type 0..6 */
    int      rot;                 /* current rotation 0..3 */
    int      px, py;              /* current piece top-left in board cells */
    int      score;
    int      lines;
    bool     over;
    double   fall;                /* accumulated time since last drop */
    uint32_t rng;
} tetris_state_t;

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

/*
 * The 7 tetrominoes, each as 4 rotations of a 4x4 bitmap. Color index is
 * (type + 1) so 0 stays "empty" in the board array.
 *   0=I 1=O 2=T 3=S 4=Z 5=J 6=L
 */
static const uint8_t PIECES[7][4][4][4] = {
    /* I */
    {
        {{0,0,0,0},{1,1,1,1},{0,0,0,0},{0,0,0,0}},
        {{0,0,1,0},{0,0,1,0},{0,0,1,0},{0,0,1,0}},
        {{0,0,0,0},{0,0,0,0},{1,1,1,1},{0,0,0,0}},
        {{0,1,0,0},{0,1,0,0},{0,1,0,0},{0,1,0,0}},
    },
    /* O */
    {
        {{0,1,1,0},{0,1,1,0},{0,0,0,0},{0,0,0,0}},
        {{0,1,1,0},{0,1,1,0},{0,0,0,0},{0,0,0,0}},
        {{0,1,1,0},{0,1,1,0},{0,0,0,0},{0,0,0,0}},
        {{0,1,1,0},{0,1,1,0},{0,0,0,0},{0,0,0,0}},
    },
    /* T */
    {
        {{0,1,0,0},{1,1,1,0},{0,0,0,0},{0,0,0,0}},
        {{0,1,0,0},{0,1,1,0},{0,1,0,0},{0,0,0,0}},
        {{0,0,0,0},{1,1,1,0},{0,1,0,0},{0,0,0,0}},
        {{0,1,0,0},{1,1,0,0},{0,1,0,0},{0,0,0,0}},
    },
    /* S */
    {
        {{0,1,1,0},{1,1,0,0},{0,0,0,0},{0,0,0,0}},
        {{0,1,0,0},{0,1,1,0},{0,0,1,0},{0,0,0,0}},
        {{0,0,0,0},{0,1,1,0},{1,1,0,0},{0,0,0,0}},
        {{1,0,0,0},{1,1,0,0},{0,1,0,0},{0,0,0,0}},
    },
    /* Z */
    {
        {{1,1,0,0},{0,1,1,0},{0,0,0,0},{0,0,0,0}},
        {{0,0,1,0},{0,1,1,0},{0,1,0,0},{0,0,0,0}},
        {{0,0,0,0},{1,1,0,0},{0,1,1,0},{0,0,0,0}},
        {{0,1,0,0},{1,1,0,0},{1,0,0,0},{0,0,0,0}},
    },
    /* J */
    {
        {{1,0,0,0},{1,1,1,0},{0,0,0,0},{0,0,0,0}},
        {{0,1,1,0},{0,1,0,0},{0,1,0,0},{0,0,0,0}},
        {{0,0,0,0},{1,1,1,0},{0,0,1,0},{0,0,0,0}},
        {{0,1,0,0},{0,1,0,0},{1,1,0,0},{0,0,0,0}},
    },
    /* L */
    {
        {{0,0,1,0},{1,1,1,0},{0,0,0,0},{0,0,0,0}},
        {{0,1,0,0},{0,1,0,0},{0,1,1,0},{0,0,0,0}},
        {{0,0,0,0},{1,1,1,0},{1,0,0,0},{0,0,0,0}},
        {{1,1,0,0},{0,1,0,0},{0,1,0,0},{0,0,0,0}},
    },
};

/* Seven-color palette indexed by (color index - 1). */
static uint32_t piece_color(int idx) {
    switch (idx) {
        case 1:  return rgb(64, 200, 224);  /* I cyan   */
        case 2:  return rgb(236, 208, 72);  /* O yellow */
        case 3:  return rgb(176, 100, 220); /* T purple */
        case 4:  return rgb(96, 200, 104);  /* S green  */
        case 5:  return rgb(232, 92, 92);   /* Z red    */
        case 6:  return rgb(80, 124, 232);  /* J blue   */
        default: return rgb(236, 148, 64);  /* L orange */
    }
}

/* True if piece `type` at rotation `rot` placed at (ox,oy) is legal. */
static bool collides(const tetris_state_t *st, int type, int rot, int ox, int oy) {
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            if (!PIECES[type][rot][r][c]) continue;
            int bx = ox + c;
            int by = oy + r;
            if (bx < 0 || bx >= COLS || by >= ROWS) return true;
            if (by < 0) continue; /* allow spawning partly above the top */
            if (st->board[by][bx] != 0) return true;
        }
    }
    return false;
}

static void spawn_piece(tetris_state_t *st) {
    st->type = (int)(xorshift(&st->rng) % 7u);
    st->rot = 0;
    st->px = 3;
    st->py = 0;
    if (collides(st, st->type, st->rot, st->px, st->py)) st->over = true;
}

static void new_game(tetris_state_t *st) {
    kmemset(st->board, 0, sizeof(st->board));
    st->score = 0;
    st->lines = 0;
    st->over = false;
    st->fall = 0.0;
    st->rng = g_seed_counter;
    if (st->rng == 0) st->rng = 1;
    g_seed_counter += 0x9E3779B9u;
    spawn_piece(st);
}

/* Stamp the current piece into the board using its color index. */
static void lock_piece(tetris_state_t *st) {
    int color = st->type + 1;
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            if (!PIECES[st->type][st->rot][r][c]) continue;
            int bx = st->px + c;
            int by = st->py + r;
            if (by < 0 || by >= ROWS || bx < 0 || bx >= COLS) continue;
            st->board[by][bx] = color;
        }
    }
}

/* Remove full rows, compacting everything above downward. */
static void clear_lines(tetris_state_t *st) {
    int cleared = 0;
    for (int r = ROWS - 1; r >= 0; ) {
        bool full = true;
        for (int c = 0; c < COLS; c++)
            if (st->board[r][c] == 0) { full = false; break; }
        if (!full) { r--; continue; }
        for (int rr = r; rr > 0; rr--)
            for (int c = 0; c < COLS; c++)
                st->board[rr][c] = st->board[rr - 1][c];
        for (int c = 0; c < COLS; c++) st->board[0][c] = 0;
        cleared++;
        /* re-test the same row index, which now holds the shifted-down row */
    }
    if (cleared > 0) {
        st->lines += cleared;
        /* classic-ish scoring: more points for multi-line clears */
        static const int table[5] = { 0, 40, 100, 300, 1200 };
        st->score += table[cleared];
    }
}

/* Move the piece down one row; lock + respawn when it can't fall. */
static void step_down(tetris_state_t *st) {
    if (!collides(st, st->type, st->rot, st->px, st->py + 1)) {
        st->py++;
        return;
    }
    lock_piece(st);
    clear_lines(st);
    spawn_piece(st);
}

static void tetris_event(window_t *w, const input_event_t *ev) {
    if (ev->type != EV_KEY_DOWN) return;
    tetris_state_t *st = (tetris_state_t *)w->user;

    if (st->over) {
        new_game(st); /* any key restarts once the board is dead */
        return;
    }

    switch (ev->key) {
        case KEY_LEFT:
            if (!collides(st, st->type, st->rot, st->px - 1, st->py)) st->px--;
            break;
        case KEY_RIGHT:
            if (!collides(st, st->type, st->rot, st->px + 1, st->py)) st->px++;
            break;
        case KEY_UP: {
            int nr = (st->rot + 1) & 3;
            if (!collides(st, st->type, nr, st->px, st->py)) st->rot = nr;
            break;
        }
        case KEY_DOWN:
            step_down(st);
            st->fall = 0.0;
            break;
        default:
            break;
    }
}

static void tetris_update(window_t *w, double dt) {
    tetris_state_t *st = (tetris_state_t *)w->user;
    if (st->over) return;
    st->fall += dt;
    while (st->fall >= FALL_INTERVAL) {
        st->fall -= FALL_INTERVAL;
        step_down(st);
        if (st->over) break;
    }
}

static void draw_cell(surface_t *s, int col, int row, uint32_t color) {
    int x = PAD + col * CELL;
    int y = PAD + row * CELL;
    gfx_fill_rect(s, x, y, CELL, CELL, color);
    gfx_rect(s, x, y, CELL, CELL, C_GRID);
}

/* Draw "label value" into the panel; returns nothing, just emits text. */
static void draw_stat(surface_t *s, int x, int y, const char *label, int value) {
    char buf[32];
    char num[12];
    uitoa((unsigned int)value, num);
    int n = 0;
    for (int i = 0; label[i]; i++) buf[n++] = label[i];
    for (int i = 0; num[i]; i++)   buf[n++] = num[i];
    buf[n] = 0;
    gfx_text(s, x, y, buf, C_TEXT);
}

static void tetris_draw(window_t *w) {
    tetris_state_t *st = (tetris_state_t *)w->user;
    surface_t *s = &w->content;

    gfx_clear(s, C_BG);

    /* settled cells */
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++)
            if (st->board[r][c] != 0)
                draw_cell(s, c, r, piece_color(st->board[r][c]));
            else
                draw_cell(s, c, r, C_GRID);

    /* falling piece */
    if (!st->over) {
        uint32_t color = piece_color(st->type + 1);
        for (int r = 0; r < 4; r++) {
            for (int c = 0; c < 4; c++) {
                if (!PIECES[st->type][st->rot][r][c]) continue;
                int br = st->py + r;
                int bc = st->px + c;
                if (br < 0 || br >= ROWS || bc < 0 || bc >= COLS) continue;
                draw_cell(s, bc, br, color);
            }
        }
    }

    /* right panel */
    int panel_x = PAD + COLS * CELL;
    gfx_fill_rect(s, panel_x, 0, s->width - panel_x, s->height, C_PANEL);
    draw_stat(s, panel_x + 8, 12, "score: ", st->score);
    draw_stat(s, panel_x + 8, 12 + FONT_H + 6, "lines: ", st->lines);

    if (st->over) {
        gfx_fill_rect_blend(s, 0, 0, s->width, s->height, C_OVER, 180);
        const char *msg = "Game Over";
        int len = 0;
        while (msg[len]) len++;
        int tx = (s->width - len * FONT_W) / 2;
        int ty = (s->height - FONT_H) / 2;
        gfx_text(s, tx, ty, msg, rgb(245, 240, 232));
    }
}

static void tetris_close(window_t *w) { kfree(w->user); }

window_t *tetris_window_create(int x, int y) {
    window_t *w = window_create("Tetris", COLS * CELL + PANEL, ROWS * CELL + 8, x, y);
    if (!w) return NULL;
    tetris_state_t *st = (tetris_state_t *)kmalloc(sizeof(tetris_state_t));
    if (!st) { window_destroy(w); return NULL; }
    kmemset(st, 0, sizeof(*st));
    new_game(st);
    w->user = st;
    w->on_event = tetris_event;
    w->on_update = tetris_update;
    w->on_draw = tetris_draw;
    w->on_close = tetris_close;
    return w;
}
