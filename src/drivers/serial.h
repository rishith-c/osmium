#ifndef OSMIUM_SERIAL_H
#define OSMIUM_SERIAL_H

#include "types.h"

void serial_init(void);
void serial_putc(char c);
void serial_puts(const char *s);
void serial_puthex(uint64_t v);
void serial_putdec(uint64_t v);

#endif /* OSMIUM_SERIAL_H */
