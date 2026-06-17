#include "calendar.h"
#include "gfx.h"
#include "mem.h"
#include "clock.h"

#define CAL_BG     rgb(236, 237, 242)
#define CAL_HDR    rgb(58, 96, 170)
#define CAL_HDRTXT rgb(255, 255, 255)
#define CAL_WKHDR  rgb(110, 116, 128)
#define CAL_DAY    rgb(40, 44, 54)
#define CAL_TODAY  rgb(70, 150, 90)
#define CAL_TODTXT rgb(255, 255, 255)
#define CAL_GRID   rgb(206, 210, 220)

#define HDR_H   34
#define ARROW_W 28
#define COLS    7
#define ROWS    6

#define GRID_X  6
#define GRID_Y  (HDR_H + 24)

static const char *const MONTHS[12] = {
    "January", "February", "March",     "April",   "May",      "June",
    "July",    "August",   "September", "October", "November", "December"
};

static const char *const WEEKDAYS[COLS] = {
    "Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"
};

typedef struct {
    int view_year;
    int view_month; /* 1-12 */
} cal_state_t;

static int is_leap(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

static int days_in_month(int year, int month) {
    static const int dm[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (month == 2 && is_leap(year)) return 29;
    return dm[month - 1];
}

/* Sakamoto's algorithm: weekday of (year, month, day), 0 = Sunday. */
static int day_of_week(int year, int month, int day) {
    static const int t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    int y = year;
    if (month < 3) y -= 1;
    return (y + y / 4 - y / 100 + y / 400 + t[month - 1] + day) % 7;
}

static bool hit(const input_event_t *e, int x, int y, int w, int h) {
    return e->mx >= x && e->mx < x + w && e->my >= y && e->my < y + h;
}

static void step_month(cal_state_t *st, int delta) {
    st->view_month += delta;
    while (st->view_month > 12) { st->view_month -= 12; st->view_year += 1; }
    while (st->view_month < 1)  { st->view_month += 12; st->view_year -= 1; }
}

static void calendar_event(window_t *w, const input_event_t *ev) {
    if (ev->type != EV_MOUSE_BUTTON || ev->button != MOUSE_LEFT || !ev->pressed)
        return;
    cal_state_t *st = (cal_state_t *)w->user;
    int right = w->content_w;
    if (hit(ev, 6, 6, ARROW_W, HDR_H - 12)) { step_month(st, -1); return; }
    if (hit(ev, right - ARROW_W - 6, 6, ARROW_W, HDR_H - 12)) { step_month(st, 1); return; }
}

/* Append a positive integer to buf at *pos (no libc). */
static void put_uint(char *buf, int *pos, int v) {
    char tmp[12];
    int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v > 0) { tmp[n++] = (char)('0' + v % 10); v /= 10; }
    while (n > 0) buf[(*pos)++] = tmp[--n];
}

static void draw_centered(surface_t *s, int x, int y, int w, const char *str,
                          uint32_t fg) {
    int tw = (int)kstrlen(str) * FONT_W;
    gfx_text(s, x + (w - tw) / 2, y, str, fg);
}

static void calendar_draw(window_t *w) {
    cal_state_t *st = (cal_state_t *)w->user;
    surface_t *s = &w->content;
    int cw = s->width;
    gfx_clear(s, CAL_BG);

    /* Header bar with month name + year and navigation arrows. */
    gfx_fill_rect(s, 0, 0, cw, HDR_H, CAL_HDR);
    int ty = (HDR_H - FONT_H) / 2;
    draw_centered(s, 6, ty, ARROW_W, "<", CAL_HDRTXT);
    draw_centered(s, cw - ARROW_W - 6, ty, ARROW_W, ">", CAL_HDRTXT);

    char title[24];
    int p = 0;
    const char *mn = MONTHS[st->view_month - 1];
    for (int i = 0; mn[i] && p < 16; i++) title[p++] = mn[i];
    title[p++] = ' ';
    put_uint(title, &p, st->view_year);
    title[p] = 0;
    draw_centered(s, ARROW_W + 6, ty, cw - 2 * (ARROW_W + 6), title, CAL_HDRTXT);

    /* Weekday header row. */
    int col_w = (cw - 2 * GRID_X) / COLS;
    for (int c = 0; c < COLS; c++) {
        int x = GRID_X + c * col_w;
        draw_centered(s, x, HDR_H + 4, col_w, WEEKDAYS[c], CAL_WKHDR);
    }

    /* Day grid. */
    clock_time_t now;
    int have_now = clock_now(&now);
    int first_dow = day_of_week(st->view_year, st->view_month, 1);
    int ndays = days_in_month(st->view_year, st->view_month);
    int avail_h = s->height - GRID_Y - 4;
    int row_h = avail_h / ROWS;

    for (int day = 1; day <= ndays; day++) {
        int cell = first_dow + day - 1;
        int r = cell / COLS;
        int c = cell % COLS;
        int x = GRID_X + c * col_w;
        int y = GRID_Y + r * row_h;

        bool today = have_now && now.year == st->view_year &&
                     now.month == st->view_month && now.day == day;
        uint32_t fg = CAL_DAY;
        if (today) {
            gfx_fill_rect(s, x + 1, y + 1, col_w - 2, row_h - 2, CAL_TODAY);
            fg = CAL_TODTXT;
        }
        gfx_rect(s, x, y, col_w, row_h, CAL_GRID);

        char num[3];
        int np = 0;
        put_uint(num, &np, day);
        num[np] = 0;
        draw_centered(s, x, y + (row_h - FONT_H) / 2, col_w, num, fg);
    }
}

static void calendar_close(window_t *w) { kfree(w->user); }

window_t *calendar_window_create(int x, int y) {
    window_t *w = window_create("Calendar", 350, 300, x, y);
    if (!w) return NULL;
    cal_state_t *st = (cal_state_t *)kmalloc(sizeof(cal_state_t));
    if (!st) { window_destroy(w); return NULL; }
    kmemset(st, 0, sizeof(*st));

    clock_time_t now;
    if (clock_now(&now)) {
        st->view_year = now.year;
        st->view_month = now.month;
    } else {
        st->view_year = 2026;
        st->view_month = 1;
    }

    w->user = st;
    w->on_event = calendar_event;
    w->on_draw = calendar_draw;
    w->on_close = calendar_close;
    return w;
}
