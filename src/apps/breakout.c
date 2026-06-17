#include "breakout.h"
#include "gfx.h"
#include "mem.h"

#define WIN_W      480
#define WIN_H      380

#define BAR_H      24          /* top bar for score/lives */

#define ROWS       5
#define COLS       10
#define BRICK_GAP  4
#define FIELD_PAD  8           /* left/right margin of the brick field */
#define BRICK_TOP  (BAR_H + 8) /* first brick row y */
#define BRICK_H    16

#define PADDLE_W   72
#define PADDLE_H   10
#define PADDLE_Y   (WIN_H - 24)
#define BALL_SZ    8

#define BALL_SPEED 240.0f      /* px/s overall ball speed */
#define START_LIVES 3

#define C_BG     rgb(12, 14, 20)
#define C_BAR    rgb(24, 27, 36)
#define C_WHITE  rgb(238, 240, 248)
#define C_TEXT   rgb(200, 206, 220)

/* Per-row brick colors. */
static const uint32_t ROW_COLORS[ROWS] = {
    RGB(220, 80, 80),
    RGB(220, 150, 70),
    RGB(220, 210, 80),
    RGB(90, 190, 110),
    RGB(90, 150, 220),
};

typedef struct {
    float ball_x, ball_y;          /* top-left of the ball square */
    float ball_vx, ball_vy;        /* px/s */
    float paddle_x;                /* left edge of the paddle */
    int   bricks[ROWS * COLS];     /* 1 = present, 0 = cleared */
    int   score;
    int   lives;
    bool  over;
    bool  won;
    uint32_t rng;
} breakout_state_t;

/* Advanced once per game so successive serves differ without libc. */
static uint32_t g_seed = 0x2468ACEu;

static uint32_t xorshift(uint32_t *s) {
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

static float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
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

static int brick_w(void) {
    return (WIN_W - 2 * FIELD_PAD - BRICK_GAP * (COLS - 1)) / COLS;
}

/* Geometry of brick (r,c). */
static void brick_rect(int r, int c, int *x, int *y, int *w, int *h) {
    int bw = brick_w();
    *x = FIELD_PAD + c * (bw + BRICK_GAP);
    *y = BRICK_TOP + r * (BRICK_H + BRICK_GAP);
    *w = bw;
    *h = BRICK_H;
}

/* sqrt via a short Newton iteration (no libm on the freestanding target). */
static float fsqrt(float v) {
    if (v <= 0.0f) return 0.0f;
    float g = v;
    for (int i = 0; i < 8; i++) g = 0.5f * (g + v / g);
    return g;
}

/* Place the ball resting on the paddle and serve upward at a random angle. */
static void serve(breakout_state_t *st) {
    st->paddle_x = (WIN_W - PADDLE_W) / 2.0f;
    st->ball_x = (WIN_W - BALL_SZ) / 2.0f;
    st->ball_y = (float)(PADDLE_Y - BALL_SZ);
    /* vx in roughly [-120, +120], vy upward; normalize to BALL_SPEED. */
    st->ball_vx = (float)((int)(xorshift(&st->rng) % 241u) - 120);
    st->ball_vy = -200.0f;
    float mag = fsqrt(st->ball_vx * st->ball_vx + st->ball_vy * st->ball_vy);
    if (mag > 0.0f) {
        st->ball_vx *= BALL_SPEED / mag;
        st->ball_vy *= BALL_SPEED / mag;
    }
}

static void new_game(breakout_state_t *st) {
    g_seed += 0x9E3779B9u;
    st->rng = g_seed ? g_seed : 1u;
    for (int i = 0; i < ROWS * COLS; i++) st->bricks[i] = 1;
    st->score = 0;
    st->lives = START_LIVES;
    st->over = false;
    st->won = false;
    serve(st);
}

/* Returns 1 if any brick is still present. */
static int bricks_remain(breakout_state_t *st) {
    for (int i = 0; i < ROWS * COLS; i++)
        if (st->bricks[i]) return 1;
    return 0;
}

static void breakout_update(window_t *w, double dt) {
    breakout_state_t *st = (breakout_state_t *)w->user;
    if (st->over || st->won) return;

    float t = (float)dt;
    st->ball_x += st->ball_vx * t;
    st->ball_y += st->ball_vy * t;

    /* Bounce off side walls. */
    if (st->ball_x < 0.0f) {
        st->ball_x = 0.0f;
        st->ball_vx = -st->ball_vx;
    } else if (st->ball_x > WIN_W - BALL_SZ) {
        st->ball_x = (float)(WIN_W - BALL_SZ);
        st->ball_vx = -st->ball_vx;
    }

    /* Bounce off top wall (just below the bar). */
    if (st->ball_y < (float)BAR_H) {
        st->ball_y = (float)BAR_H;
        st->ball_vy = -st->ball_vy;
    }

    /* Paddle collision: bounce up, steer vx by where it hit. */
    float ball_cx = st->ball_x + BALL_SZ / 2.0f;
    if (st->ball_vy > 0.0f &&
        st->ball_y + BALL_SZ >= (float)PADDLE_Y &&
        st->ball_y <= (float)(PADDLE_Y + PADDLE_H) &&
        ball_cx >= st->paddle_x && ball_cx <= st->paddle_x + PADDLE_W) {
        st->ball_y = (float)(PADDLE_Y - BALL_SZ);
        st->ball_vy = -st->ball_vy;
        float off = (ball_cx - (st->paddle_x + PADDLE_W / 2.0f)) / (PADDLE_W / 2.0f);
        st->ball_vx += off * 160.0f;
        st->ball_vx = clampf(st->ball_vx, -BALL_SPEED, BALL_SPEED);
    }

    /* Brick collision: first overlapping present brick is removed. */
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            int idx = r * COLS + c;
            if (!st->bricks[idx]) continue;
            int bx, by, bw, bh;
            brick_rect(r, c, &bx, &by, &bw, &bh);
            if (st->ball_x + BALL_SZ > (float)bx && st->ball_x < (float)(bx + bw) &&
                st->ball_y + BALL_SZ > (float)by && st->ball_y < (float)(by + bh)) {
                st->bricks[idx] = 0;
                st->score += 10;
                /* Bounce on the axis of shallower penetration. */
                float overlap_x = (st->ball_x + BALL_SZ / 2.0f) - (bx + bw / 2.0f);
                float overlap_y = (st->ball_y + BALL_SZ / 2.0f) - (by + bh / 2.0f);
                float ax = overlap_x < 0 ? -overlap_x : overlap_x;
                float ay = overlap_y < 0 ? -overlap_y : overlap_y;
                if (ay * bw > ax * bh) st->ball_vy = -st->ball_vy;
                else                   st->ball_vx = -st->ball_vx;
                if (!bricks_remain(st)) st->won = true;
                goto done_bricks;
            }
        }
    }
