#include "gfx.h"
#include "font8x16.h"

void gfx_clear(surface_t *s, uint32_t color) {
    for (int y = 0; y < s->height; y++) {
        uint32_t *row = s->pixels + (size_t)y * s->pitch;
        for (int x = 0; x < s->width; x++) row[x] = color;
    }
}

void gfx_put(surface_t *s, int x, int y, uint32_t color) {
    if (x < 0 || y < 0 || x >= s->width || y >= s->height) return;
    s->pixels[(size_t)y * s->pitch + x] = color;
}

void gfx_fill_rect(surface_t *s, int x, int y, int w, int h, uint32_t color) {
    int x0 = CLAMP(x, 0, s->width);
    int y0 = CLAMP(y, 0, s->height);
    int x1 = CLAMP(x + w, 0, s->width);
    int y1 = CLAMP(y + h, 0, s->height);
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = s->pixels + (size_t)yy * s->pitch;
        for (int xx = x0; xx < x1; xx++) row[xx] = color;
    }
}

void gfx_hline(surface_t *s, int x, int y, int w, uint32_t color) {
    gfx_fill_rect(s, x, y, w, 1, color);
}

void gfx_vline(surface_t *s, int x, int y, int h, uint32_t color) {
    gfx_fill_rect(s, x, y, 1, h, color);
}

void gfx_rect(surface_t *s, int x, int y, int w, int h, uint32_t color) {
    gfx_hline(s, x, y, w, color);
    gfx_hline(s, x, y + h - 1, w, color);
    gfx_vline(s, x, y, h, color);
    gfx_vline(s, x + w - 1, y, h, color);
}

void gfx_blend(surface_t *s, int x, int y, uint32_t color, uint8_t a) {
    if (x < 0 || y < 0 || x >= s->width || y >= s->height) return;
    if (a == 255) { gfx_put(s, x, y, color); return; }
    if (a == 0) return;
    uint32_t *p = &s->pixels[(size_t)y * s->pitch + x];
    uint32_t d = *p;
    uint8_t ia = 255 - a;
    uint8_t r = (rgb_r(color) * a + rgb_r(d) * ia) / 255;
    uint8_t g = (rgb_g(color) * a + rgb_g(d) * ia) / 255;
    uint8_t b = (rgb_b(color) * a + rgb_b(d) * ia) / 255;
    *p = rgb(r, g, b);
}

void gfx_fill_rect_blend(surface_t *s, int x, int y, int w, int h,
                         uint32_t color, uint8_t a) {
    int x0 = CLAMP(x, 0, s->width), y0 = CLAMP(y, 0, s->height);
    int x1 = CLAMP(x + w, 0, s->width), y1 = CLAMP(y + h, 0, s->height);
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) gfx_blend(s, xx, yy, color, a);
}

void gfx_blit(surface_t *dst, const surface_t *src, int dx, int dy) {
    int x0 = MAX(0, dx), y0 = MAX(0, dy);
    int x1 = MIN(dst->width, dx + src->width);
    int y1 = MIN(dst->height, dy + src->height);
    for (int y = y0; y < y1; y++) {
        const uint32_t *srow = src->pixels + (size_t)(y - dy) * src->pitch;
        uint32_t *drow = dst->pixels + (size_t)y * dst->pitch;
        for (int x = x0; x < x1; x++) drow[x] = srow[x - dx];
    }
}

void gfx_char_bg(surface_t *s, int x, int y, char c, uint32_t fg, uint32_t bg) {
    unsigned uc = (unsigned char)c;
    if (uc < FONT_FIRST || uc > FONT_LAST) uc = '?';
    const uint8_t *g = font8x16[uc - FONT_FIRST];
    for (int row = 0; row < FONT_H; row++) {
        uint8_t bits = g[row];
        for (int col = 0; col < FONT_W; col++) {
            uint32_t color = (bits & (0x80 >> col)) ? fg : bg;
            gfx_put(s, x + col, y + row, color);
        }
    }
}

void gfx_char(surface_t *s, int x, int y, char c, uint32_t fg) {
    unsigned uc = (unsigned char)c;
    if (uc < FONT_FIRST || uc > FONT_LAST) return;
    const uint8_t *g = font8x16[uc - FONT_FIRST];
    for (int row = 0; row < FONT_H; row++) {
        uint8_t bits = g[row];
        if (!bits) continue;
        for (int col = 0; col < FONT_W; col++)
            if (bits & (0x80 >> col)) gfx_put(s, x + col, y + row, fg);
    }
}

void gfx_text(surface_t *s, int x, int y, const char *str, uint32_t fg) {
    int cx = x;
    for (const char *p = str; *p; p++) {
        if (*p == '\n') { cx = x; y += FONT_H; continue; }
        gfx_char(s, cx, y, *p, fg);
        cx += FONT_W;
    }
}
