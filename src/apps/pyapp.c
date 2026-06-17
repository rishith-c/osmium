#include "pyapp.h"
#include "editor.h"
#include "pylite.h"
#include "vfs.h"
#include "storage.h"
#include "launcher.h"
#include "gfx.h"
#include "mem.h"

#define BAR_H   22
#define CTRL_R  18
#define CTRL_S  19
#define OUT_MAX 8192

#define PY_EDBG   rgb(250, 250, 250)
#define PY_EDFG   rgb(28, 30, 38)
#define PY_OUTBG  rgb(12, 16, 20)
#define PY_OUTFG  rgb(150, 240, 170)

typedef struct {
    editor_t ed;
    vnode_t *file;
    char     out[OUT_MAX];
    int      outlen;
    char     status[40];
} py_state_t;

static const char *SEED =
    "# Welcome to pylite - mini Python in Osmium!\n"
    "# Ctrl+R = run     Ctrl+S = save\n"
    "\n"
    "def fib(n):\n"
    "    if n < 2:\n"
    "        return n\n"
    "    return fib(n - 1) + fib(n - 2)\n"
    "\n"
    "for i in range(10):\n"
    "    print(i, fib(i))\n"
    "\n"
    "print(\"squares:\", [x * x for x in range(8)])\n"
    "print(\"sum 1..100 =\", sum(range(101)))\n";

static void py_out(void *ctx, const char *s) {
    py_state_t *st = (py_state_t *)ctx;
    for (const char *c = s; *c; c++)
        if (st->outlen < OUT_MAX - 1) st->out[st->outlen++] = *c;
    st->out[st->outlen] = 0;
}

static void set_status(py_state_t *st, const char *s) {
    int i = 0; for (; s[i] && i < 39; i++) st->status[i] = s[i]; st->status[i] = 0;
}

static void py_run(py_state_t *st) {
    st->outlen = 0; st->out[0] = 0;
    char *code = editor_get_text(&st->ed);
    pylite *p = pylite_new(py_out, st);
    pylite_exec(p, code);
    pylite_free(p);
    kfree(code);
    set_status(st, "ran");
}

static void py_event(window_t *w, const input_event_t *ev) {
    py_state_t *st = (py_state_t *)w->user;
    if (ev->type != EV_KEY_DOWN) return;
    if (ev->ch == CTRL_R) { py_run(st); return; }
    if (ev->ch == CTRL_S) {
        char *text = editor_get_text(&st->ed);
        vfs_set_content(st->file, text);
        kfree(text);
        storage_save_vfs();          /* persist to disk */
        set_status(st, "saved to disk");
        notify("Python file saved");
        return;
    }
    editor_key(&st->ed, ev);
    set_status(st, "");
}

static void py_update(window_t *w, double dt) {
    editor_update(&((py_state_t *)w->user)->ed, dt);
}

/* draw the tail of `text` into a region, newest lines at the bottom */
static void draw_output(surface_t *s, const char *text, int x, int y, int w, int h) {
    int rows = h / FONT_H;
    int total = 1;
    for (const char *c = text; *c; c++) if (*c == '\n') total++;
    int skip = total - rows; if (skip < 0) skip = 0;

    const char *p = text;
    for (int i = 0; i < skip && *p; ) { if (*p++ == '\n') i++; }

    int ry = y, cx = x;
    for (; *p; p++) {
        if (*p == '\n') { ry += FONT_H; cx = x; if (ry > y + h - FONT_H) break; continue; }
        if (cx < x + w - FONT_W) gfx_char(s, cx, ry, *p, PY_OUTFG);
        cx += FONT_W;
    }
}

static void py_draw(window_t *w) {
    py_state_t *st = (py_state_t *)w->user;
    surface_t *s = &w->content;
    int ed_h = (s->height - BAR_H) * 55 / 100;
    int out_y = BAR_H + ed_h;
    int out_h = s->height - out_y;

    /* toolbar */
    gfx_fill_rect(s, 0, 0, s->width, BAR_H, rgb(38, 44, 60));
    gfx_text(s, 6, (BAR_H - FONT_H) / 2, "Python  -  Ctrl+R run   Ctrl+S save", rgb(220, 224, 235));
    if (st->status[0])
        gfx_text(s, s->width - (int)kstrlen(st->status) * FONT_W - 6,
                 (BAR_H - FONT_H) / 2, st->status, rgb(150, 240, 170));

    editor_draw(&st->ed, s, 0, BAR_H, s->width, ed_h, PY_EDBG, PY_EDFG, w->focused);

    gfx_fill_rect(s, 0, out_y, s->width, out_h, PY_OUTBG);
    gfx_hline(s, 0, out_y, s->width, rgb(70, 80, 90));
    if (st->outlen == 0)
        gfx_text(s, 6, out_y + 4, "(output - press Ctrl+R to run)", rgb(90, 120, 100));
    else
        draw_output(s, st->out, 6, out_y + 4, s->width - 10, out_h - 6);
}

static void py_close(window_t *w) {
    py_state_t *st = (py_state_t *)w->user;
    editor_free(&st->ed);
    kfree(st);
}

static window_t *py_make(int x, int y, vnode_t *file) {
    window_t *w = window_create("Python", 600, 460, x, y);
    if (!w) return NULL;
    py_state_t *st = (py_state_t *)kmalloc(sizeof(py_state_t));
    kmemset(st, 0, sizeof(*st));
    editor_init(&st->ed);
    st->file = file;
    editor_set_text(&st->ed, (file && file->content) ? file->content : "");

    w->user = st;
    w->on_event = py_event;
    w->on_update = py_update;
    w->on_draw = py_draw;
    w->on_close = py_close;
    return w;
}

window_t *pyapp_window_create(int x, int y) {
    vfs_init();
    vnode_t *scripts = vfs_mkdir(vfs_mkdir(vfs_mkdir(vfs_root(), "home"), "user"), "scripts");
    vnode_t *f = vfs_create(scripts, "main.py");
    if (f && (!f->content || !f->content[0])) vfs_set_content(f, SEED);
    return py_make(x, y, f);
}

window_t *pyapp_open_file(int x, int y, vnode_t *file) {
    return py_make(x, y, file);
}
