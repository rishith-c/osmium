#include "filemanager.h"
#include "vfs.h"
#include "launcher.h"
#include "storage.h"
#include "gfx.h"
#include "mem.h"

#define HEADER_H 24
#define ROW_H    18
#define LIST_W   210

#define FM_BG       rgb(240, 241, 245)
#define FM_HEADER   rgb(56, 92, 152)
#define FM_SEL      rgb(196, 214, 246)
#define FM_TEXT     rgb(30, 32, 40)
#define FM_DIRTEXT  rgb(40, 70, 150)
#define FM_PREVIEW  rgb(250, 250, 252)

typedef struct {
    vnode_t *cur;
    vnode_t *preview;
    int      sel;
    vnode_t *drag_src;   /* file armed for drag-to-move (NULL = none) */
    bool     dragging;   /* moved since press */
    int      over_row;   /* row under cursor while dragging, -1 = none */
    bool     renaming;   /* inline rename in progress */
    vnode_t *ren_target;
    char     ren_buf[VFS_NAME_MAX];
    int      ren_len;
} fm_state_t;

/* number of visible rows: optional ".." then children */
static int has_up(fm_state_t *st) { return st->cur->parent != NULL ? 1 : 0; }
static int row_count(fm_state_t *st) { return has_up(st) + st->cur->child_count; }

/* map a visible row index to a child, or NULL for the ".." row */
static vnode_t *row_node(fm_state_t *st, int row, bool *is_up) {
    *is_up = false;
    if (has_up(st)) {
        if (row == 0) { *is_up = true; return NULL; }
        row -= 1;
    }
    if (row < 0 || row >= st->cur->child_count) return NULL;
    return st->cur->children[row];
}

static void build_path(vnode_t *n, char *out, int cap) {
    /* collect names from n up to root */
    const char *names[16];
    int depth = 0;
    for (vnode_t *p = n; p && depth < 16; p = p->parent)
        if (p->name[0]) names[depth++] = p->name;
    int o = 0;
    if (depth == 0) { if (cap > 1) out[o++] = '/'; }
    for (int i = depth - 1; i >= 0; i--) {
        if (o < cap - 1) out[o++] = '/';
        for (const char *c = names[i]; *c && o < cap - 1; c++) out[o++] = *c;
    }
    out[o] = 0;
}

/* toolbar buttons, right-aligned in the header: 0=+Dir 1=+File 2=Del 3=Ren */
#define TB_N 4
static void tb_btn(int i, int *x, int *y, int *w, int *h) {
    *w = 30; *h = HEADER_H - 6; *y = 3;
    *x = LIST_W - 6 - (TB_N - i) * (*w + 3);
}

/* pick a name not already used in dir: base[ext], base1[ext], base2[ext], ... */
static void uniq_name(vnode_t *dir, const char *base, const char *ext, char *out) {
    for (int i = 0; i < 100; i++) {
        int o = 0;
        for (const char *p = base; *p; p++) out[o++] = *p;
        if (i) { char t[6]; int n = 0, v = i; while (v) { t[n++] = (char)('0' + v % 10); v /= 10; } while (n) out[o++] = t[--n]; }
        for (const char *p = ext; *p; p++) out[o++] = *p;
        out[o] = 0;
        if (!vfs_find(dir, out)) return;
    }
}

/* which list row is at content-y my, or -1 */
static int row_at(fm_state_t *st, int mx, int my) {
    if (mx >= LIST_W || my < HEADER_H) return -1;
    int row = (my - HEADER_H) / ROW_H;
    return (row >= 0 && row < row_count(st)) ? row : -1;
}

