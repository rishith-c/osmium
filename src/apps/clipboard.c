#include "clipboard.h"
#include "mem.h"

static char *g_buf;
static int   g_len, g_cap;

void clipboard_set(const char *text, int len) {
    if (len < 0) len = 0;
    if (len + 1 > g_cap) {
        kfree(g_buf);
        g_cap = len + 1;
        g_buf = (char *)kmalloc(g_cap);
    }
    for (int i = 0; i < len; i++) g_buf[i] = text[i];
    g_buf[len] = 0;
    g_len = len;
}

const char *clipboard_get(void) { return g_buf ? g_buf : ""; }
int clipboard_len(void) { return g_len; }
