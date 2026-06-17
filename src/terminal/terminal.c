#include "terminal.h"
#include "donut.h"
#include "gfx.h"
#include "mem.h"
#include "settings.h"
#include "vfs.h"
#include "pylite.h"

#define COLS 64
#define ROWS 30
#define MAIN_ROWS (ROWS - 2)          /* last 2 rows: status + prompt */
#define SCROLL_MAX 120
#define CELL_W FONT_W
#define CELL_H FONT_H

#define TERM_BG     rgb(8, 12, 16)
#define TERM_GREEN  rgb(120, 240, 150)
#define TERM_CYAN   rgb(120, 220, 240)
#define TERM_DIM    rgb(70, 120, 90)

#define HIST_MAX 16

typedef struct {
    donut_t  donut;
    bool     donut_on;
    char     grid[COLS * MAIN_ROWS];
    char     scroll[SCROLL_MAX][COLS];
    int      nscroll;
    char     input[COLS];
    int      input_len;
    char     history[HIST_MAX][COLS];   /* command history (up/down recall) */
    int      hist_n, hist_pos;
    char     status[COLS];
    double   blink;
    vnode_t *cwd;
} term_state_t;

static bool streq(const char *a, const char *b) { return kstrcmp(a, b) == 0; }

static void set_status(term_state_t *t, const char *s) {
    int i = 0; for (; s[i] && i < COLS - 1; i++) t->status[i] = s[i]; t->status[i] = 0;
}

static void putline(term_state_t *t, const char *s) {
    if (t->nscroll >= SCROLL_MAX) {
        for (int i = 0; i < SCROLL_MAX - 1; i++)
            for (int j = 0; j < COLS; j++) t->scroll[i][j] = t->scroll[i + 1][j];
        t->nscroll = SCROLL_MAX - 1;
    }
    int n = 0;
    for (; s[n] && n < COLS - 1; n++) t->scroll[t->nscroll][n] = s[n];
    t->scroll[t->nscroll][n] = 0;
    t->nscroll++;
}

/* append text, breaking on '\n' and wrapping long lines */
static void term_print(term_state_t *t, const char *s) {
    char line[COLS]; int n = 0;
    for (const char *p = s; *p; p++) {
        if (*p == '\n') { line[n] = 0; putline(t, line); n = 0; continue; }
        if (n >= COLS - 1) { line[n] = 0; putline(t, line); n = 0; }
        line[n++] = *p;
    }
    if (n > 0) { line[n] = 0; putline(t, line); }
}

static void cwd_path(term_state_t *t, char *out, int cap) {
    const char *names[16]; int d = 0;
    for (vnode_t *n = t->cwd; n && d < 16; n = n->parent)
        if (n->name[0]) names[d++] = n->name;
    int o = 0;
    if (d == 0) { if (cap > 1) out[o++] = '/'; }
    for (int i = d - 1; i >= 0; i--) {
        if (o < cap - 1) out[o++] = '/';
        for (const char *c = names[i]; *c && o < cap - 1; c++) out[o++] = *c;
    }
    out[o] = 0;
}

static void term_pylite_out(void *ctx, const char *s) { term_print((term_state_t *)ctx, s); }

static void run_python(term_state_t *t, const char *src) {
    pylite *p = pylite_new(term_pylite_out, t);
    pylite_exec(p, src);
    pylite_free(p);
}

static void cmd_ls(term_state_t *t, vnode_t *dir) {
    for (int i = 0; i < dir->child_count; i++) {
        vnode_t *c = dir->children[i];
        char line[COLS]; int o = 0;
        const char *tag = c->is_dir ? "[dir]  " : "       ";
        for (int k = 0; tag[k]; k++) line[o++] = tag[k];
        for (const char *n = c->name; *n && o < COLS - 8; n++) line[o++] = *n;
        if (!c->is_dir) {
            while (o < 30) line[o++] = ' ';
            int sz = c->size, k = 0; char tmp[12];
            if (sz == 0) tmp[k++] = '0';
            while (sz) { tmp[k++] = (char)('0' + sz % 10); sz /= 10; }
            while (k) line[o++] = tmp[--k];
            line[o++] = 'b';
        }
        line[o] = 0;
        term_print(t, line);
    }
}

