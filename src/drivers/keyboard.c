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

static int g_shift, g_caps, g_ext, g_ctrl;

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
    if (g_ext) {
        g_ext = 0;
        if (sc == 0x1D) { g_ctrl = 1; return; }   /* right ctrl down */
        if (sc == 0x9D) { g_ctrl = 0; return; }   /* right ctrl up   */
        if (sc & 0x80) return;                     /* extended release */
        input_event_t e = {0};
        e.type = EV_KEY_DOWN;
        switch (sc) {
        case 0x48: e.key = KEY_UP; break;
        case 0x50: e.key = KEY_DOWN; break;
        case 0x4B: e.key = KEY_LEFT; break;
        case 0x4D: e.key = KEY_RIGHT; break;
        case 0x53: e.key = KEY_DELETE; break;
        case 0x47: e.key = KEY_HOME; break;
        case 0x4F: e.key = KEY_END; break;
        default: return;
        }
        push(e);
        return;
    }

    if (sc == 0x2A || sc == 0x36) { g_shift = 1; return; }
    if (sc == 0xAA || sc == 0xB6) { g_shift = 0; return; }
    if (sc == 0x1D) { g_ctrl = 1; return; }      /* left ctrl down */
    if (sc == 0x9D) { g_ctrl = 0; return; }      /* left ctrl up   */
    if (sc == 0x38) { input_event_t e = {0}; e.type = EV_KEY_DOWN; e.key = KEY_ALT; push(e); return; }
    if (sc == 0xB8) { input_event_t e = {0}; e.type = EV_KEY_UP;   e.key = KEY_ALT; push(e); return; }
    if (sc == 0x3A) { g_caps ^= 1; return; }
    if (sc & 0x80) return; /* break code */

    input_event_t e = {0};
    e.type = EV_KEY_DOWN;
    switch (sc) {
    case 0x1C: e.key = KEY_ENTER; break;
    case 0x0E: e.key = KEY_BACKSPACE; break;
    case 0x0F: e.key = KEY_TAB; e.ch = '\t'; break;
    case 0x01: e.key = KEY_ESC; break;
    case 0x3B: e.key = KEY_F1; break;
    case 0x3C: e.key = KEY_F2; break;
    case 0x3D: e.key = KEY_F3; break;
    case 0x3E: e.key = KEY_F4; break;
    case 0x3F: e.key = KEY_F5; break;
    case 0x40: e.key = KEY_F6; break;
    case 0x41: e.key = KEY_F7; break;
    default: {
        char c = g_shift ? kmap_shift[sc] : kmap[sc];
        if (c == 0) return;
        if (g_ctrl) {
            char lower = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
            if (lower >= 'a' && lower <= 'z') {
                e.ch = (char)(lower - 'a' + 1);  /* Ctrl+A..Z -> 1..26 */
                e.key = (unsigned char)e.ch;
                push(e);
                return;
            }
        }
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