static void fm_event(window_t *w, const input_event_t *ev) {
    fm_state_t *st = (fm_state_t *)w->user;

    if (st->renaming && ev->type == EV_KEY_DOWN) {      /* inline rename edit */
        if (ev->key == KEY_ENTER) {
            if (st->ren_len > 0 && vfs_rename(st->ren_target, st->ren_buf)) { storage_save_vfs(); notify("Renamed"); }
            st->renaming = false;
        } else if (ev->key == KEY_ESC) {
            st->renaming = false;
        } else if (ev->key == KEY_BACKSPACE) {
            if (st->ren_len > 0) st->ren_buf[--st->ren_len] = 0;
        } else if (ev->ch >= 32 && ev->ch < 127 && st->ren_len < VFS_NAME_MAX - 1) {
            st->ren_buf[st->ren_len++] = ev->ch; st->ren_buf[st->ren_len] = 0;
        }
        return;
    }

    if (ev->type == EV_MOUSE_BUTTON && ev->button == MOUSE_LEFT && ev->pressed) {
        st->drag_src = NULL; st->dragging = false; st->over_row = -1;
        st->renaming = false;                           /* a click cancels any rename */

        if (ev->mx < LIST_W && ev->my < HEADER_H) {     /* toolbar buttons */
            for (int i = 0; i < TB_N; i++) {
                int bx, by, bw, bh; tb_btn(i, &bx, &by, &bw, &bh);
                if (ev->mx >= bx && ev->mx < bx + bw && ev->my >= by && ev->my < by + bh) {
                    char nm[VFS_NAME_MAX];
                    if (i == 0) { uniq_name(st->cur, "folder", "", nm); vfs_mkdir(st->cur, nm); notify("New folder"); }
                    else if (i == 1) { uniq_name(st->cur, "untitled", ".txt", nm); vfs_create(st->cur, nm); notify("New file"); }
                    else if (i == 2) {
                        if (st->preview && st->preview->parent == st->cur) {
                            vfs_remove(st->preview); st->preview = NULL; st->sel = 0; notify("Deleted");
                        }
                    } else {                            /* i == 3: start inline rename */
                        if (st->preview && st->preview->parent == st->cur) {
                            st->renaming = true; st->ren_target = st->preview;
                            int k = 0; for (; st->preview->name[k] && k < VFS_NAME_MAX - 1; k++) st->ren_buf[k] = st->preview->name[k];
                            st->ren_buf[k] = 0; st->ren_len = k;
                        }
                        return;
                    }
                    storage_save_vfs();
                    return;
                }
            }
            return;
        }

        int row = row_at(st, ev->mx, ev->my);
        if (row < 0) return;
        st->sel = row;
        bool is_up; vnode_t *n = row_node(st, row, &is_up);
        if (is_up) {
            if (st->cur->parent) { st->cur = st->cur->parent; st->sel = 0; st->preview = NULL; }
        } else if (n && n->is_dir) {
            st->cur = n; st->sel = 0; st->preview = NULL;
        } else if (n) {
            st->drag_src = n;   /* a file: arm drag; click/open decided on release */
        }
        return;
    }

    if (ev->type == EV_MOUSE_MOVE && st->drag_src) {
        st->dragging = true;
        st->over_row = row_at(st, ev->mx, ev->my);
        return;
    }

    if (ev->type == EV_MOUSE_BUTTON && ev->button == MOUSE_LEFT && !ev->pressed) {
        if (st->drag_src && st->dragging) {           /* drop: move onto a folder / ".." */
            vnode_t *target = NULL;
            if (st->over_row >= 0) {
                bool is_up; vnode_t *n = row_node(st, st->over_row, &is_up);
                if (is_up) target = st->cur->parent;
                else if (n && n->is_dir) target = n;
            }
            if (target && vfs_move(st->drag_src, target)) {
                storage_save_vfs();
                notify("Moved file");
                st->preview = NULL; st->sel = 0;
            }
        } else if (st->drag_src) {                    /* no movement: it was a click */
            if (st->preview == st->drag_src) open_file(st->drag_src);
            else st->preview = st->drag_src;
        }
        st->drag_src = NULL; st->dragging = false; st->over_row = -1;
        return;
    }
}

