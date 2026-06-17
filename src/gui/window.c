#include "window.h"
#include "mem.h"

window_t *window_create(const char *title, int content_w, int content_h,
                        int x, int y) {
    window_t *w = (window_t *)kmalloc(sizeof(window_t));
    if (!w) return NULL;
    kmemset(w, 0, sizeof(*w));
    w->title = title;
    w->content_w = content_w;
    w->content_h = content_h;
    w->x = x;
    w->y = y;
    w->visible = true;

    w->content.width = content_w;
    w->content.height = content_h;
    w->content.pitch = content_w;
    w->content.pixels = (uint32_t *)kmalloc((size_t)content_w * content_h * 4);
    if (!w->content.pixels) { kfree(w); return NULL; }
    kmemset(w->content.pixels, 0, (size_t)content_w * content_h * 4);
    return w;
}

void window_destroy(window_t *w) {
    if (!w) return;
    if (w->on_close) w->on_close(w);
    kfree(w->content.pixels);
    kfree(w);
}
