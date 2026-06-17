#include "vmm.h"
#include "mem.h"

#define PG_PRESENT 0x1
#define PG_WRITE   0x2
#define PG_PWT     0x8     /* write-through */
#define PG_PCD     0x10    /* cache disable  */
#define PG_PS      0x80    /* 2 MiB page     */

static uint64_t g_hhdm;

static uint64_t *pv(uint64_t phys) { return (uint64_t *)(g_hhdm + phys); }

/* allocate a zeroed, 4 KiB-aligned page-table frame from the heap; returns phys */
static uint64_t alloc_table(void) {
    void *v = kmalloc(8192);
    uint64_t a = ((uint64_t)v + 0xFFF) & ~0xFFFULL;
    uint64_t *t = (uint64_t *)a;
    for (int i = 0; i < 512; i++) t[i] = 0;
    return a - g_hhdm;
}

void *mmio_map(uint64_t hhdm, uint64_t phys, uint64_t size) {
    g_hhdm = hhdm;
    uint64_t cr3;
    __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
    uint64_t pml4_phys = cr3 & ~0xFFFULL;

    uint64_t start = phys & ~0x1FFFFFULL;
    uint64_t end = (phys + size + 0x1FFFFF) & ~0x1FFFFFULL;

    for (uint64_t p = start; p < end; p += 0x200000) {
        uint64_t v = hhdm + p;
        uint64_t i4 = (v >> 39) & 0x1FF, i3 = (v >> 30) & 0x1FF, i2 = (v >> 21) & 0x1FF;

        uint64_t *pml4 = pv(pml4_phys);
        if (!(pml4[i4] & PG_PRESENT)) pml4[i4] = alloc_table() | PG_PRESENT | PG_WRITE;
        uint64_t *pdpt = pv(pml4[i4] & ~0xFFFULL);
        if (!(pdpt[i3] & PG_PRESENT)) pdpt[i3] = alloc_table() | PG_PRESENT | PG_WRITE;
        uint64_t *pd = pv(pdpt[i3] & ~0xFFFULL);
        pd[i2] = p | PG_PRESENT | PG_WRITE | PG_PS | PG_PCD | PG_PWT;

        __asm__ volatile("invlpg (%0)" : : "r"(v) : "memory");
    }
    return (void *)(hhdm + phys);
}
