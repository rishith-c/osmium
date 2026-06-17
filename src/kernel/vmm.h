#ifndef OSMIUM_VMM_H
#define OSMIUM_VMM_H

#include "types.h"

/* Map a physical MMIO range into the HHDM (Limine doesn't map device BARs).
 * Returns a usable virtual pointer (hhdm + phys). Maps with 2 MiB uncacheable
 * pages covering [phys, phys+size). */
void *mmio_map(uint64_t hhdm, uint64_t phys, uint64_t size);

#endif /* OSMIUM_VMM_H */
