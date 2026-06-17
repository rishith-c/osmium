#include "idt.h"
#include "pic.h"
#include "serial.h"
#include "io.h"

struct idt_entry {
    uint16_t off_lo;
    uint16_t selector;
    uint8_t  ist;
    uint8_t  type_attr;
    uint16_t off_mid;
    uint32_t off_hi;
    uint32_t zero;
} __attribute__((packed));

struct idtr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

static struct idt_entry g_idt[256];
static struct idtr      g_idtr;

extern uint64_t isr_stub_table[];        /* from isr_stubs.S */

static irq_handler_t g_irq_handlers[16];

static void set_gate(int vec, uint64_t handler) {
    g_idt[vec].off_lo = handler & 0xFFFF;
    g_idt[vec].selector = 0x08;          /* kernel code segment */
    g_idt[vec].ist = 0;
    g_idt[vec].type_attr = 0x8E;         /* present, ring0, 64-bit interrupt gate */
    g_idt[vec].off_mid = (handler >> 16) & 0xFFFF;
    g_idt[vec].off_hi = (handler >> 32) & 0xFFFFFFFF;
    g_idt[vec].zero = 0;
}

void irq_install(int irq, irq_handler_t handler) {
    if (irq >= 0 && irq < 16) g_irq_handlers[irq] = handler;
}

static const char *exc_name(uint64_t n) {
    switch (n) {
    case 0: return "divide-by-zero";
    case 6: return "invalid opcode";
    case 8: return "double fault";
    case 13: return "general protection fault";
    case 14: return "page fault";
    default: return "exception";
    }
}

/* Called from isr_common with a pointer to the saved register frame. */
void isr_dispatch(struct registers *r) {
    if (r->int_no < 32) {
        serial_puts("\n*** CPU EXCEPTION: ");
        serial_puts(exc_name(r->int_no));
        serial_puts(" (vec=");
        serial_putdec(r->int_no);
        serial_puts(" err=");
        serial_puthex(r->err_code);
        serial_puts(" rip=");
        serial_puthex(r->rip);
        serial_puts(") - halting ***\n");
        for (;;) { cli(); hlt(); }
    } else if (r->int_no < 48) {
        int irq = (int)r->int_no - 32;
        if (g_irq_handlers[irq]) g_irq_handlers[irq](r);
        pic_send_eoi(irq);
    }
}

void idt_init(void) {
    for (int i = 0; i < 48; i++) set_gate(i, isr_stub_table[i]);
    g_idtr.limit = sizeof(g_idt) - 1;
    g_idtr.base = (uint64_t)&g_idt;
    __asm__ volatile("lidt %0" : : "m"(g_idtr));
}
