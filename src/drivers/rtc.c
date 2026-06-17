#include "rtc.h"
#include "clock.h"
#include "io.h"

#define CMOS_ADDR 0x70
#define CMOS_DATA 0x71

static uint8_t cmos_read(uint8_t reg) {
    outb(CMOS_ADDR, reg);
    return inb(CMOS_DATA);
}

static int update_in_progress(void) { return cmos_read(0x0A) & 0x80; }

static uint8_t bcd2bin(uint8_t v) { return (uint8_t)((v & 0x0F) + ((v >> 4) * 10)); }

void rtc_init(void) { /* nothing to program; QEMU/BIOS init the RTC */ }

int clock_now(clock_time_t *t) {
    while (update_in_progress()) {}
    uint8_t sec, min, hour, day, mon, year;
    uint8_t lsec, lmin, lhour, lday, lmon, lyear;
    /* read twice until two consecutive reads agree (avoid rollover glitch) */
    sec = cmos_read(0x00); min = cmos_read(0x02); hour = cmos_read(0x04);
    day = cmos_read(0x07); mon = cmos_read(0x08); year = cmos_read(0x09);
    do {
        lsec = sec; lmin = min; lhour = hour; lday = day; lmon = mon; lyear = year;
        while (update_in_progress()) {}
        sec = cmos_read(0x00); min = cmos_read(0x02); hour = cmos_read(0x04);
        day = cmos_read(0x07); mon = cmos_read(0x08); year = cmos_read(0x09);
    } while (sec != lsec || min != lmin || hour != lhour ||
             day != lday || mon != lmon || year != lyear);

    uint8_t regB = cmos_read(0x0B);
    int is_pm = hour & 0x80;          /* 12-hour mode PM flag */

    if (!(regB & 0x04)) {             /* values are BCD -> convert */
        sec = bcd2bin(sec); min = bcd2bin(min);
        hour = bcd2bin((uint8_t)(hour & 0x7F));
        day = bcd2bin(day); mon = bcd2bin(mon); year = bcd2bin(year);
    } else {
        hour = hour & 0x7F;
    }

    if (!(regB & 0x02)) {             /* 12-hour clock -> normalize to 24h */
        hour = hour % 12;
        if (is_pm) hour += 12;
    }

    t->sec = sec; t->min = min; t->hour = hour;
    t->day = day; t->month = mon; t->year = 2000 + year;
    return 1;
}
