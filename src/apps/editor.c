#include "editor.h"
#include "gfx.h"
#include "mem.h"
#include "clipboard.h"

#define LINE_MIN 16

static int slen(const char *s) { return (int)kstrlen(s); }

static char *line_alloc(int cap) {
    char *b = (char *)kmalloc(cap);
    b[0] = 0;
    return b;
}

static void line_ensure(editor_t *ed, int i, int need) {
    if (ed->cap[i] >= need) return;
    int nc = ed->cap[i] ? ed->cap[i] : LINE_MIN;
    while (nc < need) nc *= 2;
    char *nb = (char *)kmalloc(nc);
    int n = slen(ed->lines[i]);
    for (int k = 0; k <= n; k++) nb[k] = ed->lines[i][k];
    kfree(ed->lines[i]);
    ed->lines[i] = nb; ed->cap[i] = nc;
}

void editor_init(editor_t *ed) {
    kmemset(ed, 0, sizeof(*ed));
    ed->lines[0] = line_alloc(LINE_MIN);
    ed->cap[0] = LINE_MIN;
    ed->nlines = 1;
}

void editor_free(editor_t *ed) {
    for (int i = 0; i < ed->nlines; i++) kfree(ed->lines[i]);
    ed->nlines = 0;
}

void editor_set_text(editor_t *ed, const char *text) {
    editor_free(ed);
    ed->nlines = 0; ed->cx = ed->cy = ed->scroll = 0;
    int start = 0, i = 0;
    for (;; i++) {
        if (text[i] == '\n' || text[i] == 0) {
            int len = i - start;
            if (ed->nlines >= ED_MAX_LINES) break;
            int idx = ed->nlines++;
            ed->cap[idx] = len + 1 < LINE_MIN ? LINE_MIN : len + 1;
            ed->lines[idx] = (char *)kmalloc(ed->cap[idx]);
            for (int k = 0; k < len; k++) ed->lines[idx][k] = text[start + k];
            ed->lines[idx][len] = 0;
            start = i + 1;
            if (text[i] == 0) break;
        }
    }
    if (ed->nlines == 0) { ed->lines[0] = line_alloc(LINE_MIN); ed->cap[0] = LINE_MIN; ed->nlines = 1; }
}

char *editor_get_text(editor_t *ed) {
    int total = 0;
    for (int i = 0; i < ed->nlines; i++) total += slen(ed->lines[i]) + 1;
    char *out = (char *)kmalloc(total + 1);
    int o = 0;
    for (int i = 0; i < ed->nlines; i++) {
        for (char *c = ed->lines[i]; *c; c++) out[o++] = *c;
        if (i < ed->nlines - 1) out[o++] = '\n';
    }
    out[o] = 0;
    return out;
}

static void insert_char(editor_t *ed, char c) {
    char *line = ed->lines[ed->cy];
    int len = slen(line);
    line_ensure(ed, ed->cy, len + 2);
    line = ed->lines[ed->cy];
    for (int k = len; k >= ed->cx; k--) line[k + 1] = line[k];
    line[ed->cx] = c;
    ed->cx++;
}

static void split_line(editor_t *ed) {
    if (ed->nlines >= ED_MAX_LINES) return;
    for (int i = ed->nlines; i > ed->cy + 1; i--) {
        ed->lines[i] = ed->lines[i - 1];
        ed->cap[i] = ed->cap[i - 1];
    }
    ed->nlines++;
    char *cur = ed->lines[ed->cy];
    int len = slen(cur);
    int tail = len - ed->cx;
    int ncap = tail + 1 < LINE_MIN ? LINE_MIN : tail + 1;
    char *nl = (char *)kmalloc(ncap);
    for (int k = 0; k < tail; k++) nl[k] = cur[ed->cx + k];
    nl[tail] = 0;
    cur[ed->cx] = 0;
    ed->lines[ed->cy + 1] = nl;
    ed->cap[ed->cy + 1] = ncap;
    ed->cy++; ed->cx = 0;
}

static void delete_line(editor_t *ed, int idx) {
    kfree(ed->lines[idx]);
    for (int i = idx; i < ed->nlines - 1; i++) {
        ed->lines[i] = ed->lines[i + 1];
        ed->cap[i] = ed->cap[i + 1];
    }
    ed->nlines--;
}

static void backspace(editor_t *ed) {
    if (ed->cx > 0) {
        char *line = ed->lines[ed->cy];
        int len = slen(line);
        for (int k = ed->cx - 1; k < len; k++) line[k] = line[k + 1];
        ed->cx--;
    } else if (ed->cy > 0) {
        int prev = ed->cy - 1;
        int plen = slen(ed->lines[prev]);
        int clen = slen(ed->lines[ed->cy]);
        line_ensure(ed, prev, plen + clen + 1);
        for (int k = 0; k <= clen; k++) ed->lines[prev][plen + k] = ed->lines[ed->cy][k];
        delete_line(ed, ed->cy);
        ed->cy = prev; ed->cx = plen;
    }
}

