#ifndef OSMIUM_PIC_H
#define OSMIUM_PIC_H

#include "types.h"

void pic_remap(void);          /* move IRQs to vectors 0x20-0x2F */
void pic_send_eoi(int irq);
void pic_set_mask(int irq);
void pic_clear_mask(int irq);

#endif /* OSMIUM_PIC_H */
