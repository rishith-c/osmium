#ifndef OSMIUM_IDT_H
#define OSMIUM_IDT_H

#include "types.h"

struct registers {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t int_no, err_code;
    uint64_t rip, cs, rflags, rsp, ss;
};

typedef void (*irq_handler_t)(struct registers *);

void idt_init(void);
void irq_install(int irq, irq_handler_t handler);  /* irq 0..15 */

#endif /* OSMIUM_IDT_H */