static void del_forward(editor_t *ed) {
    char *line = ed->lines[ed->cy];
    int len = slen(line);
    if (ed->cx < len) {
        for (int k = ed->cx; k < len; k++) line[k] = line[k + 1];
    } else if (ed->cy < ed->nlines - 1) {
        int clen = slen(ed->lines[ed->cy + 1]);
        line_ensure(ed, ed->cy, len + clen + 1);
        for (int k = 0; k <= clen; k++) ed->lines[ed->cy][len + k] = ed->lines[ed->cy + 1][k];
        delete_line(ed, ed->cy + 1);
    }
}

static void clamp_cx(editor_t *ed) {
    int len = slen(ed->lines[ed->cy]);
    if (ed->cx > len) ed->cx = len;
}

void editor_key(editor_t *ed, const input_event_t *ev) {
    if (ev->type != EV_KEY_DOWN) return;
    switch (ev->key) {
    case KEY_ENTER: split_line(ed); break;
    case KEY_BACKSPACE: backspace(ed); break;
    case KEY_DELETE: del_forward(ed); break;
    case KEY_LEFT:
        if (ed->cx > 0) ed->cx--;
        else if (ed->cy > 0) { ed->cy--; ed->cx = slen(ed->lines[ed->cy]); }
        break;
    case KEY_RIGHT: {
        int len = slen(ed->lines[ed->cy]);
        if (ed->cx < len) ed->cx++;
        else if (ed->cy < ed->nlines - 1) { ed->cy++; ed->cx = 0; }
        break;
    }
    case KEY_UP: if (ed->cy > 0) { ed->cy--; clamp_cx(ed); } break;
    case KEY_DOWN: if (ed->cy < ed->nlines - 1) { ed->cy++; clamp_cx(ed); } break;
    case KEY_HOME: ed->cx = 0; break;
    case KEY_END: ed->cx = slen(ed->lines[ed->cy]); break;
    case KEY_TAB: for (int i = 0; i < 4; i++) insert_char(ed, ' '); break;
    case 3:  /* Ctrl+C: copy current line */
        clipboard_set(ed->lines[ed->cy], slen(ed->lines[ed->cy]));
        break;
    case 24: /* Ctrl+X: cut current line */
        clipboard_set(ed->lines[ed->cy], slen(ed->lines[ed->cy]));
        if (ed->nlines > 1) { delete_line(ed, ed->cy); if (ed->cy >= ed->nlines) ed->cy = ed->nlines - 1; }
        else ed->lines[0][0] = 0;
        ed->cx = 0;
        break;
    case 22: { /* Ctrl+V: paste clipboard at cursor */
        const char *c = clipboard_get();
        for (int i = 0; c[i]; i++) {
            if (c[i] == '\n') split_line(ed);
            else insert_char(ed, c[i]);
        }
        break;
    }
    default:
        if (ev->ch >= 32 && ev->ch < 127) insert_char(ed, ev->ch);
        break;
    }
}

void editor_update(editor_t *ed, double dt) { ed->blink += dt; }

void editor_draw(editor_t *ed, surface_t *s, int x, int y, int w, int h,
                 uint32_t bg, uint32_t fg, bool focused) {
    gfx_fill_rect(s, x, y, w, h, bg);
    int rows = h / FONT_H;
    if (ed->cy < ed->scroll) ed->scroll = ed->cy;
    if (ed->cy >= ed->scroll + rows) ed->scroll = ed->cy - rows + 1;

    int gutter = 4 * FONT_W;   /* line numbers */
    for (int r = 0; r < rows; r++) {
        int li = ed->scroll + r;
        if (li >= ed->nlines) break;
        int ly = y + r * FONT_H;
        /* line number */
        char num[6]; int v = li + 1, k = 0; char tmp[6];
        if (v == 0) tmp[k++] = '0';
        while (v) { tmp[k++] = (char)('0' + v % 10); v /= 10; }
        int j = 0; for (int q = k - 1; q >= 0; q--) num[j++] = tmp[q]; num[j] = 0;
        gfx_text(s, x + (3 - (int)kstrlen(num)) * FONT_W + 2, ly, num, rgb(110, 116, 130));

        int cx = x + gutter;
        for (char *c = ed->lines[li]; *c && cx < x + w - FONT_W; c++, cx += FONT_W)
            gfx_char(s, cx, ly, *c, fg);
    }
    /* cursor */
    if (focused && (ed->blink - (int)ed->blink) < 0.5) {
        int cr = ed->cy - ed->scroll;
        if (cr >= 0 && cr < rows) {
            int curx = x + gutter + ed->cx * FONT_W;
            gfx_fill_rect(s, curx, y + cr * FONT_H, 2, FONT_H, fg);
        }
    }
}
