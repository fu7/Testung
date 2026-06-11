#include "power.h"
#include "io.h"
#include "timer.h"
#include "console.h"
#include "disk.h"

void power_reboot(void)
{
    disk_sync();
    kprint("rebooting...\n");
    sleep_ms(100);
    u8 t = 0x02;
    while (t & 0x02)
        t = inb(0x64);
    outb(0x64, 0xFE);                    /* 8042 CPU reset pulse */
    for (;;)
        hlt();
}

void power_shutdown(void)
{
    disk_sync();
    kprint("powering off...\n");
    sleep_ms(100);
    outw(0x604, 0x2000);                 /* QEMU */
    outw(0x4004, 0x3400);                /* VirtualBox */
    outw(0xB004, 0x2000);                /* Bochs / older QEMU */
    kprint("shutdown not supported by this hypervisor; halting.\n");
    cli();
    for (;;)
        hlt();
}
