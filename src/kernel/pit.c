#include "pit.h"
#include "idt.h"
#include "pic.h"
#include "io.h"

#define PIT_CH0  0x40
#define PIT_CMD  0x43
#define PIT_BASE 1193182u

static volatile uint64_t g_ticks;     /* counts at `g_hz` */
static uint32_t          g_hz = 1000;

static void pit_irq(struct registers *r) {
    (void)r;
    g_ticks++;
}

void pit_init(uint32_t hz) {
    g_hz = hz;
    uint32_t divisor = PIT_BASE / hz;
    outb(PIT_CMD, 0x36);                       /* ch0, lo/hi, mode 3 */
    outb(PIT_CH0, (uint8_t)(divisor & 0xFF));
    outb(PIT_CH0, (uint8_t)((divisor >> 8) & 0xFF));
    irq_install(0, pit_irq);
    pic_clear_mask(0);
}

uint64_t pit_ticks_ms(void) {
    /* g_ticks increments g_hz times/sec; convert to ms */
    return g_ticks * 1000u / g_hz;
}
