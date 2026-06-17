#include "serial.h"
#include "io.h"

#define COM1 0x3F8

void serial_init(void) {
    outb(COM1 + 1, 0x00); /* disable interrupts */
    outb(COM1 + 3, 0x80); /* enable DLAB */
    outb(COM1 + 0, 0x03); /* divisor low (38400 baud) */
    outb(COM1 + 1, 0x00); /* divisor high */
    outb(COM1 + 3, 0x03); /* 8 bits, no parity, one stop */
    outb(COM1 + 2, 0xC7); /* enable FIFO, clear, 14-byte threshold */
    outb(COM1 + 4, 0x0B); /* IRQs enabled, RTS/DSR set */
}

static int tx_empty(void) { return inb(COM1 + 5) & 0x20; }

void serial_putc(char c) {
    if (c == '\n') { while (!tx_empty()) {} outb(COM1, '\r'); }
    while (!tx_empty()) {}
    outb(COM1, (uint8_t)c);
}

void serial_puts(const char *s) {
    for (; *s; s++) serial_putc(*s);
}

void serial_puthex(uint64_t v) {
    static const char hx[] = "0123456789ABCDEF";
    serial_puts("0x");
    for (int i = 60; i >= 0; i -= 4) serial_putc(hx[(v >> i) & 0xF]);
}

void serial_putdec(uint64_t v) {
    char buf[21];
    int i = 20;
    buf[i--] = 0;
    if (v == 0) { serial_putc('0'); return; }
    while (v && i >= 0) { buf[i--] = (char)('0' + v % 10); v /= 10; }
    serial_puts(&buf[i + 1]);
}
