#ifndef OSMIUM_E1000_H
#define OSMIUM_E1000_H

#include "types.h"

/* Intel 82540EM ("e1000") driver. Polled RX/TX (no IRQ). */
int  e1000_init(uint64_t hhdm_offset);   /* 1 on success, 0 if no NIC */
void e1000_get_mac(uint8_t mac[6]);
int  e1000_send(const void *data, uint16_t len);
int  e1000_poll(void *buf, uint16_t *len);  /* 1 if a frame was received */

#endif /* OSMIUM_E1000_H */
