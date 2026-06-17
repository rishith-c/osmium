#include "gdt.h"
#include "types.h"

struct gdt_entry {
    uint16_t limit_lo;
    uint16_t base_lo;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  gran;
    uint8_t  base_hi;
} __attribute__((packed));

struct gdtr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

static struct gdt_entry g_gdt[3];
static struct gdtr      g_gdtr;

static void set_entry(int i, uint8_t access, uint8_t gran) {
    g_gdt[i].limit_lo = 0xFFFF;
    g_gdt[i].base_lo = 0;
    g_gdt[i].base_mid = 0;
    g_gdt[i].access = access;
    g_gdt[i].gran = gran;
    g_gdt[i].base_hi = 0;
}

void gdt_init(void) {
    g_gdt[0] = (struct gdt_entry){0};
    set_entry(1, 0x9A, 0xAF); /* kernel code: present, ring0, exec, L=1 */
    set_entry(2, 0x92, 0xCF); /* kernel data: present, ring0, rw       */

    g_gdtr.limit = sizeof(g_gdt) - 1;
    g_gdtr.base = (uint64_t)&g_gdt;

    __asm__ volatile(
        "lgdt %0\n"
        "pushq $0x08\n"
        "leaq 1f(%%rip), %%rax\n"
        "pushq %%rax\n"
        "lretq\n"
        "1:\n"
        "mov $0x10, %%ax\n"
        "mov %%ax, %%ds\n"
        "mov %%ax, %%es\n"
        "mov %%ax, %%ss\n"
        "mov %%ax, %%fs\n"
        "mov %%ax, %%gs\n"
        :
        : "m"(g_gdtr)
        : "rax", "memory");
}
