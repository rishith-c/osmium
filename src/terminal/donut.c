#include "donut.h"

/*
 * Rotating-torus ("donut") renderer. Classic method: sweep two angles over a
 * torus, rotate by the running animation angles, perspective-project to the
 * character grid, z-buffer, and shade by the surface normal . light direction.
 *
 * The kernel is freestanding (no libm), so sin/cos are small Taylor
 * approximations valid after range-reduction to [-PI, PI].
 */

#define PI    3.14159265358979323846
#define TWOPI 6.28318530717958647692

static double k_sin(double x) {
    while (x > PI)  x -= TWOPI;
    while (x < -PI) x += TWOPI;
    double x2 = x * x;
    /* 7th-order Taylor: x - x^3/6 + x^5/120 - x^7/5040 (Horner form) */
    return x * (1.0 - x2 * (1.0 / 6.0 - x2 * (1.0 / 120.0 - x2 * (1.0 / 5040.0))));
}

static double k_cos(double x) { return k_sin(x + PI / 2.0); }

#define MAX_DCOLS 160
#define MAX_DROWS 90

static float g_zbuf[MAX_DCOLS * MAX_DROWS];

void donut_init(donut_t *d) {
    d->A = 0.0;
    d->B = 0.0;
    d->speed = 1.0;
}

void donut_step(donut_t *d, double dt) {
    d->A += 1.2 * d->speed * dt;
    d->B += 0.7 * d->speed * dt;
    if (d->A > TWOPI) d->A -= TWOPI;
    if (d->B > TWOPI) d->B -= TWOPI;
}

void donut_render(const donut_t *d, char *grid, int cols, int rows) {
    static const char ramp[] = ".,-~:;=!*#$@";

    if (cols > MAX_DCOLS) cols = MAX_DCOLS;
    if (rows > MAX_DROWS) rows = MAX_DROWS;

    for (int i = 0; i < cols * rows; i++) { grid[i] = ' '; g_zbuf[i] = 0.0f; }

    const double R1 = 1.0, R2 = 2.0, K2 = 5.0;
    /* Horizontal scale to fill the grid; vertical halved for 1:2 cell aspect. */
    double K1 = cols * K2 * 3.0 / (8.0 * (R1 + R2));

    double cosA = k_cos(d->A), sinA = k_sin(d->A);
    double cosB = k_cos(d->B), sinB = k_sin(d->B);

    for (double theta = 0.0; theta < TWOPI; theta += 0.07) {
        double ct = k_cos(theta), st = k_sin(theta);
        for (double phi = 0.0; phi < TWOPI; phi += 0.02) {
            double cp = k_cos(phi), sp = k_sin(phi);

            double circlex = R2 + R1 * ct;
            double circley = R1 * st;

            double x = circlex * (cosB * cp + sinA * sinB * sp) - circley * cosA * sinB;
            double y = circlex * (sinB * cp - sinA * cosB * sp) + circley * cosA * cosB;
            double z = K2 + cosA * circlex * sp + circley * sinA;
            double ooz = 1.0 / z;

            int xp = (int)(cols / 2.0 + K1 * ooz * x);
            int yp = (int)(rows / 2.0 - K1 * 0.5 * ooz * y);

            double L = cp * ct * sinB - cosA * ct * sp - sinA * st +
                       cosB * (cosA * st - ct * sinA * sp);
            if (L > 0.0 && xp >= 0 && xp < cols && yp >= 0 && yp < rows) {
                int idx = yp * cols + xp;
                if ((float)ooz > g_zbuf[idx]) {
                    g_zbuf[idx] = (float)ooz;
                    int li = (int)(L * 8.0);
                    if (li < 0) li = 0;
                    if (li > 11) li = 11;
                    grid[idx] = ramp[li];
                }
            }
        }
    }
}
