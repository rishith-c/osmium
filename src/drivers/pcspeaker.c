#include "sound.h"
#include "io.h"

/* PC speaker: PIT channel 2 in square-wave mode gated to the speaker (port 0x61
 * bits 0=gate, 1=data). QEMU outputs this to the host when started with
 * -audiodev ... -machine pcspk-audiodev=... */
#define PIT_CH2  0x42
#define PIT_CMD  0x43
#define SPK_PORT 0x61
#define PIT_BASE 1193182u

void sound_tone(int hz) {
    if (hz <= 0) { sound_off(); return; }
    uint32_t div = PIT_BASE / (uint32_t)hz;
    outb(PIT_CMD, 0xB6);                       /* ch2, lo/hi byte, mode 3 */
    outb(PIT_CH2, (uint8_t)(div & 0xFF));
    outb(PIT_CH2, (uint8_t)((div >> 8) & 0xFF));
    uint8_t t = inb(SPK_PORT);
    if ((t & 3) != 3) outb(SPK_PORT, t | 3);   /* enable gate + data */
}

void sound_off(void) {
    outb(SPK_PORT, inb(SPK_PORT) & ~3);
}
