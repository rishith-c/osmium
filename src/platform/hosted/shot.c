/*
 * Headless render harness: drives the shared core with no display, simulating
 * input, then writes the framebuffer to a 24-bit BMP. Used for verification and
 * CI (`make shot`) — proves the desktop/donut/apps render without a GPU/window.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>

#include "desktop.h"
#include "input.h"
#include "surface.h"
#include "clock.h"

void *kmalloc(size_t n) { return malloc(n); }
void  kfree(void *p) { free(p); }
void *kmemset(void *d, int v, size_t n) { return memset(d, v, n); }
void *kmemcpy(void *d, const void *s, size_t n) { return memcpy(d, s, n); }
size_t kstrlen(const char *s) { return strlen(s); }
int    kstrcmp(const char *a, const char *b) { return strcmp(a, b); }
char  *kstrcpy(char *d, const char *s) { return strcpy(d, s); }

int clock_now(clock_time_t *t) {
    time_t now = time(NULL); struct tm lt; localtime_r(&now, &lt);
    t->year = lt.tm_year + 1900; t->month = lt.tm_mon + 1; t->day = lt.tm_mday;
    t->hour = lt.tm_hour; t->min = lt.tm_min; t->sec = lt.tm_sec;
    return 1;
}

#define W 1024
#define H 660

static void click(int x, int y) {
    input_event_t e;
    memset(&e, 0, sizeof(e));
    e.type = EV_MOUSE_MOVE; e.mx = x; e.my = y; desktop_handle_event(&e);
    e.type = EV_MOUSE_BUTTON; e.button = MOUSE_LEFT; e.pressed = 1; desktop_handle_event(&e);
    e.pressed = 0; desktop_handle_event(&e);
}

static void rclick(int x, int y) {
    input_event_t e; memset(&e, 0, sizeof(e));
    e.type = EV_MOUSE_MOVE; e.mx = x; e.my = y; desktop_handle_event(&e);
    e.type = EV_MOUSE_BUTTON; e.button = MOUSE_RIGHT; e.pressed = 1; desktop_handle_event(&e);
    e.pressed = 0; desktop_handle_event(&e);
}

static void key(char ch) {
    input_event_t e; memset(&e, 0, sizeof(e));
    e.type = EV_KEY_DOWN; e.ch = ch; e.key = (unsigned char)ch;
    desktop_handle_event(&e);
}

static void keycode(int k) {
    input_event_t e; memset(&e, 0, sizeof(e));
    e.type = EV_KEY_DOWN; e.key = k;
    desktop_handle_event(&e);
}

static void alt_tab(void) {
    input_event_t e; memset(&e, 0, sizeof(e));
    e.type = EV_KEY_DOWN; e.key = KEY_ALT; desktop_handle_event(&e);
    e.type = EV_KEY_DOWN; e.key = KEY_TAB; desktop_handle_event(&e);
    e.type = EV_KEY_UP;   e.key = KEY_ALT; desktop_handle_event(&e);
}

static void alt_key(char c) {     /* Alt + a printable key */
    input_event_t e; memset(&e, 0, sizeof(e));
    e.type = EV_KEY_DOWN; e.key = KEY_ALT; desktop_handle_event(&e);
    e.type = EV_KEY_DOWN; e.key = (unsigned char)c; e.ch = c; desktop_handle_event(&e);
    e.type = EV_KEY_UP;   e.key = KEY_ALT; desktop_handle_event(&e);
}

static void drag(int x1, int y1, int x2, int y2) {
    input_event_t e; memset(&e, 0, sizeof(e));
    e.type = EV_MOUSE_MOVE; e.mx = x1; e.my = y1; desktop_handle_event(&e);
    e.type = EV_MOUSE_BUTTON; e.button = MOUSE_LEFT; e.pressed = 1; e.mx = x1; e.my = y1; desktop_handle_event(&e);
    e.type = EV_MOUSE_MOVE; e.pressed = 0; e.mx = (x1+x2)/2; e.my = (y1+y2)/2; desktop_handle_event(&e);
    e.mx = x2; e.my = y2; desktop_handle_event(&e);
    e.type = EV_MOUSE_BUTTON; e.button = MOUSE_LEFT; e.pressed = 0; e.mx = x2; e.my = y2; desktop_handle_event(&e);
}

