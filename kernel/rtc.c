#include "rtc.h"
#include "io.h"

static u8 cmos(u8 reg)
{
    outb(0x70, reg);
    return inb(0x71);
}

static u8 bcd_to_bin(u8 v)
{
    return (v & 0x0F) + (v >> 4) * 10;
}

rtc_time_t rtc_read(void)
{
    rtc_time_t t;

    while (cmos(0x0A) & 0x80) ;        /* wait for update-in-progress to clear */

    t.second = cmos(0x00);
    t.minute = cmos(0x02);
    t.hour   = cmos(0x04);
    t.day    = cmos(0x07);
    t.month  = cmos(0x08);
    u8 year  = cmos(0x09);
    u8 status_b = cmos(0x0B);

    if (!(status_b & 0x04)) {          /* BCD mode */
        t.second = bcd_to_bin(t.second);
        t.minute = bcd_to_bin(t.minute);
        t.hour   = bcd_to_bin(t.hour & 0x7F) | (t.hour & 0x80);
        t.day    = bcd_to_bin(t.day);
        t.month  = bcd_to_bin(t.month);
        year     = bcd_to_bin(year);
    }
    if (!(status_b & 0x02)) {          /* 12-hour mode */
        u8 pm = t.hour & 0x80;
        t.hour &= 0x7F;
        if (pm)
            t.hour = (t.hour % 12) + 12;
        else if (t.hour == 12)
            t.hour = 0;
    }
    t.year = 2000 + year;
    return t;
}
