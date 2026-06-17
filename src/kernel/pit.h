#ifndef OSMIUM_PIT_H
#define OSMIUM_PIT_H

#include "types.h"

void     pit_init(uint32_t hz);   /* program channel 0; installs IRQ0 handler */
uint64_t pit_ticks_ms(void);      /* milliseconds since boot */

#endif /* OSMIUM_PIT_H */