static void write_bmp(const char *path, uint32_t *fb, int w, int h) {
    FILE *f = fopen(path, "wb");
    if (!f) { perror("fopen"); exit(1); }
    int row = (w * 3 + 3) & ~3;
    int imgsz = row * h;
    int filesz = 54 + imgsz;
    unsigned char hdr[54] = {0};
    hdr[0]='B'; hdr[1]='M';
    hdr[2]=filesz; hdr[3]=filesz>>8; hdr[4]=filesz>>16; hdr[5]=filesz>>24;
    hdr[10]=54;
    hdr[14]=40;
    hdr[18]=w; hdr[19]=w>>8; hdr[20]=w>>16; hdr[21]=w>>24;
    hdr[22]=h; hdr[23]=h>>8; hdr[24]=h>>16; hdr[25]=h>>24;
    hdr[26]=1; hdr[28]=24;
    fwrite(hdr, 1, 54, f);
    unsigned char *line = malloc(row);
    for (int y = h - 1; y >= 0; y--) {           /* BMP is bottom-up */
        memset(line, 0, row);
        for (int x = 0; x < w; x++) {
            uint32_t c = fb[y * w + x];
            line[x*3+0] = c & 0xFF;          /* B */
            line[x*3+1] = (c >> 8) & 0xFF;   /* G */
            line[x*3+2] = (c >> 16) & 0xFF;  /* R */
        }
        fwrite(line, 1, row, f);
    }
    free(line);
    fclose(f);
}

