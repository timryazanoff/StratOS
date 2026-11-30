#ifndef RIGA_PIC_H
#define RIGA_PIC_H

#include <types.h>

#define PIC_MASTER_CMD  0x20
#define PIC_MASTER_DATA 0x21
#define PIC_SLAVE_CMD   0xA0
#define PIC_SLAVE_DATA  0xA1

#define PIC_EOI         0x20

#define IRQ_BASE        32

void pic_init(void);
void pic_mask_all(void);
void pic_unmask(uint8_t irq);
void pic_send_eoi(uint8_t irq);

#endif /* RIGA_PIC_H */