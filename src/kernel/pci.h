#ifndef OSMIUM_PCI_H
#define OSMIUM_PCI_H

#include "types.h"

typedef struct {
    uint8_t  bus, slot, func;
    uint16_t vendor, device;
    uint32_t bar0;       /* MMIO base (low bits masked off) */
    bool     found;
} pci_dev_t;

/* Scan the PCI bus for a device matching (vendor, device). */
pci_dev_t pci_find(uint16_t vendor, uint16_t device);

uint16_t pci_read16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off);
void     pci_write16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off, uint16_t v);
void     pci_enable_bus_master(const pci_dev_t *d);

#endif /* OSMIUM_PCI_H */
