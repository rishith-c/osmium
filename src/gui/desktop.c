#include "desktop.h"
#include "gfx.h"
#include "compositor.h"
#include "cursor.h"
#include "clock.h"
#include "mem.h"
#include "terminal.h"
#include "filemanager.h"
#include "settings.h"
#include "notes.h"
#include "pyapp.h"
#include "calculator.h"
#include "browser.h"
#include "clockapp.h"
#include "sysmon.h"
#include "paint.h"
#include "minesweeper.h"
#include "calendar.h"
#include "game2048.h"
#include "snake.h"
#include "tetris.h"
#include "life.h"
#include "pong.h"
#include "taskman.h"
#include "stopwatch.h"
#include "reversi.h"
#include "connect4.h"
#include "piano.h"
#include "breakout.h"
#include "memory.h"
#include "sudoku.h"
#include "tictactoe.h"
#include "mandelbrot.h"
#include "analogclock.h"
#include "converter.h"
#include "theme.h"
#include "vfs.h"
#include "storage.h"
#include "launcher.h"

#define TASKBAR_H   34
/* chrome colors come from the active theme (Settings -> Theme) */
#define TASKBAR_BG  (theme()->taskbar_bg)
#define TASKBAR_TOP (theme()->taskbar_top)
#define BTN_BG      (theme()->btn_bg)
#define BTN_HOVER   (theme()->btn_hover)
#define BTN_TEXT    (theme()->btn_text)
#define MENU_BG     (theme()->menu_bg)
#define MENU_HOVER  (theme()->menu_hover)

#define START_W 70
#define TBW     112    /* open-window button width */
#define TBGAP   5
#define MENU_W  168
#define ITEM_H  26
#define SAVER_IDLE 15.0   /* seconds of inactivity before the screensaver kicks in */

static int    g_w, g_h;
static int    g_cursor_x, g_cursor_y;
static double g_uptime;
static double g_idle;     /* seconds since last input (drives the screensaver) */
static bool   g_menu_open;
static char   g_filter[32];   /* Start-menu search text */
static int    g_filterlen;
static bool   g_ctx_open;     /* right-click desktop context menu */
static int    g_ctx_x, g_ctx_y;
static bool   g_alt_held;     /* for Alt+Tab window switching */
static bool   g_clock_popup;  /* taskbar clock/calendar popup */
static bool   g_notif_open;   /* notification center panel */
static bool   g_locked;       /* lock screen (manual) */

/* transient notifications (toasts) + a small history for the notification center */
#define MAX_TOASTS 4
#define NOTIF_HIST 8
typedef struct { char msg[64]; double expire; } toast_t;
static toast_t g_toasts[MAX_TOASTS];
static int     g_ntoast;
static char    g_notif[NOTIF_HIST][64];   /* newest at index g_notif_n-1 */
static int     g_notif_n;

void notify(const char *msg) {
    if (g_ntoast >= MAX_TOASTS) {
        for (int i = 0; i < MAX_TOASTS - 1; i++) g_toasts[i] = g_toasts[i + 1];
        g_ntoast = MAX_TOASTS - 1;
    }
    toast_t *t = &g_toasts[g_ntoast++];
    int i = 0; for (; msg[i] && i < 63; i++) t->msg[i] = msg[i]; t->msg[i] = 0;
    t->expire = g_uptime + 3.0;

    if (g_notif_n >= NOTIF_HIST) {           /* keep a rolling history */
        for (int k = 0; k < NOTIF_HIST - 1; k++) kmemcpy(g_notif[k], g_notif[k + 1], 64);
        g_notif_n = NOTIF_HIST - 1;
    }
    int j = 0; for (; msg[j] && j < 63; j++) g_notif[g_notif_n][j] = msg[j]; g_notif[g_notif_n][j] = 0;
    g_notif_n++;
}

typedef struct {
    const char *label;
    window_t *(*create)(int, int);
} app_entry_t;

static const app_entry_t g_apps[] = {
    { "Terminal",   terminal_window_create },
    { "Files",      filemanager_window_create },
    { "Browser",    browser_window_create },
    { "Notes",      notes_window_create },
    { "Python",     pyapp_window_create },
    { "Calculator", calculator_window_create },
    { "Paint",      paint_window_create },
    { "Clock",      clockapp_window_create },
    { "System",     sysmon_window_create },
    { "Mines",      minesweeper_window_create },
    { "Calendar",   calendar_window_create },
    { "2048",       game2048_window_create },
    { "Snake",      snake_window_create },
    { "Tetris",     tetris_window_create },
    { "Life",       life_window_create },
    { "Pong",       pong_window_create },
    { "Tasks",      taskman_window_create },
    { "Stopwatch",  stopwatch_window_create },
    { "Reversi",    reversi_window_create },
    { "Connect4",   connect4_window_create },
    { "Piano",      piano_window_create },
    { "Breakout",   breakout_window_create },
    { "Memory",     memory_window_create },
    { "Sudoku",     sudoku_window_create },
    { "TicTacToe",  tictactoe_window_create },
    { "Mandelbrot", mandelbrot_window_create },
    { "Analog",     analogclock_window_create },
    { "Converter",  converter_window_create },
    { "Settings",   settings_window_create },
};
#define APP_COUNT ((int)ARRAY_LEN(g_apps))

