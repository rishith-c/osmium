#include "mouse.h"
#include "idt.h"
#include "pic.h"
#include "io.h"

#define PS2_DATA 0x60
#define PS2_CMD  0x64
#define PS2_STAT 0x64

#define MOUSE_RING 128
static volatile input_event_t g_ring[MOUSE_RING];
static volatile uint32_t g_head, g_tail;

static int g_x, g_y, g_w = 1024, g_h = 768;
static uint8_t g_packet[3];
static int g_phase;
static int g_buttons; /* bit0 left, bit1 right, bit2 middle */

static void push(input_event_t e) {
    uint32_t nt = (g_tail + 1) % MOUSE_RING;
    if (nt == g_head) return;
    g_ring[g_tail] = e;
    g_tail = nt;
}

static void wait_write(void) { for (int i = 0; i < 100000; i++) if (!(inb(PS2_STAT) & 2)) return; }
static void wait_read(void)  { for (int i = 0; i < 100000; i++) if (inb(PS2_STAT) & 1) return; }

static void mouse_write(uint8_t b) {
    wait_write(); outb(PS2_CMD, 0xD4);   /* next byte goes to mouse */
    wait_write(); outb(PS2_DATA, b);
    wait_read();  (void)inb(PS2_DATA);   /* consume ACK (0xFA) */
}

static void mouse_irq(struct registers *r) {
    (void)r;
    uint8_t b = inb(PS2_DATA);
    switch (g_phase) {
    case 0:
        if (!(b & 0x08)) return;  /* sync: bit3 must be set on byte 0 */
        g_packet[0] = b; g_phase = 1; break;
    case 1:
        g_packet[1] = b; g_phase = 2; break;
    case 2: {
        g_packet[2] = b; g_phase = 0;
        uint8_t flags = g_packet[0];
        if (flags & 0xC0) break;  /* x/y overflow -> drop packet */

        int dx = (int)g_packet[1] - ((flags & 0x10) ? 256 : 0);
        int dy = (int)g_packet[2] - ((flags & 0x20) ? 256 : 0);

        g_x += dx;
        g_y -= dy;             /* screen y grows downward */
        if (g_x < 0) g_x = 0; if (g_x >= g_w) g_x = g_w - 1;
        if (g_y < 0) g_y = 0; if (g_y >= g_h) g_y = g_h - 1;

        input_event_t mv = {0};
        mv.type = EV_MOUSE_MOVE; mv.mx = g_x; mv.my = g_y;
        push(mv);

        int nb = flags & 0x07;
        int changed = nb ^ g_buttons;
        static const int bit[3] = {0x01, 0x02, 0x04};
        static const int btn[3] = {MOUSE_LEFT, MOUSE_RIGHT, MOUSE_MIDDLE};
        for (int i = 0; i < 3; i++) {
            if (changed & bit[i]) {
                input_event_t e = {0};
                e.type = EV_MOUSE_BUTTON; e.mx = g_x; e.my = g_y;
                e.button = btn[i]; e.pressed = (nb & bit[i]) ? 1 : 0;
                push(e);
            }
        }
        g_buttons = nb;
        break;
    }
    }
}

void mouse_set_bounds(int w, int h) {
    g_w = w; g_h = h;
    g_x = w / 2; g_y = h / 2;
}

void mouse_init(void) {
    wait_write(); outb(PS2_CMD, 0xA8);          /* enable aux device */

    wait_write(); outb(PS2_CMD, 0x20);          /* read config byte */
    wait_read();  uint8_t cfg = inb(PS2_DATA);
    cfg |= 0x02;                                 /* enable IRQ12      */
    cfg &= ~0x20;                                /* enable mouse clock */
    wait_write(); outb(PS2_CMD, 0x60);          /* write config byte */
    wait_write(); outb(PS2_DATA, cfg);

    mouse_write(0xF6);   /* set defaults */
    mouse_write(0xF4);   /* enable data reporting */

    irq_install(12, mouse_irq);
    pic_clear_mask(2);   /* cascade */
    pic_clear_mask(12);
}

bool mouse_poll(input_event_t *out) {
    if (g_head == g_tail) return false;
    *out = g_ring[g_head];
    g_head = (g_head + 1) % MOUSE_RING;
    return true;
}
