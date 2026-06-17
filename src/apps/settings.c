#include "settings.h"
#include "gfx.h"
#include "mem.h"
#include "theme.h"

osmium_settings_t g_settings = { 0, 1.0, true };

const uint32_t settings_bg_palette[SETTINGS_BG_COUNT] = {
    RGB(32, 40, 72),   /* deep blue   */
    RGB(26, 26, 32),   /* charcoal    */
    RGB(20, 62, 56),   /* teal        */
    RGB(58, 32, 60),   /* plum        */
    RGB(70, 52, 30),   /* warm brown  */
};

#define ST_BG    rgb(236, 237, 242)
#define ST_LABEL rgb(40, 44, 54)
#define ST_BTN   rgb(210, 214, 224)
#define ST_BTNBD rgb(150, 156, 168)

#define SW_X 16
#define SW_Y 40
#define SW_W 50
#define SW_H 40
#define SW_GAP 8

#define SP_Y 140
#define CK_Y 226

static bool hit(const input_event_t *e, int x, int y, int w, int h) {
    return e->mx >= x && e->mx < x + w && e->my >= y && e->my < y + h;
}

#define TH_Y 282
static void theme_btn_rect(int i, int *x, int *y, int *w, int *h) {
    *w = 150; *h = 26;
    *x = SW_X + (i % 2) * 158;
    *y = TH_Y + (i / 2) * 30;
}

static void settings_event(window_t *w, const input_event_t *ev) {
    (void)w;
    if (ev->type != EV_MOUSE_BUTTON || ev->button != MOUSE_LEFT || !ev->pressed)
        return;

    for (int i = 0; i < SETTINGS_BG_COUNT; i++) {
        int x = SW_X + i * (SW_W + SW_GAP);
        if (hit(ev, x, SW_Y, SW_W, SW_H)) { g_settings.bg_index = i; return; }
    }
    if (hit(ev, SW_X, SP_Y, 40, 28)) {
        g_settings.donut_speed /= 1.3;
        if (g_settings.donut_speed < 0.1) g_settings.donut_speed = 0.1;
        return;
    }
    if (hit(ev, SW_X + 150, SP_Y, 40, 28)) {
        g_settings.donut_speed *= 1.3;
        if (g_settings.donut_speed > 8.0) g_settings.donut_speed = 8.0;
        return;
    }
    if (hit(ev, SW_X, CK_Y, 70, 28)) {
        g_settings.show_clock = !g_settings.show_clock;
        return;
    }
    for (int i = 0; i < THEME_COUNT; i++) {
        int x, y, bw, bh; theme_btn_rect(i, &x, &y, &bw, &bh);
        if (hit(ev, x, y, bw, bh)) { g_theme_index = i; return; }
    }
}

static void draw_button(surface_t *s, int x, int y, int w, int h, const char *label) {
    gfx_fill_rect(s, x, y, w, h, ST_BTN);
    gfx_rect(s, x, y, w, h, ST_BTNBD);
    int tw = (int)kstrlen(label) * FONT_W;
    gfx_text(s, x + (w - tw) / 2, y + (h - FONT_H) / 2, label, ST_LABEL);
}

static void settings_draw(window_t *w) {
    surface_t *s = &w->content;
    gfx_clear(s, ST_BG);

    gfx_text(s, SW_X, 16, "Background", ST_LABEL);
    for (int i = 0; i < SETTINGS_BG_COUNT; i++) {
        int x = SW_X + i * (SW_W + SW_GAP);
        gfx_fill_rect(s, x, SW_Y, SW_W, SW_H, settings_bg_palette[i]);
        uint32_t bd = (i == g_settings.bg_index) ? rgb(255, 255, 255) : rgb(120, 124, 134);
        gfx_rect(s, x, SW_Y, SW_W, SW_H, bd);
        if (i == g_settings.bg_index) gfx_rect(s, x + 1, SW_Y + 1, SW_W - 2, SW_H - 2, bd);
    }

    gfx_text(s, SW_X, SP_Y - 24, "Donut speed", ST_LABEL);
    draw_button(s, SW_X, SP_Y, 40, 28, "-");
    draw_button(s, SW_X + 150, SP_Y, 40, 28, "+");
    /* format speed as N.Nx */
    double v = g_settings.donut_speed;
    int ip = (int)v;
    int fp = (int)((v - ip) * 10.0 + 0.5);
    if (fp >= 10) { fp = 0; ip += 1; }
    char buf[8] = { (char)('0' + ip), '.', (char)('0' + fp), 'x', 0 };
    gfx_text(s, SW_X + 64, SP_Y + (28 - FONT_H) / 2, buf, ST_LABEL);

    gfx_text(s, SW_X, CK_Y - 24, "Taskbar clock", ST_LABEL);
    draw_button(s, SW_X, CK_Y, 70, 28, g_settings.show_clock ? "ON" : "OFF");

    gfx_text(s, SW_X, TH_Y - 18, "Theme", ST_LABEL);
    for (int i = 0; i < THEME_COUNT; i++) {
        int x, y, bw, bh; theme_btn_rect(i, &x, &y, &bw, &bh);
        gfx_fill_rect(s, x, y, bw, bh, ST_BTN);
        gfx_fill_rect(s, x + 5, y + 5, 16, bh - 10, theme_table[i].title_focus); /* swatch */
        gfx_text(s, x + 28, y + (bh - FONT_H) / 2, theme_table[i].name, ST_LABEL);
        uint32_t bd = (i == g_theme_index) ? rgb(40, 90, 170) : ST_BTNBD;
        gfx_rect(s, x, y, bw, bh, bd);
        if (i == g_theme_index) gfx_rect(s, x + 1, y + 1, bw - 2, bh - 2, bd);
    }
}

window_t *settings_window_create(int x, int y) {
    window_t *w = window_create("Settings", 340, 350, x, y);
    if (!w) return NULL;
    w->on_event = settings_event;
    w->on_draw = settings_draw;
    return w;
}