static void run_command(term_state_t *t, const char *cmd) {
    /* split into word + arg(rest) */
    const char *p = cmd;
    while (*p == ' ') p++;
    char word[COLS]; int wl = 0;
    while (*p && *p != ' ' && wl < COLS - 1) word[wl++] = *p++;
    word[wl] = 0;
    while (*p == ' ') p++;
    const char *arg = p;
    if (word[0] == 0) return;

    /* echo the command into scrollback like a real shell */
    { char ln[COLS]; char path[48]; cwd_path(t, path, sizeof path);
      int o = 0; for (int i = 0; path[i] && o < COLS - 3; i++) ln[o++] = path[i];
      ln[o++] = '>'; ln[o++] = ' ';
      for (int i = 0; cmd[i] && o < COLS - 1; i++) ln[o++] = cmd[i];
      ln[o] = 0; putline(t, ln); }

    if (streq(word, "donut") || streq(word, "spin")) { t->donut_on = true; set_status(t, "donut on"); return; }
    t->donut_on = false;   /* any other command shows the shell view */

    if (streq(word, "help")) {
        term_print(t, "commands:");
        term_print(t, "  ls [dir]   cd <dir>   pwd   cat <file>   echo <text>");
        term_print(t, "  mkdir <name>   touch <name>   rm <name>   clear");
        term_print(t, "  run <file.py>   py <expr>   donut   ver");
    } else if (streq(word, "clear")) {
        t->nscroll = 0; set_status(t, "");
    } else if (streq(word, "pwd")) {
        char path[64]; cwd_path(t, path, sizeof path); term_print(t, path);
    } else if (streq(word, "ls")) {
        vnode_t *dir = t->cwd;
        if (arg[0]) { vnode_t *c = streq(arg, "..") ? t->cwd->parent : vfs_find(t->cwd, arg);
                      if (c && c->is_dir) dir = c; }
        cmd_ls(t, dir);
    } else if (streq(word, "cd")) {
        if (arg[0] == 0 || streq(arg, "/")) t->cwd = vfs_root();
        else if (streq(arg, "..")) { if (t->cwd->parent) t->cwd = t->cwd->parent; }
        else { vnode_t *c = vfs_find(t->cwd, arg);
               if (c && c->is_dir) t->cwd = c;
               else term_print(t, "cd: no such directory"); }
    } else if (streq(word, "cat")) {
        vnode_t *f = vfs_find(t->cwd, arg);
        if (f && !f->is_dir) term_print(t, f->content ? f->content : "");
        else term_print(t, "cat: no such file");
    } else if (streq(word, "echo")) {
        term_print(t, arg);
    } else if (streq(word, "mkdir")) {
        if (arg[0]) { vfs_mkdir(t->cwd, arg); } else term_print(t, "mkdir: name?");
    } else if (streq(word, "touch")) {
        if (arg[0]) { vfs_create(t->cwd, arg); } else term_print(t, "touch: name?");
    } else if (streq(word, "rm")) {
        vnode_t *c = vfs_find(t->cwd, arg);
        if (c) vfs_remove(c); else term_print(t, "rm: no such file");
    } else if (streq(word, "run")) {
        vnode_t *f = vfs_find(t->cwd, arg);
        if (f && f->content) run_python(t, f->content);
        else term_print(t, "run: no such file");
    } else if (streq(word, "py")) {
        if (arg[0]) run_python(t, arg); else term_print(t, "py: expression?");
    } else if (streq(word, "ver")) {
        term_print(t, "Osmium OS " OS_VERSION);
    } else if (streq(word, "faster")) {
        g_settings.donut_speed *= 1.4; if (g_settings.donut_speed > 8) g_settings.donut_speed = 8;
        term_print(t, "donut speed up");
    } else if (streq(word, "slower")) {
        g_settings.donut_speed /= 1.4; if (g_settings.donut_speed < 0.1) g_settings.donut_speed = 0.1;
        term_print(t, "donut speed down");
    } else {
        char msg[COLS]; int i = 0; const char *pre = "unknown command: ";
        while (pre[i]) { msg[i] = pre[i]; i++; }
        for (int j = 0; word[j] && i < COLS - 1; j++, i++) msg[i] = word[j];
        msg[i] = 0; term_print(t, msg);
    }
}