static void fm_draw(window_t *w) {
    fm_state_t *st = (fm_state_t *)w->user;
    surface_t *s = &w->content;
    gfx_clear(s, FM_BG);

    /* header / path */
    gfx_fill_rect(s, 0, 0, s->width, HEADER_H, FM_HEADER);
    char path[128];
    build_path(st->cur, path, sizeof(path));
    gfx_text(s, 8, (HEADER_H - FONT_H) / 2, path, rgb(255, 255, 255));

    /* toolbar buttons: new folder / new file / delete */
    static const char *blbl[TB_N] = { "+D", "+F", "Del", "Ren" };
    for (int i = 0; i < TB_N; i++) {
        int bx, by, bw, bh; tb_btn(i, &bx, &by, &bw, &bh);
        gfx_fill_rect(s, bx, by, bw, bh, rgb(80, 116, 176));
        gfx_rect(s, bx, by, bw, bh, rgb(180, 200, 230));
        int tw = (int)kstrlen(blbl[i]) * FONT_W;
        gfx_text(s, bx + (bw - tw) / 2, by + (bh - FONT_H) / 2, blbl[i], rgb(255, 255, 255));
    }

    /* divider between list and preview */
    gfx_vline(s, LIST_W, HEADER_H, s->height - HEADER_H, rgb(210, 212, 220));

    /* list */
    int n = row_count(st);
    for (int row = 0; row < n; row++) {
        int y = HEADER_H + row * ROW_H;
        if (y + ROW_H > s->height) break;
        if (row == st->sel) gfx_fill_rect(s, 0, y, LIST_W, ROW_H, FM_SEL);

        bool is_up;
        vnode_t *node = row_node(st, row, &is_up);
        const char *icon;
        const char *name;
        uint32_t col = FM_TEXT;
        char sizebuf[16];
        sizebuf[0] = 0;
        if (is_up) { icon = "[..]"; name = ""; }
        else if (node->is_dir) { icon = "[D]"; name = node->name; col = FM_DIRTEXT; }
        else {
            icon = "[F]"; name = node->name;
            int sz = vfs_file_size(node);
            /* small itoa */
            int v = sz, k = 0; char tmp[12];
            if (v == 0) tmp[k++] = '0';
            while (v) { tmp[k++] = (char)('0' + v % 10); v /= 10; }
            int j = 0; for (int q = k - 1; q >= 0; q--) sizebuf[j++] = tmp[q];
            sizebuf[j++] = 'b'; sizebuf[j] = 0;
        }
        gfx_text(s, 8, y + (ROW_H - FONT_H) / 2, icon, col);
        gfx_text(s, 8 + 4 * FONT_W, y + (ROW_H - FONT_H) / 2, name, col);
        if (sizebuf[0])
            gfx_text(s, LIST_W - 8 - (int)kstrlen(sizebuf) * FONT_W,
                     y + (ROW_H - FONT_H) / 2, sizebuf, rgb(120, 124, 134));
    }

    /* drop-target highlight while dragging a file onto a folder */
    if (st->dragging && st->over_row >= 0) {
        bool is_up; vnode_t *t = row_node(st, st->over_row, &is_up);
        if (is_up || (t && t->is_dir)) {
            int y = HEADER_H + st->over_row * ROW_H;
            gfx_rect(s, 0, y, LIST_W, ROW_H, rgb(40, 120, 220));
            gfx_rect(s, 1, y + 1, LIST_W - 2, ROW_H - 2, rgb(40, 120, 220));
        }
    }

    /* inline rename field over the selected row */
    if (st->renaming) {
        int ry = HEADER_H + st->sel * ROW_H;
        gfx_fill_rect(s, 0, ry, LIST_W, ROW_H, rgb(255, 255, 255));
        gfx_rect(s, 0, ry, LIST_W, ROW_H, rgb(40, 120, 220));
        gfx_text(s, 4, ry + (ROW_H - FONT_H) / 2, st->ren_buf, rgb(0, 0, 0));
        gfx_fill_rect(s, 4 + st->ren_len * FONT_W, ry + 3, 1, ROW_H - 6, rgb(0, 0, 0)); /* caret */
    }

    /* preview pane */
    int px = LIST_W + 1;
    gfx_fill_rect(s, px, HEADER_H, s->width - px, s->height - HEADER_H, FM_PREVIEW);
    if (st->preview && st->preview->content) {
        gfx_text(s, px + 8, HEADER_H + 6, st->preview->name, rgb(20, 22, 30));
        gfx_hline(s, px + 8, HEADER_H + 6 + FONT_H + 2, s->width - px - 16, rgb(220, 222, 230));
        int tx = px + 8, ty = HEADER_H + 6 + FONT_H + 8;
        int x = tx, y = ty;
        for (const char *c = st->preview->content; *c; c++) {
            if (*c == '\n' || x > s->width - FONT_W) { x = tx; y += FONT_H; if (*c == '\n') continue; }
            if (y > s->height - FONT_H) break;
            gfx_char(s, x, y, *c, rgb(40, 44, 52));
            x += FONT_W;
        }
    } else {
        gfx_text(s, px + 8, HEADER_H + 10, "click a file to preview;", rgb(150, 154, 164));
        gfx_text(s, px + 8, HEADER_H + 10 + FONT_H, "click again to open it", rgb(150, 154, 164));
    }
}

static void fm_close(window_t *w) { kfree(w->user); }

window_t *filemanager_window_create(int x, int y) {
    vfs_init();
    window_t *w = window_create("Files", 460, 320, x, y);
    if (!w) return NULL;
    fm_state_t *st = (fm_state_t *)kmalloc(sizeof(fm_state_t));
    kmemset(st, 0, sizeof(*st));
    st->cur = vfs_root();
    w->user = st;
    w->on_event = fm_event;
    w->on_draw = fm_draw;
    w->on_close = fm_close;
    return w;
}