static window_t *find_window(const char *title) {
    for (int i = 0; i < comp_count(); i++) {
        window_t *w = comp_at(i);
        if (kstrcmp(w->title, title) == 0) return w;
    }
    return NULL;
}

/* open a file in the matching app, loaded with that file */
void open_file(vnode_t *f) {
    if (!f || f->is_dir) return;
    int cascade = comp_count() * 28;
    int x = 70 + (cascade % 300), y = 50 + (cascade % 220);
    /* extension after the last '.' */
    const char *ext = "";
    for (const char *p = f->name; *p; p++) if (*p == '.') ext = p + 1;
    window_t *w;
    if (kstrcmp(ext, "py") == 0) w = pyapp_open_file(x, y, f);
    else                          w = notes_open_file(x, y, f);
    if (w) comp_add(w);
}

static void launch_app(int i) {
    window_t *existing = find_window(g_apps[i].label);
    if (existing) { comp_raise(existing); return; }
    int cascade = comp_count() * 28;
    int x = 60 + (cascade % 320), y = 50 + (cascade % 240);
    window_t *w = g_apps[i].create(x, y);
    if (w) comp_add(w);
}

static void launch_by_label(const char *label) {
    for (int i = 0; i < APP_COUNT; i++)
        if (kstrcmp(g_apps[i].label, label) == 0) { launch_app(i); return; }
}

/* clickable shortcuts on the wallpaper */
static const char *const g_icon_labels[] = {
    "Terminal", "Files", "Browser", "Notes", "Python", "Calculator", "Paint", "Settings"
};
#define ICON_COUNT ((int)ARRAY_LEN(g_icon_labels))
static void icon_rect(int i, int *x, int *y, int *w, int *h) {
    int col = i % 2, row = i / 2;
    *x = 16 + col * 82; *y = 58 + row * 84; *w = 74; *h = 74;
}

/* right-click desktop context menu (NULL app => start screensaver) */
static const struct { const char *label; const char *app; } g_ctx_items[] = {
    { "Terminal", "Terminal" }, { "Files", "Files" }, { "Browser", "Browser" },
    { "Settings", "Settings" }, { "Start screensaver", 0 }, { "Lock screen", 0 },
};
#define CTX_COUNT ((int)ARRAY_LEN(g_ctx_items))
#define CTX_W 156
#define CTX_ITEM_H 22
static void ctx_rect(int *x, int *y, int *w, int *h) {
    *w = CTX_W; *h = CTX_COUNT * CTX_ITEM_H + 6;
    *x = g_ctx_x; *y = g_ctx_y;
    if (*x + *w > g_w) *x = g_w - *w - 2;
    if (*y + *h > g_h - TASKBAR_H) *y = g_h - TASKBAR_H - *h - 2;
    if (*x < 0) *x = 0;
    if (*y < 0) *y = 0;
}
static void ctx_item_rect(int i, int *x, int *y, int *w, int *h) {
    int bx, by, bw, bh; ctx_rect(&bx, &by, &bw, &bh);
    *x = bx + 3; *y = by + 3 + i * CTX_ITEM_H; *w = bw - 6; *h = CTX_ITEM_H;
}

/* ---- taskbar / menu geometry ---- */
static void start_rect(int *x, int *y, int *w, int *h) {
    *x = 6; *y = g_h - TASKBAR_H + 4; *w = START_W; *h = TASKBAR_H - 8;
}
#define WS_BTN  22
#define WS_AREA (WORKSPACES * (WS_BTN + 2) + 8)   /* switcher block after Apps */
static void ws_btn_rect(int j, int *x, int *y, int *w, int *h) {
    *x = 6 + START_W + 8 + j * (WS_BTN + 2);
    *y = g_h - TASKBAR_H + 4; *w = WS_BTN; *h = TASKBAR_H - 8;
}
static void taskbtn_rect(int k, int *x, int *y, int *w, int *h) {
    *x = 6 + START_W + 8 + WS_AREA + k * (TBW + TBGAP);
    *y = g_h - TASKBAR_H + 4; *w = TBW; *h = TASKBAR_H - 8;
}
static void clock_rect(int *x, int *y, int *w, int *h) {   /* clickable clock area */
    *x = g_w - 170; *y = g_h - TASKBAR_H; *w = 170; *h = TASKBAR_H;
}
static void bell_rect(int *x, int *y, int *w, int *h) {    /* notification-center button */
    *x = g_w - 196; *y = g_h - TASKBAR_H + 4; *w = 22; *h = TASKBAR_H - 8;
}
static void unlock_rect(int *x, int *y, int *w, int *h) {  /* lock-screen Unlock button */
    *w = 120; *h = 30; *x = (g_w - *w) / 2; *y = g_h / 2 + 44;
}
static void showdesk_rect(int *x, int *y, int *w, int *h) {  /* minimize-all button */
    *x = g_w - 222; *y = g_h - TASKBAR_H + 4; *w = 22; *h = TASKBAR_H - 8;
}
static int  notif_rows(void) { return g_notif_n ? g_notif_n : 1; }
static void notif_panel(int *x, int *y, int *w, int *h) {
    *w = 244; *h = 24 + notif_rows() * 18 + 26;
    *x = g_w - *w - 6; *y = (g_h - TASKBAR_H) - *h - 4;
}
static void notif_clear_rect(int *x, int *y, int *w, int *h) {
    int px, py, pw, ph; notif_panel(&px, &py, &pw, &ph);
    *w = 56; *h = 18; *x = px + pw - *w - 6; *y = py + ph - *h - 4;
}
static bool inrect(int px, int py, int x, int y, int w, int h) {
    return px >= x && py >= y && px < x + w && py < y + h;
}

