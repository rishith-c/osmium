#include "pong.h"
#include "gfx.h"
#include "mem.h"

#define WIN_W      480
#define WIN_H      320

#define PADDLE_W   8
#define PADDLE_H   56
#define BALL_SZ    8
#define MARGIN     16          /* paddle distance from each side wall */

#define BALL_SPEED 220.0f      /* px/s initial horizontal serve speed */
#define AI_SPEED   180.0f      /* px/s cap on AI paddle tracking */

#define C_COURT   rgb(10, 12, 16)
#define C_LINE    rgb(60, 66, 78)
#define C_WHITE   rgb(238, 240, 248)

typedef struct {
    float ball_x, ball_y;      /* top-left of the ball square */
    float ball_vx, ball_vy;    /* px/s */
    float left_paddle_y;       /* player, top edge */
    float right_paddle_y;      /* AI, top edge */
    int   score_l, score_r;
    uint32_t rng;
} pong_state_t;

/* Advanced once per serve so successive serves differ without libc. */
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

static float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* Center the ball and serve it horizontally toward `dir` (-1 left, +1 right)
 * with a small randomized vertical component. */
static void serve(pong_state_t *st, int dir) {
    st->ball_x = (WIN_W - BALL_SZ) / 2.0f;
    st->ball_y = (WIN_H - BALL_SZ) / 2.0f;
    st->ball_vx = (dir < 0) ? -BALL_SPEED : BALL_SPEED;
    /* vy in roughly [-110, +110] px/s */
    int r = (int)(xorshift(&st->rng) % 221u) - 110;
    st->ball_vy = (float)r;
}

static void new_game(pong_state_t *st) {
    g_seed += 0x9E3779B9u;
    st->rng = g_seed ? g_seed : 1u;

    st->left_paddle_y  = (WIN_H - PADDLE_H) / 2.0f;
    st->right_paddle_y = (WIN_H - PADDLE_H) / 2.0f;
    st->score_l = 0;
    st->score_r = 0;
    serve(st, 1);
}

static void pong_update(window_t *w, double dt) {
    pong_state_t *st = (pong_state_t *)w->user;
    float t = (float)dt;

    /* Move the ball. */
    st->ball_x += st->ball_vx * t;
    st->ball_y += st->ball_vy * t;

    /* Bounce off top/bottom walls. */
    if (st->ball_y < 0.0f) {
        st->ball_y = 0.0f;
        st->ball_vy = -st->ball_vy;
    } else if (st->ball_y > WIN_H - BALL_SZ) {
        st->ball_y = WIN_H - BALL_SZ;
        st->ball_vy = -st->ball_vy;
    }

    /* AI tracks the ball center with a capped speed. */
    float ai_center = st->right_paddle_y + PADDLE_H / 2.0f;
    float ball_center = st->ball_y + BALL_SZ / 2.0f;
    float diff = ball_center - ai_center;
    float step = AI_SPEED * t;
    if (diff > step)       st->right_paddle_y += step;
    else if (diff < -step) st->right_paddle_y -= step;
    else                   st->right_paddle_y += diff;
    st->right_paddle_y = clampf(st->right_paddle_y, 0.0f, (float)(WIN_H - PADDLE_H));

    /* Paddle collision: reverse vx and tweak vy by where the ball hit. */
    float lx = (float)MARGIN;
    float rx = (float)(WIN_W - MARGIN - PADDLE_W);

    if (st->ball_vx < 0.0f &&
        st->ball_x <= lx + PADDLE_W && st->ball_x + BALL_SZ >= lx &&
        ball_center >= st->left_paddle_y && ball_center <= st->left_paddle_y + PADDLE_H) {
        st->ball_x = lx + PADDLE_W;
        st->ball_vx = -st->ball_vx;
        float off = (ball_center - (st->left_paddle_y + PADDLE_H / 2.0f)) / (PADDLE_H / 2.0f);
        st->ball_vy += off * 120.0f;
    } else if (st->ball_vx > 0.0f &&
        st->ball_x + BALL_SZ >= rx && st->ball_x <= rx + PADDLE_W &&
        ball_center >= st->right_paddle_y && ball_center <= st->right_paddle_y + PADDLE_H) {
        st->ball_x = rx - BALL_SZ;
        st->ball_vx = -st->ball_vx;
        float off = (ball_center - (st->right_paddle_y + PADDLE_H / 2.0f)) / (PADDLE_H / 2.0f);
        st->ball_vy += off * 120.0f;
    }

    /* Scoring: ball fully past a side. */
    if (st->ball_x + BALL_SZ < 0.0f) {
        st->score_r++;
        serve(st, 1);          /* serve toward the player who was scored on */
    } else if (st->ball_x > WIN_W) {
        st->score_l++;
        serve(st, -1);
    }
}

