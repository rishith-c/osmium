#ifndef OSMIUM_SURFACE_H
#define OSMIUM_SURFACE_H

#include "types.h"

/*
 * A surface is a 32-bit XRGB8888 pixel buffer: 0x00RRGGBB.
 * `pitch` is the number of uint32_t pixels per row (>= width), which lets a
 * surface alias a sub-rectangle of a larger buffer or a framebuffer whose
 * scanline stride differs from its visible width.
 */
typedef struct {
    uint32_t *pixels;
    int       width;
    int       height;
    int       pitch; /* pixels per row */
} surface_t;

static inline uint32_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

/* Compile-time constant variant for static initializers. */
#define RGB(r, g, b) (((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))

/* Channel extraction used by the alpha blend path. */
static inline uint8_t rgb_r(uint32_t c) { return (uint8_t)(c >> 16); }
static inline uint8_t rgb_g(uint32_t c) { return (uint8_t)(c >> 8); }
static inline uint8_t rgb_b(uint32_t c) { return (uint8_t)(c); }

#endif /* OSMIUM_SURFACE_H */
