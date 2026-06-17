#include "keyboard.h"
#include "idt.h"
#include "pic.h"
#include "io.h"

/* US scancode set 1 -> ASCII (make codes only). 0 = no printable char. */
static const char kmap[128] = {
    0,    0,   '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', 0,   0,
    'q',  'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', 0,   0,   'a', 's',
    'd',  'f', 'g', 'h', 'j', 'k', 'l', ';', '\'','`', 0,   '\\','z', 'x', 'c', 'v',
    'b',  'n', 'm', ',', '.', '/', 0,   '*', 0,   ' ', 0,   0,   0,   0,   0,   0,
};
static const char kmap_shift[128] = {
    0,    0,   '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', 0,   0,
    'Q',  'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', 0,   0,   'A', 'S',
    'D',  'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~', 0,   '|', 'Z', 'X', 'C', 'V',
    'B',  'N', 'M', '<', '>', '?', 0,   '*', 0,   ' ', 0,   0,   0,   0,   0,   0,
};

#define KBD_RING 64
static volatile input_event_t g_ring[KBD_RING];
static volatile uint32_t g_head, g_tail;

static int g_shift, g_caps, g_ext;

static void push(input_event_t e) {
    uint32_t nt = (g_tail + 1) % KBD_RING;
    if (nt == g_head) return; /* full, drop */
    g_ring[g_tail] = e;
    g_tail = nt;
}

static void kbd_irq(struct registers *r) {
    (void)r;
    uint8_t sc = inb(0x60);

    if (sc == 0xE0) { g_ext = 1; return; }
    if (g_ext) { g_ext = 0; return; } /* ignore extended keys for now */

    if (sc == 0x2A || sc == 0x36) { g_shift = 1; return; }
    if (sc == 0xAA || sc == 0xB6) { g_shift = 0; return; }
    if (sc == 0x3A) { g_caps ^= 1; return; }
    if (sc & 0x80) return; /* break code */

    input_event_t e = {0};
    e.type = EV_KEY_DOWN;
    switch (sc) {
    case 0x1C: e.key = KEY_ENTER; break;
    case 0x0E: e.key = KEY_BACKSPACE; break;
    case 0x0F: e.key = KEY_TAB; e.ch = '\t'; break;
    case 0x01: e.key = KEY_ESC; break;
    default: {
        char c = g_shift ? kmap_shift[sc] : kmap[sc];
        if (c == 0) return;
        /* caps lock affects letters only */
        if (((g_caps && !g_shift) || (!g_caps && g_shift)) && c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
        else if (g_caps && g_shift && c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
        e.ch = c;
        e.key = (unsigned char)c;
    }
    }
    push(e);
}

void keyboard_init(void) {
    irq_install(1, kbd_irq);
    pic_clear_mask(1);
    /* drain any pending byte */
    while (inb(0x64) & 1) (void)inb(0x60);
}

bool keyboard_poll(input_event_t *out) {
    if (g_head == g_tail) return false;
    *out = g_ring[g_head];
    g_head = (g_head + 1) % KBD_RING;
    return true;
}
