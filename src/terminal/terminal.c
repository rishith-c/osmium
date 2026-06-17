#include "terminal.h"
#include "donut.h"
#include "gfx.h"
#include "mem.h"
#include "settings.h"

#define COLS 64
#define ROWS 30
#define DONUT_ROWS (ROWS - 2)        /* last 2 rows: status + prompt */
#define CELL_W FONT_W
#define CELL_H FONT_H

#define TERM_BG     rgb(8, 12, 16)
#define TERM_GREEN  rgb(120, 240, 150)
#define TERM_CYAN   rgb(120, 220, 240)
#define TERM_DIM    rgb(70, 120, 90)

typedef struct {
    donut_t donut;
    bool    donut_on;
    char    grid[COLS * DONUT_ROWS];
    char    input[COLS];
    int     input_len;
    char    status[COLS];
    double  blink;
} term_state_t;

static void set_status(term_state_t *t, const char *s) {
    int i = 0;
    for (; s[i] && i < COLS - 1; i++) t->status[i] = s[i];
    t->status[i] = 0;
}

static bool streq(const char *a, const char *b) { return kstrcmp(a, b) == 0; }

static void run_command(term_state_t *t, const char *cmd) {
    if (streq(cmd, "")) return;
    if (streq(cmd, "help"))
        set_status(t, "cmds: help clear spin stop faster slower ver");
    else if (streq(cmd, "clear"))
        set_status(t, "");
    else if (streq(cmd, "spin") || streq(cmd, "start"))
        { t->donut_on = true; set_status(t, "donut: on"); }
    else if (streq(cmd, "stop"))
        { t->donut_on = false; set_status(t, "donut: paused"); }
    else if (streq(cmd, "faster"))
        { g_settings.donut_speed *= 1.4; if (g_settings.donut_speed > 8) g_settings.donut_speed = 8; set_status(t, "speed up"); }
    else if (streq(cmd, "slower"))
        { g_settings.donut_speed /= 1.4; if (g_settings.donut_speed < 0.1) g_settings.donut_speed = 0.1; set_status(t, "speed down"); }
    else if (streq(cmd, "ver"))
        set_status(t, "Osmium OS " OS_VERSION " - donut terminal");
    else {
        char msg[COLS];
        int i = 0;
        const char *p = "unknown: ";
        while (p[i]) { msg[i] = p[i]; i++; }
        for (int j = 0; cmd[j] && i < COLS - 1; j++, i++) msg[i] = cmd[j];
        msg[i] = 0;
        set_status(t, msg);
    }
}

static void term_event(window_t *w, const input_event_t *ev) {
    if (ev->type != EV_KEY_DOWN) return;
    term_state_t *t = (term_state_t *)w->user;
    if (ev->key == KEY_ENTER) {
        t->input[t->input_len] = 0;
        run_command(t, t->input);
        t->input_len = 0;
        t->input[0] = 0;
    } else if (ev->key == KEY_BACKSPACE) {
        if (t->input_len > 0) t->input[--t->input_len] = 0;
    } else if (ev->ch >= 32 && ev->ch < 127 && t->input_len < COLS - 4) {
        t->input[t->input_len++] = ev->ch;
        t->input[t->input_len] = 0;
    }
}

static void term_update(window_t *w, double dt) {
    term_state_t *t = (term_state_t *)w->user;
    t->blink += dt;
    if (t->donut_on) {
        t->donut.speed = g_settings.donut_speed;
        donut_step(&t->donut, dt);
    }
}

static void draw_row_text(surface_t *s, int row, const char *str, uint32_t fg) {
    int y = row * CELL_H;
    int x = 0;
    for (const char *p = str; *p && x < COLS * CELL_W; p++, x += CELL_W)
        gfx_char(s, x, y, *p, fg);
}

static void term_draw(window_t *w) {
    term_state_t *t = (term_state_t *)w->user;
    surface_t *s = &w->content;
    gfx_clear(s, TERM_BG);

    if (t->donut_on) {
        donut_render(&t->donut, t->grid, COLS, DONUT_ROWS);
        for (int row = 0; row < DONUT_ROWS; row++) {
            for (int col = 0; col < COLS; col++) {
                char c = t->grid[row * COLS + col];
                if (c != ' ') gfx_char(s, col * CELL_W, row * CELL_H, c, TERM_GREEN);
            }
        }
    } else {
        gfx_text(s, 8, 8, "[donut paused - type 'spin']", TERM_DIM);
    }

    /* status line */
    gfx_fill_rect(s, 0, (ROWS - 2) * CELL_H, s->width, CELL_H, rgb(14, 20, 26));
    draw_row_text(s, ROWS - 2, t->status, TERM_CYAN);

    /* prompt line */
    int py = (ROWS - 1) * CELL_H;
    gfx_char(s, 0, py, '>', TERM_GREEN);
    gfx_char(s, CELL_W, py, ' ', TERM_GREEN);
    int x = 2 * CELL_W;
    for (int i = 0; i < t->input_len; i++, x += CELL_W)
        gfx_char(s, x, py, t->input[i], TERM_GREEN);
    if ((t->blink - (int)t->blink) < 0.5)
        gfx_fill_rect(s, x, py, CELL_W, CELL_H, TERM_GREEN);
}

static void term_close(window_t *w) { kfree(w->user); }

window_t *terminal_window_create(int x, int y) {
    window_t *w = window_create("Terminal", COLS * CELL_W, ROWS * CELL_H, x, y);
    if (!w) return NULL;
    term_state_t *t = (term_state_t *)kmalloc(sizeof(term_state_t));
    kmemset(t, 0, sizeof(*t));
    donut_init(&t->donut);
    t->donut_on = true;
    set_status(t, "Osmium terminal - type 'help'  (spinning ASCII donut)");
    w->user = t;
    w->on_event = term_event;
    w->on_update = term_update;
    w->on_draw = term_draw;
    w->on_close = term_close;
    return w;
}
