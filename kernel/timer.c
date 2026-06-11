#include "timer.h"
#include "idt.h"
#include "io.h"
#include "task.h"

static volatile u32 ticks;

static void timer_irq(regs_t *r)
{
    UNUSED(r);
    ticks++;
}

void timer_init(void)
{
    u32 divisor = 1193182 / TIMER_HZ;
    outb(0x43, 0x36);                   /* channel 0, lo/hi, square wave */
    outb(0x40, divisor & 0xFF);
    outb(0x40, (divisor >> 8) & 0xFF);
    irq_register(0, timer_irq);
}

u32 timer_ticks(void)          { return ticks; }
u32 timer_uptime_seconds(void) { return ticks / TIMER_HZ; }

void sleep_ms(u32 ms)
{
    if (task_started) {
        task_sleep_ms(ms);
        return;
    }
    u32 target = ticks + (ms * TIMER_HZ + 999) / 1000;
    while (ticks < target)
        hlt();
}

void beep(u32 freq_hz, u32 ms)
{
    if (freq_hz < 20)
        freq_hz = 20;
    u32 divisor = 1193182 / freq_hz;
    outb(0x43, 0xB6);                   /* channel 2, lo/hi, square wave */
    outb(0x42, divisor & 0xFF);
    outb(0x42, (divisor >> 8) & 0xFF);
    outb(0x61, inb(0x61) | 0x03);       /* gate + speaker on */
    sleep_ms(ms);
    outb(0x61, inb(0x61) & ~0x03);
}
