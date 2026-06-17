#include "browser.h"
#include "net.h"
#include "gfx.h"
#include "mem.h"

#define BAR_H    26
#define STATUS_H 18
#define PAGE_CAP 220000
#define RAW_CAP  2700000      /* big enough for a rendered page image */
#define IMG_W    660          /* remote-render viewport width  */
#define IMG_H    1100         /* remote-render viewport height */

#define URL_MAX  240

#define COL_BAR   rgb(228, 230, 238)
#define COL_FIELD rgb(255, 255, 255)
#define COL_BTN   rgb(196, 202, 216)
#define COL_TEXT  rgb(24, 26, 34)
#define COL_PAGE  rgb(252, 252, 253)
#define COL_LINK  rgb(40, 90, 190)

typedef struct {
    char  url[URL_MAX + 1];
    int   url_len;
    char  title[128];
    char  status[180];
    char *page;       /* rendered plain text */
    int   page_len;
    int   scroll;     /* first visible wrapped line */
    char  hist[16][URL_MAX + 1];
    int   hist_n;     /* number of entries */
    int   hist_pos;   /* current index */
    /* image (remote-render) mode */
    bool      image_mode;
    uint32_t *img;
    int       img_w, img_h, img_scroll;
} browser_state_t;

/* ---- tiny helpers ---- */
static int b_isalnum(char c) { return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9'); }
static char b_lower(char c) { return (c>='A'&&c<='Z') ? (char)(c-'A'+'a') : c; }
static int tageq(const char *a, const char *b) { while (*a&&*b){ if(*a!=*b) return 0; a++; b++;} return *a==0&&*b==0; }

static void set_status(browser_state_t *st, const char *s) {
    int i=0; for(; s[i]&&i<179; i++) st->status[i]=s[i]; st->status[i]=0;
}

/* ---- decode a few HTML entities ---- */
static int decode_entity(const char *s, char *out) {
    /* s points just after '&'; returns chars consumed (incl ';'), sets *out */
    struct { const char *name; char ch; } ents[] = {
        {"amp;",'&'},{"lt;",'<'},{"gt;",'>'},{"quot;",'"'},{"#39;",'\''},
        {"apos;",'\''},{"nbsp;",' '},{"mdash;",'-'},{"ndash;",'-'},
        {"rsquo;",'\''},{"lsquo;",'\''},{"ldquo;",'"'},{"rdquo;",'"'},{"hellip;",'.'},
    };
    for (int i=0;i<(int)(sizeof(ents)/sizeof(ents[0]));i++) {
        const char *n=ents[i].name; int k=0;
        while (n[k] && s[k]==n[k]) k++;
        if (n[k]==0) { *out=ents[i].ch; return k; }
    }
    return 0;
}

/* ---- strip HTML to readable text; capture <title> ---- */
static void html_to_text(const char *src, char *dst, int cap, char *title, int tcap) {
    int o=0, skip=0; title[0]=0;
    for (const char *p=src; *p && o<cap-1;) {
        if (*p=='<') {
            const char *j=p+1; int close=0;
            if (*j=='/') { close=1; j++; }
            char name[16]; int n=0;
            while (*j && b_isalnum(*j) && n<15) name[n++]=b_lower(*j++);
            name[n]=0;
            const char *k=j; while (*k && *k!='>') k++;
            if (!close && tageq(name,"title")) {
                const char *t=(*k)?k+1:k; int tn=0;
                while (*t && *t!='<' && tn<tcap-1) { char c=*t++; title[tn++]=(c=='\n'||c=='\r')?' ':c; }
                title[tn]=0;
            }
            if (tageq(name,"script")||tageq(name,"style")) skip = !close;
            if (tageq(name,"br")||tageq(name,"p")||tageq(name,"div")||tageq(name,"tr")||
                tageq(name,"li")||tageq(name,"ul")||tageq(name,"ol")||tageq(name,"h1")||
                tageq(name,"h2")||tageq(name,"h3")||tageq(name,"h4")||tageq(name,"section")||
                tageq(name,"header")||tageq(name,"footer")||tageq(name,"article")||tageq(name,"nav")) {
                if (o>0 && dst[o-1]!='\n') dst[o++]='\n';
                if (!close && tageq(name,"li") && o<cap-3) { dst[o++]=' '; dst[o++]='-'; dst[o++]=' '; }
            }
            p = (*k) ? k+1 : k;
            continue;
        }
        if (skip) { p++; continue; }
        if (*p=='&') {
            char ch; int used=decode_entity(p+1,&ch);
            if (used) { dst[o++]=ch; p+=1+used; continue; }
        }
        char c=*p++;
        if (c=='\n'||c=='\r'||c=='\t'||c==' ') {
            if (o>0 && dst[o-1]!=' ' && dst[o-1]!='\n') dst[o++]=' ';
        } else dst[o++]=c;
    }
    dst[o]=0;
}

static void b_uitoa(int v, char *b) {
    int n = 0; char t[12];
    if (v <= 0) t[n++] = '0';
    while (v > 0) { t[n++] = (char)('0' + v % 10); v /= 10; }
    int j = 0; for (int i = n - 1; i >= 0; i--) b[j++] = t[i]; b[j] = 0;
}

/* Image mode: ask the host proxy to render st->url with a real browser and
 * return raw RGB ("OSIMG w h\n" + pixels), which we blit. */
static void load_image(browser_state_t *st) {
    if (!net_available()) { set_status(st, "no network backend"); return; }
    set_status(st, "rendering page (real browser on host)...");

    char rurl[URL_MAX + 96];
    int o = 0;
    const char *pre = "http://10.0.2.2:8080/render/";
    for (int i = 0; pre[i]; i++) rurl[o++] = pre[i];
    char num[12];
    b_uitoa(IMG_W, num); for (int i = 0; num[i]; i++) rurl[o++] = num[i]; rurl[o++] = '/';
    b_uitoa(IMG_H, num); for (int i = 0; num[i]; i++) rurl[o++] = num[i]; rurl[o++] = '/';
    rurl[o++] = '0'; rurl[o++] = '/';                       /* scroll-y = 0 */
    for (int i = 0; st->url[i] && o < (int)sizeof(rurl) - 1; i++) rurl[o++] = st->url[i];
    rurl[o] = 0;

    char *raw = (char *)kmalloc(RAW_CAP);
    int blen = 0; char err[96]; err[0] = 0;
    int code = net_fetch(rurl, raw, RAW_CAP, &blen, err, sizeof(err));
    if (code < 0 || blen < 16 || !(raw[0]=='O'&&raw[1]=='S'&&raw[2]=='I'&&raw[3]=='M'&&raw[4]=='G')) {
        kfree(raw);
        set_status(st, err[0] ? err : "render failed (is the host proxy running?)");
        return;
    }
    int p = 6, w = 0, h = 0;
    while (raw[p] >= '0' && raw[p] <= '9') w = w * 10 + (raw[p++] - '0');
    p++;
    while (raw[p] >= '0' && raw[p] <= '9') h = h * 10 + (raw[p++] - '0');
    while (raw[p] && raw[p] != '\n') p++;
    if (raw[p] == '\n') p++;
    long npix = (long)w * h;
    if (w <= 0 || h <= 0 || p + npix * 3 > blen) { kfree(raw); set_status(st, "render size error"); return; }
    kfree(st->img);
    st->img = (uint32_t *)kmalloc((size_t)npix * 4);
    for (long i = 0; i < npix; i++) {
        uint8_t r = (uint8_t)raw[p + i*3], g = (uint8_t)raw[p + i*3 + 1], b = (uint8_t)raw[p + i*3 + 2];
        st->img[i] = rgb(r, g, b);
    }
    st->img_w = w; st->img_h = h; st->img_scroll = 0;
    kfree(raw);
    set_status(st, "rendered - Up/Down scroll, [Img] toggles back to text");
}

static void load(browser_state_t *st, const char *url) {
    if (st->image_mode) { load_image(st); return; }
    if (!net_available()) { set_status(st, "no network backend"); return; }

    set_status(st, "loading...");
    char *raw = (char *)kmalloc(RAW_CAP);
    int blen=0; char err[96]; err[0]=0;
    int code = net_fetch(url, raw, RAW_CAP, &blen, err, sizeof(err));
    if (code < 0) {
        kfree(raw);
        char m[160]; int o=0; const char *pre="error: ";
        for (int i=0;pre[i];i++) m[o++]=pre[i];
        for (int i=0;err[i]&&o<159;i++) m[o++]=err[i];
        m[o]=0; set_status(st, m);
        st->page[0]=0; st->page_len=0; st->scroll=0;
        return;
    }
    html_to_text(raw, st->page, PAGE_CAP, st->title, sizeof(st->title));
    st->page_len = (int)kstrlen(st->page);
    st->scroll = 0;
    kfree(raw);

    char m[180]; int o=0;
    const char *pre="HTTP "; for(int i=0;pre[i];i++) m[o++]=pre[i];
    m[o++]=(char)('0'+(code/100)%10); m[o++]=(char)('0'+(code/10)%10); m[o++]=(char)('0'+code%10);
    m[o++]=' ';
    for(int i=0;st->title[i]&&o<179;i++) m[o++]=st->title[i];
    m[o]=0; set_status(st, m);
}

static void navigate(browser_state_t *st, const char *url) {
    /* set address bar */
    int i=0; for(; url[i]&&i<URL_MAX; i++) st->url[i]=url[i]; st->url[i]=0; st->url_len=i;
    load(st, url);
    /* push history (truncate forward) */
    if (st->hist_n==0 || kstrcmp(st->hist[st->hist_pos], url)!=0) {
        if (st->hist_n<16) {
            st->hist_pos = st->hist_n;
            int k=0; for(;url[k]&&k<URL_MAX;k++) st->hist[st->hist_pos][k]=url[k]; st->hist[st->hist_pos][k]=0;
            st->hist_n++;
        }
    }
}

static void go_back(browser_state_t *st) {
    if (st->hist_pos>0) {
        st->hist_pos--;
        const char *u=st->hist[st->hist_pos];
        int i=0; for(;u[i]&&i<URL_MAX;i++) st->url[i]=u[i]; st->url[i]=0; st->url_len=i;
        load(st, u);
    }
}

/* ---- layout: [<][R] then address field, status row, page ---- */
static void browser_event(window_t *w, const input_event_t *ev) {
    browser_state_t *st = (browser_state_t *)w->user;
    if (ev->type == EV_MOUSE_BUTTON && ev->button==MOUSE_LEFT && ev->pressed) {
        if (ev->my < BAR_H) {
            if (ev->mx < 28) { go_back(st); return; }
            if (ev->mx < 52) { if (st->url[0]) navigate(st, st->url); return; }  /* reload */
            if (ev->mx < 86) { st->image_mode = !st->image_mode;                  /* Txt/Img toggle */
                               if (st->url[0]) load(st, st->url); return; }
        }
        return;
    }
    if (ev->type != EV_KEY_DOWN) return;
    int step = st->image_mode ? 60 : 1;
    switch (ev->key) {
    case KEY_ENTER: if (st->url_len) navigate(st, st->url); break;
    case KEY_TAB:   /* toggle Txt/Img view mode and reload */
        st->image_mode = !st->image_mode;
        if (st->url[0]) load(st, st->url);
        break;
    case KEY_BACKSPACE: if (st->url_len>0) st->url[--st->url_len]=0; break;
    case KEY_UP:
        if (st->image_mode) { st->img_scroll -= step; if (st->img_scroll < 0) st->img_scroll = 0; }
        else if (st->scroll > 0) st->scroll--;
        break;
    case KEY_DOWN:
        if (st->image_mode) st->img_scroll += step;
        else st->scroll++;
        break;
    case KEY_HOME: st->scroll=0; st->img_scroll=0; break;
    default:
        if (ev->ch>=32 && ev->ch<127 && st->url_len<URL_MAX) {
            st->url[st->url_len++]=ev->ch; st->url[st->url_len]=0;
        }
        break;
    }
}

/* word-wrap render of page text from scroll line */
static void draw_page(browser_state_t *st, surface_t *s, int x, int y, int w, int h) {
    int cols = (w - 8) / FONT_W;
    if (cols < 8) cols = 8;
    int rows = h / FONT_H;
    int line = 0;          /* current wrapped line index */
    int ry = y;
    int col = 0;
    int drawn_rows = 0;

    /* We iterate words, wrapping; emit only lines >= scroll, stop after rows. */
    const char *p = st->page;
    char word[256];
    while (*p && drawn_rows < rows) {
        if (*p == '\n') { p++;
            if (line >= st->scroll) { ry += FONT_H; drawn_rows++; }
            line++; col = 0; continue;
        }
        if (*p == ' ') { p++; if (col>0 && col<cols) col++; continue; }
        int wn=0; while (*p && *p!=' ' && *p!='\n' && wn<255) word[wn++]=*p++;
        word[wn]=0;
        if (col + wn > cols && col > 0) { /* wrap */
            if (line >= st->scroll) { ry += FONT_H; drawn_rows++; }
            line++; col = 0;
            if (drawn_rows >= rows) break;
        }
        if (line >= st->scroll && drawn_rows < rows) {
            int wx = x + col * FONT_W;
            for (int i=0;i<wn;i++) gfx_char(s, wx + i*FONT_W, ry, word[i], COL_TEXT);
        }
        col += wn;
        if (col < cols) col++; /* trailing space */
    }
}

static void browser_draw(window_t *w) {
    browser_state_t *st = (browser_state_t *)w->user;
    surface_t *s = &w->content;
    gfx_clear(s, COL_PAGE);

    /* toolbar */
    gfx_fill_rect(s, 0, 0, s->width, BAR_H, COL_BAR);
    gfx_fill_rect(s, 4, 3, 20, BAR_H-6, COL_BTN);  gfx_text(s, 10, (BAR_H-FONT_H)/2, "<", COL_TEXT);
    gfx_fill_rect(s, 28, 3, 20, BAR_H-6, COL_BTN); gfx_text(s, 34, (BAR_H-FONT_H)/2, "R", COL_TEXT);
    /* Txt/Img mode toggle (shows current mode) */
    gfx_fill_rect(s, 52, 3, 32, BAR_H-6, st->image_mode ? rgb(70,150,90) : COL_BTN);
    gfx_text(s, 56, (BAR_H-FONT_H)/2, st->image_mode ? "Img" : "Txt",
             st->image_mode ? rgb(255,255,255) : COL_TEXT);
    /* address field */
    int fx=88, fw=s->width-fx-6;
    gfx_fill_rect(s, fx, 3, fw, BAR_H-6, COL_FIELD);
    gfx_rect(s, fx, 3, fw, BAR_H-6, rgb(150,156,168));
    int maxc=(fw-8)/FONT_W;
    int off = st->url_len > maxc ? st->url_len-maxc : 0;
    gfx_text(s, fx+4, (BAR_H-FONT_H)/2, st->url+off, COL_TEXT);
    if (w->focused) gfx_fill_rect(s, fx+4+(st->url_len-off)*FONT_W, 5, 2, BAR_H-10, COL_TEXT);

    /* status */
    gfx_fill_rect(s, 0, BAR_H, s->width, STATUS_H, rgb(240,241,245));
    gfx_text(s, 6, BAR_H+1, st->status, rgb(70,90,140));

    int py = BAR_H + STATUS_H;
    gfx_hline(s, 0, py, s->width, rgb(210,212,220));
    py += 1;
    if (st->image_mode) {
        gfx_fill_rect(s, 0, py, s->width, s->height - py, rgb(20, 20, 24));
        if (st->img) {
            int viewH = s->height - py;
            int x0 = (s->width - st->img_w) / 2; if (x0 < 0) x0 = 0;
            int maxscroll = st->img_h - viewH; if (maxscroll < 0) maxscroll = 0;
            if (st->img_scroll > maxscroll) st->img_scroll = maxscroll;
            for (int row = 0; row < viewH; row++) {
                int sy = row + st->img_scroll;
                if (sy < 0 || sy >= st->img_h) continue;
                const uint32_t *src = st->img + (size_t)sy * st->img_w;
                int cols = st->img_w; if (x0 + cols > s->width) cols = s->width - x0;
                uint32_t *dst = s->pixels + (size_t)(py + row) * s->pitch + x0;
                for (int c = 0; c < cols; c++) dst[c] = src[c];
            }
        }
    } else {
        draw_page(st, s, 6, py + 3, s->width - 10, s->height - py - 4);
    }
}

static void browser_close(window_t *w) {
    browser_state_t *st=(browser_state_t*)w->user;
    kfree(st->img); kfree(st->page); kfree(st);
}

static const char *HOME =
    "Osmium Browser\n"
    "\n"
    "Type a URL and press Enter. A bare name defaults to https://. Use < to go\n"
    "back, R to reload, Up/Down to scroll.\n"
    "\n"
    "Two view modes (toolbar [Txt]/[Img] button):\n"
    "  Txt - fast reader view (HTML fetched via the host TLS proxy, shown as text)\n"
    "  Img - a REAL rendered picture of the page. A headless Chromium on the host\n"
    "        renders it and streams the image here, so JS-heavy sites like\n"
    "        youtube.com actually show up. (The kernel can't run Chromium itself;\n"
    "        it displays what the host renders - a cloud/remote-browser model.)\n"
    "\n"
    "Try: youtube.com, https://en.wikipedia.org, https://www.google.com\n";

window_t *browser_window_create(int x, int y) {
    window_t *w = window_create("Browser", 700, 560, x, y);
    if (!w) return NULL;
    browser_state_t *st = (browser_state_t *)kmalloc(sizeof(browser_state_t));
    kmemset(st, 0, sizeof(*st));
    st->page = (char *)kmalloc(PAGE_CAP);
    kstrcpy(st->page, HOME);
    st->page_len = (int)kstrlen(st->page);
    kstrcpy(st->url, "https://www.google.com");
    st->url_len = (int)kstrlen(st->url);
    set_status(st, net_available() ? "ready" : "no network backend");

    w->user = st;
    w->on_event = browser_event;
    w->on_draw = browser_draw;
    w->on_close = browser_close;
    return w;
}
