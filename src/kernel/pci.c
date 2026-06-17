#include "pci.h"
#include "io.h"

#define PCI_ADDR 0xCF8
#define PCI_DATA 0xCFC

static uint32_t cfg_addr(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off) {
    return 0x80000000u | ((uint32_t)bus << 16) | ((uint32_t)slot << 11) |
           ((uint32_t)func << 8) | (off & 0xFC);
}

static uint32_t pci_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off) {
    outl(PCI_ADDR, cfg_addr(bus, slot, func, off));
    return inl(PCI_DATA);
}

uint16_t pci_read16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off) {
    uint32_t v = pci_read32(bus, slot, func, off);
    return (uint16_t)((v >> ((off & 2) * 8)) & 0xFFFF);
}

void pci_write16(uint8_t bus, uint8_t slot, uint8_t func, uint8_t off, uint16_t val) {
    uint32_t cur = pci_read32(bus, slot, func, off);
    int shift = (off & 2) * 8;
    cur = (cur & ~(0xFFFFu << shift)) | ((uint32_t)val << shift);
    outl(PCI_ADDR, cfg_addr(bus, slot, func, off));
    outl(PCI_DATA, cur);
}

pci_dev_t pci_find(uint16_t vendor, uint16_t device) {
    pci_dev_t d = {0};
    for (int bus = 0; bus < 256; bus++) {
        for (int slot = 0; slot < 32; slot++) {
            for (int func = 0; func < 8; func++) {
                uint32_t id = pci_read32((uint8_t)bus, (uint8_t)slot, (uint8_t)func, 0x00);
                uint16_t ven = id & 0xFFFF;
                if (ven == 0xFFFF) { if (func == 0) break; else continue; }
                uint16_t dev = (id >> 16) & 0xFFFF;
                if (ven == vendor && dev == device) {
                    d.bus = (uint8_t)bus; d.slot = (uint8_t)slot; d.func = (uint8_t)func;
                    d.vendor = ven; d.device = dev;
                    d.bar0 = pci_read32((uint8_t)bus, (uint8_t)slot, (uint8_t)func, 0x10) & 0xFFFFFFF0u;
                    d.found = true;
                    return d;
                }
            }
        }
    }
    return d;
}

void pci_enable_bus_master(const pci_dev_t *d) {
    uint16_t cmd = pci_read16(d->bus, d->slot, d->func, 0x04);
    cmd |= (1 << 0) | (1 << 1) | (1 << 2); /* IO + MEM + bus master */
    pci_write16(d->bus, d->slot, d->func, 0x04, cmd);
}
