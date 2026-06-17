#include "clockapp.h"
#include "gfx.h"
#include "clock.h"

#define C_BG   rgb(16, 18, 24)
#define C_ON   rgb(80, 220, 130)
#define C_OFF  rgb(34, 40, 48)
#define C_TEXT rgb(150, 160, 180)

/* Digit geometry (7-segment). */
#define DIG_W 36
#define DIG_H 60
#define SEG_T 8     /* segment thickness */
#define DIG_GAP 6   /* gap between adjacent digits */
#define COLON_W 16  /* width reserved for a colon */

/* Segment bitmask per labelled segment a,b,c,d,e,f,g (bit 0..6). */
static const unsigned char DIGIT_SEGS[10] = {
    0x3F, /* 0: a b c d e f   */
    0x06, /* 1:   b c         */
    0x5B, /* 2: a b   d e   g */
    0x4F, /* 3: a b c d     g */
    0x66, /* 4:   b c     f g */
    0x6D, /* 5: a   c d   f g */
    0x7D, /* 6: a   c d e f g */
    0x07, /* 7: a b c         */
    0x7F, /* 8: a b c d e f g */
    0x6F, /* 9: a b c d   f g */
};

/* Draw one segment rectangle, bright if on else dim. */
static void seg(surface_t *s, int x, int y, int w, int h, int on) {
    gfx_fill_rect(s, x, y, w, h, on ? C_ON : C_OFF);
}

/* Render a single 7-segment digit at top-left (ox, oy). */
static void draw_digit(surface_t *s, int ox, int oy, int value) {
    unsigned char m = (value >= 0 && value <= 9) ? DIGIT_SEGS[value] : 0;
    int t = SEG_T;
    int innerW = DIG_W - 2 * t;   /* horizontal segment length */
    int halfH = (DIG_H - 3 * t) / 2; /* vertical segment length */

    /* a: top */          seg(s, ox + t,         oy,                 innerW, t,     m & 0x01);
    /* f: top-left */     seg(s, ox,             oy + t,             t,      halfH, m & 0x20);
    /* b: top-right */    seg(s, ox + DIG_W - t, oy + t,             t,      halfH, m & 0x02);
    /* g: middle */       seg(s, ox + t,         oy + t + halfH,     innerW, t,     m & 0x40);
    /* e: bottom-left */  seg(s, ox,             oy + 2 * t + halfH, t,      halfH, m & 0x10);
    /* c: bottom-right */ seg(s, ox + DIG_W - t, oy + 2 * t + halfH, t,      halfH, m & 0x04);
    /* d: bottom */       seg(s, ox + t,         oy + DIG_H - t,     innerW, t,     m & 0x08);
}

/* Two stacked square dots centred in a COLON_W slot. */
static void draw_colon(surface_t *s, int ox, int oy) {
    int d = SEG_T;
    int x = ox + (COLON_W - d) / 2;
    int y1 = oy + DIG_H / 3 - d / 2;
    int y2 = oy + (2 * DIG_H) / 3 - d / 2;
    gfx_fill_rect(s, x, y1, d, d, C_ON);
    gfx_fill_rect(s, x, y2, d, d, C_ON);
}

/* Draw a two-digit field (00..99) at ox; returns x after the field. */
static int draw_pair(surface_t *s, int ox, int oy, int value) {
    draw_digit(s, ox, oy, value / 10);
    ox += DIG_W + DIG_GAP;
    draw_digit(s, ox, oy, value % 10);
    ox += DIG_W;
    return ox;
}

/* Append a zero-padded number of `digits` width into buf at *pos. */
static void put_num(char *buf, int *pos, int value, int digits) {
    char tmp[8];
    int n = 0;
    if (value < 0) value = 0;
    do { tmp[n++] = (char)('0' + value % 10); value /= 10; } while (value && n < 8);
    while (n < digits) tmp[n++] = '0';
    while (n > 0) buf[(*pos)++] = tmp[--n];
}

static void clockapp_draw(window_t *w) {
    surface_t *s = &w->content;
    gfx_clear(s, C_BG);

    clock_time_t t;
    int have = clock_now(&t);

    /* Total drawn width: 6 digits + 3 in-pair gaps + 2 colon slots. */
    int total = 6 * DIG_W + 3 * DIG_GAP + 2 * COLON_W;
    int ox = (s->width - total) / 2;
    int oy = 28;

    if (have) {
        ox = draw_pair(s, ox, oy, t.hour);
        draw_colon(s, ox, oy); ox += COLON_W;
        ox = draw_pair(s, ox, oy, t.min);
        draw_colon(s, ox, oy); ox += COLON_W;
        ox = draw_pair(s, ox, oy, t.sec);

        /* Date YYYY-MM-DD below the digits. */
        char date[16];
        int p = 0;
        put_num(date, &p, t.year, 4);
        date[p++] = '-';
        put_num(date, &p, t.month, 2);
        date[p++] = '-';
        put_num(date, &p, t.day, 2);
        date[p] = 0;

        int dw = p * FONT_W;
        gfx_text(s, (s->width - dw) / 2, oy + DIG_H + 16, date, C_TEXT);
    } else {
        const char *msg = "--:--:--";
        int mw = 8 * FONT_W;
        gfx_text(s, (s->width - mw) / 2, oy + (DIG_H - FONT_H) / 2, msg, C_TEXT);
    }
}

window_t *clockapp_window_create(int x, int y) {
    window_t *w = window_create("Clock", 300, 200, x, y);
    if (!w) return NULL;
    w->on_draw = clockapp_draw;
    return w;
}