static void pong_event(window_t *w, const input_event_t *ev) {
    pong_state_t *st = (pong_state_t *)w->user;
    float maxy = (float)(WIN_H - PADDLE_H);

    if (ev->type == EV_MOUSE_MOVE) {
        /* Player paddle follows the mouse (content-relative my). */
        st->left_paddle_y = clampf((float)ev->my - PADDLE_H / 2.0f, 0.0f, maxy);
    } else if (ev->type == EV_KEY_DOWN) {
        /* Also accept arrow keys to nudge the paddle. */
        if (ev->key == KEY_UP)
            st->left_paddle_y = clampf(st->left_paddle_y - 24.0f, 0.0f, maxy);
        else if (ev->key == KEY_DOWN)
            st->left_paddle_y = clampf(st->left_paddle_y + 24.0f, 0.0f, maxy);
    }
}

/* Format "L  -  R" centered at the top of the court. */
static void draw_score(surface_t *s, int score_l, int score_r) {
    char buf[24];
    char num[12];
    int h = 0;
    uitoa((unsigned int)score_l, num);
    for (int i = 0; num[i]; i++) buf[h++] = num[i];
    const char *mid = "  -  ";
    for (int i = 0; mid[i]; i++) buf[h++] = mid[i];
    uitoa((unsigned int)score_r, num);
    for (int i = 0; num[i]; i++) buf[h++] = num[i];
    buf[h] = 0;

    int tx = (s->width - h * FONT_W) / 2;
    gfx_text(s, tx, 6, buf, C_WHITE);
}

static void pong_draw(window_t *w) {
    pong_state_t *st = (pong_state_t *)w->user;
    surface_t *s = &w->content;

    gfx_clear(s, C_COURT);

    /* Dashed center line. */
    int cx = s->width / 2 - 1;
    for (int y = 6; y < s->height - 6; y += 18)
        gfx_fill_rect(s, cx, y, 2, 10, C_LINE);

    /* Paddles. */
    gfx_fill_rect(s, MARGIN, (int)st->left_paddle_y, PADDLE_W, PADDLE_H, C_WHITE);
    gfx_fill_rect(s, WIN_W - MARGIN - PADDLE_W, (int)st->right_paddle_y,
                  PADDLE_W, PADDLE_H, C_WHITE);

    /* Ball. */
    gfx_fill_rect(s, (int)st->ball_x, (int)st->ball_y, BALL_SZ, BALL_SZ, C_WHITE);

    /* Score. */
    draw_score(s, st->score_l, st->score_r);
}

static void pong_close(window_t *w) { kfree(w->user); }

window_t *pong_window_create(int x, int y) {
    window_t *w = window_create("Pong", WIN_W, WIN_H, x, y);
    if (!w) return NULL;
    pong_state_t *st = (pong_state_t *)kmalloc(sizeof(pong_state_t));
    if (!st) { window_destroy(w); return NULL; }
    kmemset(st, 0, sizeof(*st));
    new_game(st);
    w->user = st;
    w->on_update = pong_update;
    w->on_event = pong_event;
    w->on_draw = pong_draw;
    w->on_close = pong_close;
    return w;
}