/* ---- Start-menu search: filter the app list by typed text ---- */
#define SEARCH_H 24
static char lc(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
static bool label_matches(const char *label) {        /* case-insensitive substring */
    if (g_filterlen == 0) return true;
    for (int i = 0; label[i]; i++) {
        int j = 0;
        while (g_filter[j] && lc(label[i + j]) == lc(g_filter[j])) j++;
        if (!g_filter[j]) return true;                 /* whole filter matched */
        if (!label[i + j]) break;                      /* ran off the label */
    }
    return false;
}
static int filtered_apps(int *out) {
    int n = 0;
    for (int i = 0; i < APP_COUNT; i++)
        if (label_matches(g_apps[i].label)) out[n++] = i;
    return n;
}
/* two-column grid, sized to the filtered count, with a search header on top */
static int menu_rows_n(int n) { return n > 0 ? (n + 1) / 2 : 1; }
static int menu_height_n(int n) { return SEARCH_H + menu_rows_n(n) * ITEM_H + 8; }
static void menu_slot_rect(int slot, int n, int *x, int *y, int *w, int *h) {
    int col = slot % 2, row = slot / 2;
    *w = MENU_W; *h = ITEM_H;
    *x = 6 + col * MENU_W;
    *y = (g_h - TASKBAR_H) - menu_height_n(n) + 4 + SEARCH_H + row * ITEM_H;
}

void desktop_init(int screen_w, int screen_h) {
    g_w = screen_w;
    g_h = screen_h;
    g_cursor_x = screen_w / 2;
    g_cursor_y = screen_h / 2;
    g_uptime = 0;
    g_idle = 0;
    g_menu_open = false;
    g_ctx_open = false;
    g_alt_held = false;
    g_clock_popup = false;
    g_notif_open = false;
    g_notif_n = 0;
    g_locked = false;

    g_settings.bg_index = 0;
    g_settings.donut_speed = 1.0;
    g_settings.show_clock = true;

    vfs_init();
    storage_load_vfs();   /* restore saved files from disk (if any) */
    settings_load_conf(); /* apply persisted theme / wallpaper / etc. */

    comp_init();
    comp_set_workarea(g_w, g_h - TASKBAR_H);   /* set before any input (snapping) */
    launch_app(0); /* Terminal up front: the donut greets you on boot */
    notify("Welcome to Osmium OS " OS_VERSION);
}

void desktop_handle_event(const input_event_t *ev) {
    if (ev->type == EV_MOUSE_MOVE || ev->type == EV_MOUSE_BUTTON) {
        g_cursor_x = ev->mx;
        g_cursor_y = ev->my;
    }
    if (g_locked) {                      /* locked: only the Unlock button responds */
        if (ev->type == EV_MOUSE_BUTTON && ev->button == MOUSE_LEFT && ev->pressed) {
            int x, y, w, h; unlock_rect(&x, &y, &w, &h);
            if (inrect(ev->mx, ev->my, x, y, w, h)) g_locked = false;
        }
        return;
    }
    bool was_saver = g_idle > SAVER_IDLE;
    g_idle = 0;                          /* any input wakes the screensaver */
    if (was_saver) return;               /* the waking event only dismisses the saver */

    /* Alt+Tab cycles window focus */
    if (ev->type == EV_KEY_DOWN && ev->key == KEY_ALT) { g_alt_held = true; return; }
    if (ev->type == EV_KEY_UP   && ev->key == KEY_ALT) { g_alt_held = false; return; }
    if (ev->type == EV_KEY_DOWN && ev->key == KEY_TAB && g_alt_held) { comp_cycle_focus(); return; }
    if (ev->type == EV_KEY_DOWN && g_alt_held && ev->ch >= '1' && ev->ch < '1' + WORKSPACES) {
        window_t *f = comp_focused();              /* Alt+N: send focused window to desktop N */
        if (f) { comp_send_to_workspace(f, ev->ch - '1'); comp_set_workspace(ev->ch - '1'); notify("Sent to desktop"); }
        return;
    }

    if (ev->type == EV_KEY_DOWN && ev->key >= KEY_F1 && ev->key <= KEY_F7) {
        int idx = ev->key - KEY_F1;
        if (idx < APP_COUNT) launch_app(idx);
        return;
    }

    /* while the Start menu is open, keys drive the search box */
    if (g_menu_open && ev->type == EV_KEY_DOWN) {
        if (ev->key == KEY_ESC) { g_menu_open = false; return; }
        if (ev->key == KEY_ENTER) {
            int f[APP_COUNT]; int n = filtered_apps(f);
            if (n > 0) launch_app(f[0]);
            g_menu_open = false; return;
        }
        if (ev->key == KEY_BACKSPACE) { if (g_filterlen) g_filter[--g_filterlen] = 0; return; }
        if (ev->ch >= 32 && ev->ch < 127 && g_filterlen < 31) {
            g_filter[g_filterlen++] = ev->ch; g_filter[g_filterlen] = 0;
        }
        return;
    }

    /* right-click anywhere opens the desktop context menu at the cursor */
    if (ev->type == EV_MOUSE_BUTTON && ev->button == MOUSE_RIGHT && ev->pressed) {
        g_ctx_open = true; g_ctx_x = ev->mx; g_ctx_y = ev->my; g_menu_open = false; g_clock_popup = false;
        return;
    }

    if (ev->type == EV_MOUSE_BUTTON && ev->button == MOUSE_LEFT && ev->pressed) {
        int x, y, w, h;
        clock_rect(&x, &y, &w, &h);             /* click the clock -> toggle the popup */
        if (g_settings.show_clock && inrect(ev->mx, ev->my, x, y, w, h)) {
            g_clock_popup = !g_clock_popup; g_menu_open = false; g_ctx_open = false; g_notif_open = false; return;
        }
        showdesk_rect(&x, &y, &w, &h);          /* click -> minimize all / restore */
        if (inrect(ev->mx, ev->my, x, y, w, h)) { comp_toggle_show_desktop(); return; }
        bell_rect(&x, &y, &w, &h);              /* click the bell -> notification center */
        if (inrect(ev->mx, ev->my, x, y, w, h)) {
            g_notif_open = !g_notif_open; g_menu_open = false; g_ctx_open = false; g_clock_popup = false; return;
        }
        if (g_notif_open) {
            notif_clear_rect(&x, &y, &w, &h);
            if (inrect(ev->mx, ev->my, x, y, w, h)) { g_notif_n = 0; return; }
            g_notif_open = false;               /* any other click closes the panel */
        }
        if (g_clock_popup) g_clock_popup = false;   /* any other click dismisses it */
        if (g_ctx_open) {                       /* a context menu is up: it gets the click */
            for (int i = 0; i < CTX_COUNT; i++) {
                ctx_item_rect(i, &x, &y, &w, &h);
                if (inrect(ev->mx, ev->my, x, y, w, h)) {
                    if (g_ctx_items[i].app) launch_by_label(g_ctx_items[i].app);
                    else if (kstrcmp(g_ctx_items[i].label, "Lock screen") == 0) g_locked = true;
                    else g_idle = SAVER_IDLE + 1.0;   /* start the screensaver */
                    g_ctx_open = false; return;
                }
            }
            g_ctx_open = false; return;         /* click-away closes it */
        }
        start_rect(&x, &y, &w, &h);
        if (inrect(ev->mx, ev->my, x, y, w, h)) {
            g_menu_open = !g_menu_open;
            if (g_menu_open) { g_filterlen = 0; g_filter[0] = 0; }   /* fresh search */
            return;
        }

        if (g_menu_open) {
            int f[APP_COUNT]; int n = filtered_apps(f);
            for (int s = 0; s < n; s++) {
                menu_slot_rect(s, n, &x, &y, &w, &h);
                if (inrect(ev->mx, ev->my, x, y, w, h)) { launch_app(f[s]); g_menu_open = false; return; }
            }
            g_menu_open = false;   /* click-away closes the menu */
            return;
        }

        if (ev->my >= g_h - TASKBAR_H) {
            for (int j = 0; j < WORKSPACES; j++) {     /* workspace switcher */
                ws_btn_rect(j, &x, &y, &w, &h);
                if (inrect(ev->mx, ev->my, x, y, w, h)) { comp_set_workspace(j); return; }
            }
            int btn = 0;                               /* current-workspace window buttons */
            for (int k = 0; k < comp_count(); k++) {
                window_t *tw = comp_at(k);
                if (tw->workspace != comp_workspace()) continue;
                taskbtn_rect(btn, &x, &y, &w, &h);
                if (inrect(ev->mx, ev->my, x, y, w, h)) {
                    tw->visible = true;        /* restore if minimized */
                    comp_raise(tw);
                    return;
                }
                btn++;
            }
            return;
        }
    }

    if (comp_handle_event(ev)) return;
    /* click fell through to the wallpaper: check desktop icons */
    if (ev->type == EV_MOUSE_BUTTON && ev->button == MOUSE_LEFT && ev->pressed) {
        for (int i = 0; i < ICON_COUNT; i++) {
            int x, y, w, h; icon_rect(i, &x, &y, &w, &h);
            if (inrect(ev->mx, ev->my, x, y, w, h)) { launch_by_label(g_icon_labels[i]); return; }
        }
    }
}

void desktop_update(double dt) {
    g_uptime += dt;
    g_idle += dt;
    comp_update(dt);
    int w = 0;   /* expire toasts */
    for (int i = 0; i < g_ntoast; i++)
        if (g_toasts[i].expire > g_uptime) g_toasts[w++] = g_toasts[i];
    g_ntoast = w;
}

static void draw_toasts(surface_t *fb) {
    for (int i = 0; i < g_ntoast; i++) {
        int tw = 230, th = 30, x = g_w - tw - 12, y = 10 + i * (th + 6);
        double left = g_toasts[i].expire - g_uptime;
        uint8_t a = left < 0.5 ? (uint8_t)(left / 0.5 * 235) : 235;
        gfx_fill_rect_blend(fb, x, y, tw, th, rgb(28, 32, 44), a);
        gfx_fill_rect(fb, x, y, 4, th, theme()->title_focus);   /* accent stripe */
        gfx_text(fb, x + 14, y + (th - FONT_H) / 2, g_toasts[i].msg, rgb(235, 238, 245));
    }
}

static void draw_wallpaper(surface_t *fb) {
    uint32_t base = settings_bg_color();
    int top_r = rgb_r(base), top_g = rgb_g(base), top_b = rgb_b(base);
    for (int y = 0; y < g_h; y++) {
        int f = 100 - (y * 40) / (g_h ? g_h : 1);
        uint32_t c = rgb((uint8_t)(top_r * f / 100), (uint8_t)(top_g * f / 100),
                         (uint8_t)(top_b * f / 100));
        gfx_hline(fb, 0, y, g_w, c);
    }
    gfx_text(fb, 14, 12, "Osmium OS " OS_VERSION, rgb(255, 255, 255));
    gfx_text(fb, 14, 30, "click an icon or Apps (F1-F7)  -  drag titlebars  -  snap to edges  -  X to close",
             rgb(200, 205, 220));
}

static void draw_icons(surface_t *fb) {
    static const uint32_t pal[8] = {
        RGB(60,120,200), RGB(70,160,110), RGB(180,120,60), RGB(150,90,170),
        RGB(190,80,90), RGB(70,150,180), RGB(120,120,140), RGB(90,110,150),
    };
    for (int i = 0; i < ICON_COUNT; i++) {
        int x, y, w, h; icon_rect(i, &x, &y, &w, &h);
        int bs = 50, bx = x + (w - bs) / 2, by = y;
        gfx_fill_rect(fb, bx, by, bs, bs, pal[i % 8]);
        gfx_rect(fb, bx, by, bs, bs, rgb(255, 255, 255));
        char letter[2] = { g_icon_labels[i][0], 0 };
        gfx_text(fb, bx + (bs - FONT_W) / 2, by + (bs - FONT_H) / 2, letter, rgb(255, 255, 255));
        int lw = (int)kstrlen(g_icon_labels[i]) * FONT_W;
        gfx_text(fb, x + (w - lw) / 2, by + bs + 2, g_icon_labels[i], rgb(235, 238, 245));
    }
}

static void fmt_clock(char *buf) {
    clock_time_t now;
    if (clock_now(&now)) {
        int v[6] = { now.year, now.month, now.day, now.hour, now.min, now.sec };
        const char sep[6] = { 0, '-', '-', ' ', ':', ':' };
        int o = 0;
        buf[o++] = (char)('0' + (v[0] / 1000) % 10); buf[o++] = (char)('0' + (v[0] / 100) % 10);
        buf[o++] = (char)('0' + (v[0] / 10) % 10); buf[o++] = (char)('0' + v[0] % 10);
        for (int i = 1; i < 6; i++) {
            buf[o++] = sep[i];
            buf[o++] = (char)('0' + (v[i] / 10) % 10);
            buf[o++] = (char)('0' + v[i] % 10);
        }
        buf[o] = 0;
    } else {
        int secs = (int)g_uptime, mm = (secs / 60) % 60, ss = secs % 60;
        buf[0]='u';buf[1]='p';buf[2]=' ';
        buf[3]=(char)('0'+mm/10);buf[4]=(char)('0'+mm%10);buf[5]=':';
        buf[6]=(char)('0'+ss/10);buf[7]=(char)('0'+ss%10);buf[8]=0;
    }
}

/* ---- taskbar clock popup: big time, date, mini month calendar ---- */
static int cal_days(int y, int m) {
    static const int d[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return d[m - 1];
}
static int cal_dow(int y, int m, int d) {   /* 0=Sunday (Sakamoto) */
    static const int t[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (m < 3) y -= 1;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}
static int cp_str(char *b, int o, const char *s) { while (*s) b[o++] = *s++; return o; }
static int cp_int(char *b, int o, int v) {
    if (v >= 10) o = cp_int(b, o, v / 10);
    b[o++] = (char)('0' + v % 10); return o;
}
static void draw_clock_popup(surface_t *fb) {
    if (!g_clock_popup) return;
    clock_time_t n;
    if (!clock_now(&n)) return;
    static const char *wd[] = { "Sunday", "Monday", "Tuesday", "Wednesday",
                                "Thursday", "Friday", "Saturday" };
    static const char *mn[] = { "January", "February", "March", "April", "May", "June",
                                "July", "August", "September", "October", "November", "December" };
    int pw = 200, ph = 216, px = g_w - pw - 6, py = (g_h - TASKBAR_H) - ph - 4;
    gfx_fill_rect(fb, px, py, pw, ph, MENU_BG);
    gfx_rect(fb, px, py, pw, ph, TASKBAR_TOP);

    char tb[12]; int o = 0;
    o = cp_int(tb, o, 100 + n.hour); o = cp_int(tb, o, 100 + n.min); o = cp_int(tb, o, 100 + n.sec);
    /* the "1" prefix trick gives leading zeros; drop the three '1's */
    char tt[10]; tt[0]=tb[1];tt[1]=tb[2];tt[2]=':';tt[3]=tb[4];tt[4]=tb[5];tt[5]=':';tt[6]=tb[7];tt[7]=tb[8];tt[8]=0;
    gfx_text(fb, px + (pw - 8 * FONT_W) / 2, py + 8, tt, rgb(235, 238, 245));

    char l1[16]; o = cp_str(l1, 0, wd[cal_dow(n.year, n.month, n.day)]); l1[o] = 0;
    char l2[28]; o = cp_str(l2, 0, mn[n.month - 1]); l2[o++] = ' ';
    o = cp_int(l2, o, n.day); o = cp_str(l2, o, ", "); o = cp_int(l2, o, n.year); l2[o] = 0;
    gfx_text(fb, px + (pw - (int)kstrlen(l1) * FONT_W) / 2, py + 10 + FONT_H, l1, rgb(200, 205, 220));
    gfx_text(fb, px + (pw - (int)kstrlen(l2) * FONT_W) / 2, py + 12 + 2 * FONT_H, l2, rgb(160, 165, 185));

    int gx = px + 8, gy = py + 16 + 3 * FONT_H, cw = (pw - 16) / 7, ch = FONT_H + 4;
    static const char *hdr[] = { "Su", "Mo", "Tu", "We", "Th", "Fr", "Sa" };
    for (int c = 0; c < 7; c++)
        gfx_text(fb, gx + c * cw + (cw - 2 * FONT_W) / 2, gy, hdr[c], rgb(150, 160, 180));
    int first = cal_dow(n.year, n.month, 1), dim = cal_days(n.year, n.month);
    for (int day = 1; day <= dim; day++) {
        int idx = first + day - 1, col = idx % 7, row = idx / 7;
        int cx = gx + col * cw, cy = gy + ch + row * ch;
        char ds[3]; int oo = 0; if (day >= 10) ds[oo++] = (char)('0' + day / 10); ds[oo++] = (char)('0' + day % 10); ds[oo] = 0;
        if (day == n.day) gfx_fill_rect(fb, cx, cy - 1, cw, FONT_H + 2, theme()->title_focus);
        gfx_text(fb, cx + (cw - oo * FONT_W) / 2, cy, ds,
                 day == n.day ? rgb(255, 255, 255) : rgb(220, 224, 235));
    }
}

static void draw_notif_center(surface_t *fb) {
    if (!g_notif_open) return;
    int px, py, pw, ph; notif_panel(&px, &py, &pw, &ph);
    gfx_fill_rect(fb, px, py, pw, ph, MENU_BG);
    gfx_rect(fb, px, py, pw, ph, TASKBAR_TOP);
    gfx_text(fb, px + 8, py + 5, "Notifications", rgb(220, 224, 235));
    gfx_hline(fb, px + 6, py + 20, pw - 12, TASKBAR_TOP);
    if (g_notif_n == 0) {
        gfx_text(fb, px + 8, py + 28, "(none)", rgb(150, 154, 164));
    } else {
        for (int i = 0; i < g_notif_n; i++)                   /* newest first */
            gfx_text(fb, px + 8, py + 26 + i * 18, g_notif[g_notif_n - 1 - i], rgb(225, 228, 238));
    }
    int cx, cy, cw, ch; notif_clear_rect(&cx, &cy, &cw, &ch);
    gfx_fill_rect(fb, cx, cy, cw, ch, rgb(80, 90, 110));
    gfx_rect(fb, cx, cy, cw, ch, TASKBAR_TOP);
    gfx_text(fb, cx + (cw - 5 * FONT_W) / 2, cy + (ch - FONT_H) / 2, "Clear", rgb(235, 238, 245));
}

static void draw_taskbar(surface_t *fb) {
    int ty = g_h - TASKBAR_H;
    gfx_fill_rect(fb, 0, ty, g_w, TASKBAR_H, TASKBAR_BG);
    gfx_hline(fb, 0, ty, g_w, TASKBAR_TOP);

    /* start button with a little hamburger icon */
    int x, y, w, h;
    start_rect(&x, &y, &w, &h);
    gfx_fill_rect(fb, x, y, w, h, g_menu_open ? MENU_HOVER : BTN_BG);
    gfx_rect(fb, x, y, w, h, TASKBAR_TOP);
    for (int i = 0; i < 3; i++) gfx_fill_rect(fb, x + 7, y + 6 + i * 5, 12, 2, BTN_TEXT);
    gfx_text(fb, x + 24, y + (h - FONT_H) / 2, "Apps", BTN_TEXT);

    /* workspace switcher */
    for (int j = 0; j < WORKSPACES; j++) {
        ws_btn_rect(j, &x, &y, &w, &h);
        bool cur = (j == comp_workspace());
        gfx_fill_rect(fb, x, y, w, h, cur ? BTN_HOVER : BTN_BG);
        gfx_rect(fb, x, y, w, h, TASKBAR_TOP);
        char d[2] = { (char)('1' + j), 0 };
        gfx_text(fb, x + (w - FONT_W) / 2, y + (h - FONT_H) / 2, d, cur ? rgb(255, 255, 255) : BTN_TEXT);
    }

    /* one button per open window on the current workspace */
    int btn = 0;
    for (int k = 0; k < comp_count(); k++) {
        window_t *win = comp_at(k);
        if (win->workspace != comp_workspace()) continue;
        taskbtn_rect(btn, &x, &y, &w, &h);
        if (x + w > g_w - 170) break;       /* don't run under the clock */
        gfx_fill_rect(fb, x, y, w, h, win->focused ? BTN_HOVER : BTN_BG);
        gfx_rect(fb, x, y, w, h, TASKBAR_TOP);
        gfx_text(fb, x + 8, y + (h - FONT_H) / 2, win->title,
                 win->visible ? BTN_TEXT : rgb(140, 142, 152));
        btn++;
    }

    if (g_settings.show_clock) {
        char buf[24]; fmt_clock(buf);
        gfx_text(fb, g_w - (int)kstrlen(buf) * FONT_W - 10, ty + (TASKBAR_H - FONT_H) / 2,
                 buf, BTN_TEXT);
    }

    /* show-desktop (minimize all) button: a little monitor glyph */
    {
        int sx, sy, sw, sh; showdesk_rect(&sx, &sy, &sw, &sh);
        gfx_fill_rect(fb, sx, sy, sw, sh, comp_show_desktop_active() ? MENU_HOVER : BTN_BG);
        gfx_rect(fb, sx, sy, sw, sh, TASKBAR_TOP);
        int mx = sx + sw / 2, my = sy + sh / 2 - 2;
        gfx_rect(fb, mx - 6, my - 4, 12, 9, rgb(220, 224, 235));   /* screen */
        gfx_fill_rect(fb, mx - 2, my + 5, 4, 2, rgb(220, 224, 235)); /* stand */
    }

    /* notification bell */
    {
        int bx, by, bw, bh; bell_rect(&bx, &by, &bw, &bh);
        gfx_fill_rect(fb, bx, by, bw, bh, g_notif_open ? MENU_HOVER : BTN_BG);
        gfx_rect(fb, bx, by, bw, bh, TASKBAR_TOP);
        int cx = bx + bw / 2, cy = by + 4;
        uint32_t bc = rgb(230, 232, 240);
        gfx_fill_rect(fb, cx - 1, cy, 2, 2, bc);          /* knob  */
        gfx_fill_rect(fb, cx - 3, cy + 2, 6, 6, bc);      /* dome  */
        gfx_fill_rect(fb, cx - 5, cy + 8, 10, 2, bc);     /* base  */
        gfx_fill_rect(fb, cx - 1, cy + 10, 2, 2, bc);     /* clapper */
        if (g_notif_n > 0) gfx_fill_rect(fb, bx + bw - 7, by + 1, 5, 5, rgb(220, 70, 70)); /* badge */
    }
}

static void draw_menu(surface_t *fb) {
    if (!g_menu_open) return;
    int f[APP_COUNT]; int n = filtered_apps(f);
    int mh = menu_height_n(n);
    int my = (g_h - TASKBAR_H) - mh;
    gfx_fill_rect(fb, 6, my, MENU_W * 2, mh, MENU_BG);
    gfx_rect(fb, 6, my, MENU_W * 2, mh, TASKBAR_TOP);

    /* search header */
    gfx_fill_rect(fb, 10, my + 3, MENU_W * 2 - 8, SEARCH_H - 4, rgb(20, 22, 30));
    char sb[44]; int o = 0; const char *pfx = "Search: ";
    for (int i = 0; pfx[i]; i++) sb[o++] = pfx[i];
    for (int i = 0; i < g_filterlen && o < 41; i++) sb[o++] = g_filter[i];
    sb[o++] = '_'; sb[o] = 0;
    gfx_text(fb, 16, my + 3 + (SEARCH_H - 4 - FONT_H) / 2, sb, rgb(220, 224, 235));

    if (n == 0) {
        gfx_text(fb, 16, my + SEARCH_H + 8, "(no matches)", rgb(150, 154, 164));
        return;
    }
    for (int s = 0; s < n; s++) {
        int x, y, w, h, i = f[s];
        menu_slot_rect(s, n, &x, &y, &w, &h);
        bool hover = inrect(g_cursor_x, g_cursor_y, x, y, w, h);
        bool open = find_window(g_apps[i].label) != NULL;
        if (hover) gfx_fill_rect(fb, x, y, w, h, MENU_HOVER);
        gfx_text(fb, x + 12, y + (h - FONT_H) / 2, g_apps[i].label,
                 open ? rgb(150, 240, 170) : BTN_TEXT);
    }
}

static void draw_ctx(surface_t *fb) {
    if (!g_ctx_open) return;
    int bx, by, bw, bh; ctx_rect(&bx, &by, &bw, &bh);
    gfx_fill_rect(fb, bx, by, bw, bh, MENU_BG);
    gfx_rect(fb, bx, by, bw, bh, TASKBAR_TOP);
    for (int i = 0; i < CTX_COUNT; i++) {
        int x, y, w, h; ctx_item_rect(i, &x, &y, &w, &h);
        if (inrect(g_cursor_x, g_cursor_y, x, y, w, h)) gfx_fill_rect(fb, x, y, w, h, MENU_HOVER);
        gfx_text(fb, x + 8, y + (h - FONT_H) / 2, g_ctx_items[i].label, BTN_TEXT);
    }
}

static void draw_cursor(surface_t *fb) {
    for (int row = 0; row < CURSOR_H; row++) {
        const char *line = cursor_bitmap[row];
        for (int col = 0; col < CURSOR_W; col++) {
            char c = line[col];
            if (c == 'X') gfx_put(fb, g_cursor_x + col, g_cursor_y + row, rgb(0, 0, 0));
            else if (c == '.') gfx_put(fb, g_cursor_x + col, g_cursor_y + row, rgb(255, 255, 255));
        }
    }
}

/* ---- starfield screensaver ---- */
#define NSTARS 150
static struct { double x, y, z; } g_stars[NSTARS];
static bool g_stars_init;
static unsigned g_rng = 2463534242u;
static unsigned xs_rand(void) {
    g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng;
}
static void star_spawn(int i) {
    g_stars[i].x = ((int)(xs_rand() % 2000) - 1000) / 1000.0;   /* -1 .. 1 */
    g_stars[i].y = ((int)(xs_rand() % 2000) - 1000) / 1000.0;
    g_stars[i].z = 1.1;
}
static void draw_screensaver(surface_t *fb) {
    if (!g_stars_init) {
        for (int i = 0; i < NSTARS; i++) { star_spawn(i); g_stars[i].z = (xs_rand() % 1000) / 1000.0 + 0.1; }
        g_stars_init = true;
    }
    gfx_clear(fb, rgb(0, 0, 0));
    int cx = g_w / 2, cy = g_h / 2;
    for (int i = 0; i < NSTARS; i++) {
        g_stars[i].z -= 0.012;
        if (g_stars[i].z <= 0.02) star_spawn(i);
        double k = 220.0 / g_stars[i].z;
        int sx = cx + (int)(g_stars[i].x * k);
        int sy = cy + (int)(g_stars[i].y * k);
        if (sx < 0 || sx >= g_w || sy < 0 || sy >= g_h) continue;
        int b = (int)((1.1 - g_stars[i].z) / 1.1 * 255.0);
        if (b < 50) b = 50; if (b > 255) b = 255;
        uint32_t c = rgb(b, b, b);
        gfx_put(fb, sx, sy, c);
        if (g_stars[i].z < 0.45) {            /* closer stars are bigger */
            gfx_put(fb, sx + 1, sy, c); gfx_put(fb, sx, sy + 1, c); gfx_put(fb, sx + 1, sy + 1, c);
        }
    }
    gfx_text(fb, 12, g_h - 22, "Osmium OS  -  move the mouse or press a key to wake",
             rgb(90, 92, 110));
}

static void draw_lock(surface_t *fb) {
    gfx_clear(fb, rgb(12, 14, 22));
    int lx = g_w / 2, ly = g_h / 2 - 96;
    uint32_t g = rgb(200, 202, 212);
    gfx_fill_rect(fb, lx - 10, ly, 3, 14, g);          /* shackle left  */
    gfx_fill_rect(fb, lx + 7, ly, 3, 14, g);           /* shackle right */
    gfx_fill_rect(fb, lx - 10, ly, 20, 3, g);          /* shackle top   */
    gfx_fill_rect(fb, lx - 16, ly + 14, 32, 24, g);    /* body          */
    gfx_fill_rect(fb, lx - 2, ly + 22, 4, 9, rgb(40, 42, 52)); /* keyhole */

    const char *title = "Osmium OS  -  locked";
    gfx_text(fb, (g_w - (int)kstrlen(title) * FONT_W) / 2, g_h / 2 - 34, title, rgb(210, 214, 226));
    clock_time_t n;
    if (clock_now(&n)) {
        char t[6] = { (char)('0' + n.hour / 10), (char)('0' + n.hour % 10), ':',
                      (char)('0' + n.min / 10), (char)('0' + n.min % 10), 0 };
        gfx_text(fb, (g_w - 5 * FONT_W) / 2, g_h / 2 - 12, t, rgb(235, 238, 245));
    }
    int x, y, w, h; unlock_rect(&x, &y, &w, &h);
    bool hover = inrect(g_cursor_x, g_cursor_y, x, y, w, h);
    gfx_fill_rect(fb, x, y, w, h, hover ? rgb(70, 110, 180) : rgb(46, 52, 70));
    gfx_rect(fb, x, y, w, h, rgb(120, 130, 160));
    gfx_text(fb, x + (w - 6 * FONT_W) / 2, y + (h - FONT_H) / 2, "Unlock", rgb(235, 238, 245));
}

void desktop_render(surface_t *fb) {
    if (g_locked) { draw_lock(fb); draw_cursor(fb); return; }
    if (g_idle > SAVER_IDLE) { draw_screensaver(fb); return; }
    draw_wallpaper(fb);
    draw_icons(fb);
    comp_set_workarea(g_w, g_h - TASKBAR_H);   /* maximize stops above the taskbar */
    comp_render(fb);
    draw_taskbar(fb);
    draw_clock_popup(fb);
    draw_notif_center(fb);
    draw_menu(fb);
    draw_ctx(fb);
    draw_toasts(fb);
    draw_cursor(fb);
}
