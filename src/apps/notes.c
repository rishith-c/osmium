#include "notes.h"
#include "editor.h"
#include "vfs.h"
#include "storage.h"
#include "launcher.h"
#include "gfx.h"
#include "mem.h"

#define BAR_H 22
#define CTRL_S 19

typedef struct {
    editor_t ed;
    vnode_t *file;
    char     status[48];
} notes_state_t;

static void set_status(notes_state_t *st, const char *s) {
    int i = 0; for (; s[i] && i < 47; i++) st->status[i] = s[i]; st->status[i] = 0;
}

static void notes_event(window_t *w, const input_event_t *ev) {
    notes_state_t *st = (notes_state_t *)w->user;
    if (ev->type == EV_KEY_DOWN && ev->ch == CTRL_S) {
        char *text = editor_get_text(&st->ed);
        vfs_set_content(st->file, text);
        kfree(text);
        storage_save_vfs();          /* persist to disk */
        set_status(st, "saved to disk");
        notify("Notes saved to disk");
        return;
    }
    if (ev->type == EV_KEY_DOWN) { editor_key(&st->ed, ev); set_status(st, ""); }
}

static void notes_update(window_t *w, double dt) {
    editor_update(&((notes_state_t *)w->user)->ed, dt);
}

static void notes_draw(window_t *w) {
    notes_state_t *st = (notes_state_t *)w->user;
    surface_t *s = &w->content;
    gfx_fill_rect(s, 0, 0, s->width, BAR_H, rgb(48, 52, 66));
    gfx_text(s, 6, (BAR_H - FONT_H) / 2, st->file->name, rgb(235, 237, 245));
    const char *hint = st->status[0] ? st->status : "Ctrl+S to save";
    gfx_text(s, s->width - (int)kstrlen(hint) * FONT_W - 6, (BAR_H - FONT_H) / 2,
             hint, rgb(150, 210, 160));
    editor_draw(&st->ed, s, 0, BAR_H, s->width, s->height - BAR_H,
                rgb(250, 250, 250), rgb(28, 30, 38), w->focused);
}

static void notes_close(window_t *w) {
    notes_state_t *st = (notes_state_t *)w->user;
    editor_free(&st->ed);
    kfree(st);
}

static window_t *notes_make(int x, int y, vnode_t *file) {
    window_t *w = window_create("Notes", 520, 360, x, y);
    if (!w) return NULL;
    notes_state_t *st = (notes_state_t *)kmalloc(sizeof(notes_state_t));
    kmemset(st, 0, sizeof(*st));
    editor_init(&st->ed);
    st->file = file;
    if (st->file && st->file->content && st->file->content[0])
        editor_set_text(&st->ed, st->file->content);
    else
        editor_set_text(&st->ed, "My notes\n--------\n\n");

    w->user = st;
    w->on_event = notes_event;
    w->on_update = notes_update;
    w->on_draw = notes_draw;
    w->on_close = notes_close;
    return w;
}

window_t *notes_window_create(int x, int y) {
    vfs_init();
    vnode_t *notes = vfs_mkdir(vfs_mkdir(vfs_mkdir(vfs_root(), "home"), "user"), "notes");
    return notes_make(x, y, vfs_create(notes, "scratch.txt"));
}

window_t *notes_open_file(int x, int y, vnode_t *file) {
    return notes_make(x, y, file);
}