static void term_event(window_t *w, const input_event_t *ev) {
    if (ev->type != EV_KEY_DOWN) return;
    term_state_t *t = (term_state_t *)w->user;
    if (ev->key == KEY_ENTER) {
        t->input[t->input_len] = 0;
        if (t->input_len > 0) {                 /* push to history (skip dup of last) */
            if (t->hist_n == 0 || kstrcmp(t->history[t->hist_n - 1], t->input) != 0) {
                if (t->hist_n >= HIST_MAX) {
                    for (int i = 0; i < HIST_MAX - 1; i++) kstrcpy(t->history[i], t->history[i + 1]);
                    t->hist_n = HIST_MAX - 1;
                }
                kstrcpy(t->history[t->hist_n++], t->input);
            }
        }
        run_command(t, t->input);
        t->input_len = 0; t->input[0] = 0;
        t->hist_pos = t->hist_n;                /* reset recall position */
    } else if (ev->key == KEY_BACKSPACE) {
        if (t->input_len > 0) t->input[--t->input_len] = 0;
    } else if (ev->key == KEY_UP) {             /* recall older command */
        if (t->hist_pos > 0) {
            t->hist_pos--;
            kstrcpy(t->input, t->history[t->hist_pos]);
            t->input_len = (int)kstrlen(t->input);
        }
    } else if (ev->key == KEY_DOWN) {           /* recall newer / clear */
        if (t->hist_pos < t->hist_n) {
            t->hist_pos++;
            if (t->hist_pos == t->hist_n) { t->input[0] = 0; t->input_len = 0; }
            else { kstrcpy(t->input, t->history[t->hist_pos]); t->input_len = (int)kstrlen(t->input); }
        }
    } else if (ev->key == KEY_TAB) {            /* complete the last word vs cwd entries */
        int ws = t->input_len;
        while (ws > 0 && t->input[ws - 1] != ' ') ws--;
        int plen = t->input_len - ws;
        if (plen > 0 && t->cwd) {
            vnode_t *match = 0; int nmatch = 0;
            for (int i = 0; i < t->cwd->child_count; i++) {
                vnode_t *c = t->cwd->children[i];
                bool pre = true;
                for (int k = 0; k < plen; k++) if (c->name[k] != t->input[ws + k]) { pre = false; break; }
                if (pre) { match = c; nmatch++; }
            }
            if (nmatch == 1) {
                int o = ws;
                for (int k = 0; match->name[k] && o < COLS - 2; k++) t->input[o++] = match->name[k];
                if (match->is_dir && o < COLS - 2) t->input[o++] = '/';
                t->input[o] = 0; t->input_len = o;
            }
        }
    } else if (ev->ch >= 32 && ev->ch < 127 && t->input_len < COLS - 4) {
        t->input[t->input_len++] = ev->ch;
        t->input[t->input_len] = 0;
    }
}

static void term_update(window_t *w, double dt) {
    term_state_t *t = (term_state_t *)w->user;
    t->blink += dt;
    if (t->donut_on) { t->donut.speed = g_settings.donut_speed; donut_step(&t->donut, dt); }
}

static void draw_row_text(surface_t *s, int row, const char *str, uint32_t fg) {
    int y = row * CELL_H, x = 0;
    for (const char *p = str; *p && x < COLS * CELL_W; p++, x += CELL_W)
        gfx_char(s, x, y, *p, fg);
}

static void term_draw(window_t *w) {
    term_state_t *t = (term_state_t *)w->user;
    surface_t *s = &w->content;
    gfx_clear(s, TERM_BG);

    if (t->donut_on) {
        donut_render(&t->donut, t->grid, COLS, MAIN_ROWS);
        for (int row = 0; row < MAIN_ROWS; row++)
            for (int col = 0; col < COLS; col++) {
                char c = t->grid[row * COLS + col];
                if (c != ' ') gfx_char(s, col * CELL_W, row * CELL_H, c, TERM_GREEN);
            }
    } else {
        int start = t->nscroll - MAIN_ROWS; if (start < 0) start = 0;
        int row = 0;
        for (int i = start; i < t->nscroll && row < MAIN_ROWS; i++, row++)
            draw_row_text(s, row, t->scroll[i], TERM_GREEN);
    }

    gfx_fill_rect(s, 0, (ROWS - 2) * CELL_H, s->width, CELL_H, rgb(14, 20, 26));
    draw_row_text(s, ROWS - 2, t->status, TERM_CYAN);

    /* prompt: "<cwd>> <input>" */
    int py = (ROWS - 1) * CELL_H;
    char path[48]; cwd_path(t, path, sizeof path);
    int x = 0;
    for (const char *c = path; *c && x < (COLS - 2) * CELL_W; c++, x += CELL_W) gfx_char(s, x, py, *c, TERM_DIM);
    gfx_char(s, x, py, '>', TERM_GREEN); x += CELL_W;
    gfx_char(s, x, py, ' ', TERM_GREEN); x += CELL_W;
    for (int i = 0; i < t->input_len && x < COLS * CELL_W - CELL_W; i++, x += CELL_W)
        gfx_char(s, x, py, t->input[i], TERM_GREEN);
    if ((t->blink - (int)t->blink) < 0.5)
        gfx_fill_rect(s, x, py, CELL_W, CELL_H, TERM_GREEN);
}

static void term_close(window_t *w) { kfree(w->user); }

window_t *terminal_window_create(int x, int y) {
    window_t *w = window_create("Terminal", COLS * CELL_W, ROWS * CELL_H, x, y);
    if (!w) return NULL;
    term_state_t *t = (term_state_t *)kmalloc(sizeof(term_state_t));
    kmemset(t, 0, sizeof(*t));
    donut_init(&t->donut);
    t->donut_on = true;
    /* start in /home/user if it exists */
    vnode_t *home = vfs_find(vfs_root(), "home");
    vnode_t *user = home ? vfs_find(home, "user") : NULL;
    t->cwd = user ? user : vfs_root();
    set_status(t, "type 'help' for the shell, or 'donut' for the spinning donut");
    term_print(t, "Osmium shell - try: ls, cat readme.txt, cd scripts, run hello.py");
    w->user = t;
    w->on_event = term_event;
    w->on_update = term_update;
    w->on_draw = term_draw;
    w->on_close = term_close;
    return w;
}
