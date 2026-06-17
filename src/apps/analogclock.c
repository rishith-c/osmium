#include "analogclock.h"
#include "gfx.h"
#include "clock.h"

/*
 * Analog clock face. The kernel is freestanding (no libm), so sin/cos are
 * small Taylor approximations valid after range-reduction to [-PI, PI] -- the
 * same trick used by src/terminal/donut.c.
 */

#define PI    3.14159265358979323846
#define TWOPI 6.28318530717958647692

static double a_sin(double x) {
    while (x > PI)  x -= TWOPI;
    while (x < -PI) x += TWOPI;
    double x2 = x * x;
    /* 7th-order Taylor: x - x^3/6 + x^5/120 - x^7/5040 (Horner form). */
    return x * (1.0 - x2 * (1.0 / 6.0 - x2 * (1.0 / 120.0 - x2 * (1.0 / 5040.0))));
}

static double a_cos(double x) { return a_sin(x + PI / 2.0); }

#define AC_W  260
#define AC_H  280

#define C_PANEL  rgb(20, 22, 30)
#define C_FACE   rgb(36, 40, 52)
#define C_RING   rgb(150, 160, 180)
#define C_TICK   rgb(110, 120, 140)
#define C_HOUR   rgb(220, 224, 232)
#define C_MIN    rgb(180, 188, 204)
#define C_SEC    rgb(230, 90, 90)
#define C_HUB    rgb(230, 90, 90)

/* Filled circle by spans: for each row, draw a horizontal run. */
static void fill_circle(surface_t *s, int cx, int cy, int r, uint32_t color) {
    for (int dy = -r; dy <= r; dy++) {
        int dx = 0;
        /* Largest dx with dx*dx + dy*dy <= r*r. */
        while ((dx + 1) * (dx + 1) + dy * dy <= r * r) dx++;
        gfx_hline(s, cx - dx, cy + dy, 2 * dx + 1, color);
    }
}

/* Outline ring of thickness `t` (drawn as t nested circle outlines via spans). */
static void ring(surface_t *s, int cx, int cy, int r, int t, uint32_t color) {
    for (int dy = -r; dy <= r; dy++) {
        int outer = 0, inner = 0;
        while ((outer + 1) * (outer + 1) + dy * dy <= r * r) outer++;
        int ri = r - t;
        if (ri < 0) ri = 0;
        while ((inner + 1) * (inner + 1) + dy * dy <= ri * ri) inner++;
        if (dy <= -ri || dy >= ri) {
            /* Cap rows: whole span is part of the ring. */
            gfx_hline(s, cx - outer, cy + dy, 2 * outer + 1, color);
        } else {
            /* Two side bands. */
            gfx_hline(s, cx - outer, cy + dy, outer - inner, color);
            gfx_hline(s, cx + inner + 1, cy + dy, outer - inner, color);
        }
    }
}

/* Bresenham line. */
static void line(surface_t *s, int x0, int y0, int x1, int y1, uint32_t color) {
    int dx = x1 - x0, dy = y1 - y0;
    int sx = dx < 0 ? -1 : 1;
    int sy = dy < 0 ? -1 : 1;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    int err = dx - dy;
    for (;;) {
        gfx_put(s, x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 <  dx) { err += dx; y0 += sy; }
    }
}

/* Thick line: stamp the Bresenham line with a small offset cross. */
static void thick_line(surface_t *s, int x0, int y0, int x1, int y1,
                       int half, uint32_t color) {
    for (int ox = -half; ox <= half; ox++)
        for (int oy = -half; oy <= half; oy++)
            line(s, x0 + ox, y0 + oy, x1 + ox, y1 + oy, color);
}

/*
 * Hand endpoint. `frac` is 0..1 around the dial (0 = 12 o'clock, clockwise).
 * Screen angle: up is -90deg, +x is right. theta = frac*2PI maps to a point at
 * (cx + len*sin(theta), cy - len*cos(theta)).
 */
static void hand(surface_t *s, int cx, int cy, double frac, int len,
                 int half, uint32_t color) {
    double theta = frac * TWOPI;
    int ex = cx + (int)(len * a_sin(theta));
    int ey = cy - (int)(len * a_cos(theta));
    if (half > 0) thick_line(s, cx, cy, ex, ey, half, color);
    else          line(s, cx, cy, ex, ey, color);
}

static void analogclock_draw(window_t *w) {
    surface_t *s = &w->content;
    gfx_clear(s, C_PANEL);

    int cx = s->width / 2;
    int cy = s->height / 2;
    int r = (s->width < s->height ? s->width : s->height) / 2 - 12;
    if (r < 8) r = 8;

    /* Face + outline ring. */
    fill_circle(s, cx, cy, r, C_FACE);
    ring(s, cx, cy, r, 3, C_RING);

    /* 12 hour tick marks around the rim. */
    for (int i = 0; i < 12; i++) {
        double theta = (i / 12.0) * TWOPI;
        double c = a_cos(theta), sn = a_sin(theta);
        int r1 = r - 6, r2 = r - 14;
        int x1 = cx + (int)(r1 * sn), y1 = cy - (int)(r1 * c);
        int x2 = cx + (int)(r2 * sn), y2 = cy - (int)(r2 * c);
        thick_line(s, x1, y1, x2, y2, 1, C_TICK);
    }

    /* Read the time each frame so the second hand visibly ticks. */
    clock_time_t t;
    int hour = 0, min = 0, sec = 0;
    if (clock_now(&t)) {
        hour = t.hour;
        min = t.min;
        sec = t.sec;
    }

    /* Fractions around the dial (0 = 12 o'clock, clockwise). */
    double sec_f  = sec / 60.0;
    double min_f  = (min + sec_f) / 60.0;
    double hour_f = ((hour % 12) + min_f) / 12.0;

    /* Hour hand: short + thick. Minute: longer. Second: thin + red. */
    hand(s, cx, cy, hour_f, (int)(r * 0.50), 2, C_HOUR);
    hand(s, cx, cy, min_f,  (int)(r * 0.72), 1, C_MIN);
    hand(s, cx, cy, sec_f,  (int)(r * 0.82), 0, C_SEC);

    /* Center hub. */
    fill_circle(s, cx, cy, 4, C_HUB);
}

window_t *analogclock_window_create(int x, int y) {
    window_t *w = window_create("Analog", AC_W, AC_H, x, y);
    if (!w) return NULL;
    w->on_draw = analogclock_draw;
    return w;
}
