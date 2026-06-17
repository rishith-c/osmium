#ifndef OSMIUM_DONUT_H
#define OSMIUM_DONUT_H

typedef struct {
    double A;     /* rotation about X */
    double B;     /* rotation about Z */
    double speed; /* angular velocity multiplier */
} donut_t;

void donut_init(donut_t *d);
void donut_step(donut_t *d, double dt);

/* Render an ASCII torus into a cols*rows row-major grid (spaces = empty). */
void donut_render(const donut_t *d, char *grid, int cols, int rows);

#endif /* OSMIUM_DONUT_H */
