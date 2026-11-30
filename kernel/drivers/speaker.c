#include <types.h>
#include <drivers/speaker.h>

static uint8_t spk_inb(uint16_t port)
{
    uint8_t val;
    __asm__ volatile("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

static void spk_outb(uint16_t port, uint8_t val)
{
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

void speaker_on(uint32_t freq)
{
    uint32_t div = 1193182 / freq;
    uint8_t p;

    if (freq == 0) freq = 1;
    spk_outb(0x43, 0xB6);
    spk_outb(0x42, (uint8_t)(div & 0xFF));
    spk_outb(0x42, (uint8_t)((div >> 8) & 0xFF));

    p = spk_inb(0x61);
    spk_outb(0x61, (uint8_t)(p | 3));
}

void speaker_off(void)
{
    uint8_t p = spk_inb(0x61);
    spk_outb(0x61, (uint8_t)(p & 0xFC));
}

void speaker_note(uint32_t freq, int loops)
{
    volatile int i;
    speaker_on(freq);
    for (i = 0; i < loops; i++) { }
    speaker_off();
}