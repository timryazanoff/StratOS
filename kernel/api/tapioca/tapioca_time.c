#include <api/tapioca/tapioca_time.h>

/* ==========================================
 * CMOS HARDWARE BRIDGES
 * ========================================== */
static inline uint8_t cmos_read(uint8_t reg) {
    uint8_t val;
    /* AT&T Syntax: outb source (%al), dest ($0x70) */
    __asm__ volatile("outb %0, $0x70" : : "a"(reg));
    /* AT&T Syntax: inb source ($0x71), dest (%al) */
    __asm__ volatile("inb $0x71, %0" : "=a"(val));
    return val;
}

static inline uint8_t bcd_to_bin(uint8_t v) {
    return (v & 0x0F) + ((v >> 4) * 10);
}

/* ==========================================
 * PUBLIC API: GET TIME
 * ========================================== */
void strat_time_get(strat_time_t *t) {
    if (!t) return;

    /* Read raw CMOS registers */
    uint8_t sec   = cmos_read(0x00);
    uint8_t min   = cmos_read(0x02);
    uint8_t hour  = cmos_read(0x04);
    uint8_t day   = cmos_read(0x07);
    uint8_t month = cmos_read(0x08);
    uint8_t year  = cmos_read(0x09);
    uint8_t status = cmos_read(0x0B);

    /* Check Status Register B to see if data is in BCD or Binary */
    if (!(status & 0x04)) {
        sec   = bcd_to_bin(sec);
        min   = bcd_to_bin(min);
        hour  = bcd_to_bin(hour & 0x7F); /* Mask out the PM bit for BCD conversion */
        day   = bcd_to_bin(day);
        month = bcd_to_bin(month);
        year  = bcd_to_bin(year);
    }

    /* Check Status Register B to see if clock is in 12-hour or 24-hour format */
    if (!(status & 0x02)) {
        /* 12-hour mode */
        if (hour & 0x80) {
            hour = ((hour & 0x7F) % 12) + 12; /* PM */
        } else if (hour == 12) {
            hour = 0; /* 12 AM is 0 in 24-hour format */
        }
    }

    t->second = sec;
    t->minute = min;
    t->hour   = hour;
    t->day    = day;
    t->month  = month;
    t->year   = 2000 + year; /* Assuming 21st Century */
}