int main(int argc, char **argv) {
    const char *out = argc > 1 ? argv[1] : "osmium.bmp";
    uint32_t *fb = malloc((size_t)W * H * 4);
    surface_t screen = { fb, W, H, W };

    desktop_init(W, H);
    const char *scene = argc > 2 ? argv[2] : "donut";
    /* taskbar button centers: x = 8 + i*(96+5) + 48, y ~ H-17 */
    int by = H - 17;
    if (strcmp(scene, "all") == 0) {
        click(8 + 1 * 101 + 48, by);   /* Files       */
        click(8 + 5 * 101 + 48, by);   /* Settings    */
    } else if (strcmp(scene, "apps") == 0) {
        keycode(KEY_F6);   /* Calculator */
        keycode(KEY_F4);   /* Notes      */
        keycode(KEY_F5);   /* Python (focused, on top) */
        key(18);           /* Ctrl+R: run the Python program */
    } else if (strcmp(scene, "browser") == 0) {
        keycode(KEY_F3);   /* Browser (seeds http://example.com) */
        keycode(KEY_ENTER);/* fetch it (real HTTP via host sockets) */
    } else if (strcmp(scene, "tools") == 0) {
        /* H=660: start button center y=643; menu item i center y = 375 + i*26 */
        keycode(KEY_F7);            /* Paint (index 6) */
        click(41, 643); click(90, 557);   /* Apps -> Clock (index 7)  */
        click(41, 643); click(90, 583);   /* Apps -> System (index 8) */
        click(41, 643);             /* leave the Apps menu open for the shot */
    } else if (strcmp(scene, "games") == 0) {
        /* 13 apps: menu item i center y = 297 + i*26 (H=660) */
        click(41, 643); click(90, 297 + 10 * 26);  /* Calendar (index 10) */
        click(41, 643); click(90, 297 + 11 * 26);  /* 2048     (index 11) */
        click(41, 643); click(90, 297 +  9 * 26);  /* Mines    (index 9)  */
    } else if (strcmp(scene, "games2") == 0) {
        /* 16 apps: menu item i center y = 219 + i*26 (H=660) */
        click(41, 643); click(90, 219 + 14 * 26);  /* Life   (index 14) */
        click(41, 643); click(90, 219 + 12 * 26);  /* Snake  (index 12) */
        click(41, 643); click(90, 219 + 13 * 26);  /* Tetris (index 13) */
    } else if (strcmp(scene, "theme") == 0) {
        /* 18 apps: menu item i center y = 167 + i*26 (H=660) */
        click(41, 643); click(90, 167 + 17 * 26);  /* Settings (index 17), opens as window #2 at (88,78) */
        click(338, 397);                           /* the "Light" theme button (content 174,282) */
        click(41, 643); click(90, 167 + 15 * 26);  /* Pong  (index 15) */
        click(41, 643); click(90, 167 + 16 * 26);  /* Tasks (index 16) */
    } else if (strcmp(scene, "tools2") == 0) {
        /* 20 apps: menu item i center y = 115 + i*26 (H=660) */
        click(41, 643); click(90, 115 + 17 * 26);  /* Stopwatch (index 17) */
        click(41, 643); click(90, 115 + 18 * 26);  /* Reversi   (index 18) */
    } else if (strcmp(scene, "rename") == 0) {
        keycode(KEY_F2);                 /* Files; root: home, etc, about.txt */
        click(139, 171);                 /* select about.txt */
        click(275, 114);                 /* Ren button -> inline edit ("about.txt") */
        for (int i = 0; i < 9; i++) keycode(KEY_BACKSPACE);   /* clear */
        const char *nn = "hello.txt"; for (const char *p = nn; *p; p++) key(*p);
        /* no Enter yet: capture the inline edit field mid-rename */
    } else if (strcmp(scene, "rename2") == 0) {
        keycode(KEY_F2);
        click(139, 171); click(275, 114);
        for (int i = 0; i < 9; i++) keycode(KEY_BACKSPACE);
        const char *nn = "hello.txt"; for (const char *p = nn; *p; p++) key(*p);
        keycode(KEY_ENTER);              /* commit -> row shows hello.txt */
    } else if (strcmp(scene, "hist") == 0) {
        const char *a = "help"; for (const char *p = a; *p; p++) key(*p); keycode(KEY_ENTER);
        const char *b = "ls";   for (const char *p = b; *p; p++) key(*p); keycode(KEY_ENTER);
        keycode(KEY_UP); keycode(KEY_UP);   /* recall "ls" then "help" */
    } else if (strcmp(scene, "tab") == 0) {
        const char *c = "cd sc"; for (const char *p = c; *p; p++) key(*p);
        keycode(KEY_TAB);                   /* complete -> "cd scripts/" */
    } else if (strcmp(scene, "dblmax") == 0) {
        keycode(KEY_F2);           /* Files at ~(88,78) */
        click(250, 90); click(250, 90);  /* double-click titlebar -> maximize */
    } else if (strcmp(scene, "showdesk") == 0) {
        keycode(KEY_F2);           /* Terminal + Files open */
        click(813, 643);           /* Show desktop -> minimize all */
    } else if (strcmp(scene, "resize") == 0) {
        keycode(KEY_F2);            /* Files at ~(88,78), 460x320 */
        drag(543, 416, 820, 560);  /* drag the bottom-right grip -> enlarge */
    } else if (strcmp(scene, "lock") == 0) {
        rclick(750, 300);          /* context menu */
        click(828, 424);           /* "Lock screen" item (index 5) -> lock */
    } else if (strcmp(scene, "notif") == 0) {
        keycode(KEY_F2);           /* Files */
        click(199, 114);           /* +D -> "New folder" notification */
        click(236, 114);           /* +F -> "New file" notification   */
        click(839, 643);           /* click the bell -> notification center */
    } else if (strcmp(scene, "ws") == 0) {
        click(119, 643);           /* switch to workspace 2 (empty) */
        keycode(KEY_F2);           /* open Files there; the ws1 Terminal stays hidden */
    } else if (strcmp(scene, "sendws") == 0) {
        alt_key('2');              /* send the boot Terminal to desktop 2 and follow it */
    } else if (strcmp(scene, "fileops") == 0) {
        keycode(KEY_F2);            /* Files at ~(88,78) */
        click(199, 114);           /* +D : new folder */
        click(236, 114);           /* +F : new file   */
    } else if (strcmp(scene, "dnd") == 0) {
        keycode(KEY_F2);            /* Files at ~(88,78); rows: home, etc, about.txt */
        drag(139, 171, 139, 135);  /* drag about.txt (row2) onto home (row0) -> move */
        click(139, 135);           /* open home -> about.txt now lives inside it */
    } else if (strcmp(scene, "calendar") == 0) {
        click(940, 643);           /* click the taskbar clock -> calendar popup */
    } else if (strcmp(scene, "alttab") == 0) {
        keycode(KEY_F2);           /* open Files (now focused, on top of Terminal) */
        alt_tab();                 /* cycle focus -> Terminal comes back to front */
    } else if (strcmp(scene, "ctx") == 0) {
        rclick(750, 400);          /* right-click the wallpaper -> context menu */
    } else if (strcmp(scene, "conv") == 0) {
        click(41, 643);            /* open the Apps menu */
        key('c'); key('o'); key('n'); key('v');   /* search "conv" */
        keycode(KEY_ENTER);        /* Enter launches the top match: Converter */
    } else if (strcmp(scene, "search") == 0) {
        click(41, 643);            /* open the Apps menu (fresh search) */
        key('p'); key('a');        /* type "pa" -> filters to Paint */
    } else if (strcmp(scene, "icons") == 0) {
        click(542, 62);            /* minimize the boot Terminal to reveal the icons */
        click(135, 263);           /* click the Calculator desktop icon -> opens it */
    } else if (strcmp(scene, "analog") == 0) {
        /* 28 apps: Analog index 26 -> col0,row13 center (90,609) */
        click(41, 643); click(90, 609);
    } else if (strcmp(scene, "mandel") == 0) {
        /* 27 apps: Mandelbrot index 25 -> col1,row12 center (258,583) */
        click(41, 643); click(258, 583);
    } else if (strcmp(scene, "open") == 0) {
        keycode(KEY_F2);            /* Files at ~(88,78); root shows home/etc/about.txt */
        click(139, 171);           /* select about.txt */
        click(139, 171);           /* click again -> open in Notes */
    } else if (strcmp(scene, "snap") == 0) {
        keycode(KEY_F2);                /* Files opens at ~(88,78) */
        drag(250, 90, 3, 300);         /* drag titlebar to the left edge -> snap left half */
    } else if (strcmp(scene, "corner") == 0) {
        keycode(KEY_F2);                /* Files opens at ~(88,78) */
        drag(250, 90, 3, 3);           /* drag titlebar to the top-left corner -> quarter tile */
    } else if (strcmp(scene, "shell") == 0) {
        /* Terminal is the focused window on boot; drive the shell */
        const char *cmds[] = { "ls", "cd scripts", "run hello.py" };
        for (int c = 0; c < 3; c++) {
            for (const char *p = cmds[c]; *p; p++) key(*p);
            keycode(KEY_ENTER);
        }
    } else if (strcmp(scene, "max") == 0) {
        keycode(KEY_F2);            /* Files opens at ~(88,78) */
        click(500, 90);            /* its maximize button */
    } else if (strcmp(scene, "sudoku") == 0) {
        /* 25 apps: Sudoku index 23 -> col1,row11 center (258,583) */
        click(41, 643); click(258, 583);
    } else if (strcmp(scene, "menu2") == 0) {
        /* 24 apps, 2-col menu: Memory is index 22 (col0,row11) center (90,609) */
        click(41, 643); click(90, 609);   /* open Memory */
        click(41, 643);                    /* reopen the Apps menu (show 2 columns) */
    } else if (strcmp(scene, "setlight") == 0) {
        /* open Settings (index 23 -> col1,row11 center (258,609)), click Light theme */
        click(41, 643); click(258, 609);   /* Settings (opens at ~(88,78)) */
        click(338, 397);                   /* the "Light" theme button */
    } else if (strcmp(scene, "snd") == 0) {
        /* 23 apps: menu item i center y = 37 + i*26 (H=660) */
        click(41, 643); click(90, 37 + 21 * 26);  /* Breakout (index 21) */
        click(41, 643); click(90, 37 + 20 * 26);  /* Piano    (index 20) */
    } else if (strcmp(scene, "c4") == 0) {
        /* 21 apps: menu item i center y = 89 + i*26 (H=660); Connect4 is index 19 */
        click(41, 643); click(90, 89 + 19 * 26);
    } else if (strcmp(scene, "web") == 0) {
        keycode(KEY_F3);                 /* Browser opens as window #2 at (88,78) */
        for (int i = 0; i < 26; i++) keycode(KEY_BACKSPACE);   /* clear the seeded URL */
        const char *u = "youtube.com";
        for (const char *c = u; *c; c++) key(*c);
        click(157, 115);                 /* the [Txt]->[Img] toggle: renders youtube.com */
    } else if (strcmp(scene, "clip") == 0) {
        keycode(KEY_F4);            /* Notes (seed: "My notes\n--------\n\n") */
        key(3);                     /* Ctrl+C: copy line 0 "My notes" */
        keycode(KEY_DOWN); keycode(KEY_DOWN); keycode(KEY_DOWN);
        key(22);                    /* Ctrl+V: paste it on the empty line */
        key(22);                    /* paste again to make it obvious */
    }
    /* move cursor somewhere tidy */
    input_event_t mv; memset(&mv, 0, sizeof(mv));
    mv.type = EV_MOUSE_MOVE; mv.mx = 880; mv.my = 300; desktop_handle_event(&mv);

    if (strcmp(scene, "saver") == 0) desktop_update(20.0);  /* fast-forward past the idle threshold */

    for (int i = 0; i < 110; i++) {  /* ~1.8s: enough for the donut + toasts still up */
        desktop_update(1.0 / 60.0);
        desktop_render(&screen);
    }
    write_bmp(out, fb, W, H);
    printf("wrote %s (%dx%d)\n", out, W, H);
    free(fb);
    return 0;
}
