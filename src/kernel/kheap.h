#ifndef OSMIUM_KHEAP_H
#define OSMIUM_KHEAP_H

#include "types.h"

void   kheap_init(void *base, size_t size);
size_t kheap_used(void);

#endif /* OSMIUM_KHEAP_H */
