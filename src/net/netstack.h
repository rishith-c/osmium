#ifndef OSMIUM_NETSTACK_H
#define OSMIUM_NETSTACK_H

#include "types.h"

/* Bring up the bare-metal network stack: e1000 + DHCP + gateway ARP.
 * Safe to call once at boot; uses bounded timeouts so it never hangs. */
void net_baremetal_init(uint64_t hhdm_offset);

#endif /* OSMIUM_NETSTACK_H */
