#ifndef OSMIUM_GFX_H
#define OSMIUM_GFX_H

#include "surface.h"

#define FONT_W 8
#define FONT_H 16

void gfx_clear(surface_t *s, uint32_t color);
void gfx_put(surface_t *s, int x, int y, uint32_t color);
void gfx_fill_rect(surface_t *s, int x, int y, int w, int h, uint32_t color);
void gfx_rect(surface_t *s, int x, int y, int w, int h, uint32_t color);
void gfx_hline(surface_t *s, int x, int y, int w, uint32_t color);
void gfx_vline(surface_t *s, int x, int y, int h, uint32_t color);

/* Source-over blend of `color` at opacity `a` (0..255) onto the destination. */
void gfx_blend(surface_t *s, int x, int y, uint32_t color, uint8_t a);
void gfx_fill_rect_blend(surface_t *s, int x, int y, int w, int h,
                         uint32_t color, uint8_t a);

/* Blit `src` onto `dst` at (dx,dy), clipped to dst. */
void gfx_blit(surface_t *dst, const surface_t *src, int dx, int dy);

/* Text using the built-in 8x16 font. */
void gfx_char(surface_t *s, int x, int y, char c, uint32_t fg);
void gfx_char_bg(surface_t *s, int x, int y, char c, uint32_t fg, uint32_t bg);
void gfx_text(surface_t *s, int x, int y, const char *str, uint32_t fg);

#endif /* OSMIUM_GFX_H */