done_bricks:;

    /* Ball fell below the field: lose a life. */
    if (st->ball_y > (float)WIN_H) {
        st->lives--;
        if (st->lives <= 0) {
            st->lives = 0;
            st->over = true;
        } else {
            serve(st);
        }
    }
}

static void breakout_event(window_t *w, const input_event_t *ev) {
    breakout_state_t *st = (breakout_state_t *)w->user;
    float maxx = (float)(WIN_W - PADDLE_W);

    /* After a finished game, a click or key restarts. */
    if (st->over || st->won) {
        if ((ev->type == EV_MOUSE_BUTTON && ev->pressed) || ev->type == EV_KEY_DOWN)
            new_game(st);
        return;
    }

    if (ev->type == EV_MOUSE_MOVE) {
        st->paddle_x = clampf((float)ev->mx - PADDLE_W / 2.0f, 0.0f, maxx);
    } else if (ev->type == EV_KEY_DOWN) {
        if (ev->key == KEY_LEFT)
            st->paddle_x = clampf(st->paddle_x - 28.0f, 0.0f, maxx);
        else if (ev->key == KEY_RIGHT)
            st->paddle_x = clampf(st->paddle_x + 28.0f, 0.0f, maxx);
    }
}

/* "score: N   lives: N" into buf. */
static void format_status(const breakout_state_t *st, char *buf) {
    char num[12];
    int h = 0;
    const char *s1 = "score: ";
    for (int i = 0; s1[i]; i++) buf[h++] = s1[i];
    uitoa((unsigned int)st->score, num);
    for (int i = 0; num[i]; i++) buf[h++] = num[i];
    const char *s2 = "   lives: ";
    for (int i = 0; s2[i]; i++) buf[h++] = s2[i];
    uitoa((unsigned int)st->lives, num);
    for (int i = 0; num[i]; i++) buf[h++] = num[i];
    buf[h] = 0;
}

static void breakout_draw(window_t *w) {
    breakout_state_t *st = (breakout_state_t *)w->user;
    surface_t *s = &w->content;

    gfx_clear(s, C_BG);

    /* Top bar with status. */
    gfx_fill_rect(s, 0, 0, s->width, BAR_H, C_BAR);
    char buf[48];
    format_status(st, buf);
    gfx_text(s, 8, (BAR_H - FONT_H) / 2, buf, C_TEXT);

    if (st->won || st->over) {
        const char *msg = st->won ? "You win!" : "Game Over";
        int len = (int)kstrlen(msg);
        gfx_text(s, s->width - len * FONT_W - 8, (BAR_H - FONT_H) / 2, msg, C_WHITE);
    }

    /* Bricks, colored per row. */
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            if (!st->bricks[r * COLS + c]) continue;
            int bx, by, bw, bh;
            brick_rect(r, c, &bx, &by, &bw, &bh);
            gfx_fill_rect(s, bx, by, bw, bh, ROW_COLORS[r]);
        }
    }

    /* Paddle and ball. */
    gfx_fill_rect(s, (int)st->paddle_x, PADDLE_Y, PADDLE_W, PADDLE_H, C_WHITE);
    gfx_fill_rect(s, (int)st->ball_x, (int)st->ball_y, BALL_SZ, BALL_SZ, C_WHITE);
}

static void breakout_close(window_t *w) { kfree(w->user); }

window_t *breakout_window_create(int x, int y) {
    window_t *w = window_create("Breakout", WIN_W, WIN_H, x, y);
    if (!w) return NULL;
    breakout_state_t *st = (breakout_state_t *)kmalloc(sizeof(breakout_state_t));
    if (!st) { window_destroy(w); return NULL; }
    kmemset(st, 0, sizeof(*st));
    new_game(st);
    w->user = st;
    w->on_update = breakout_update;
    w->on_event = breakout_event;
    w->on_draw = breakout_draw;
    w->on_close = breakout_close;
    return w;
}
