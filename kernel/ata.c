/* ATA PIO driver, primary master (the boot disk). */
#include "ata.h"
#include "io.h"

#define IO_BASE   0x1F0
#define REG_DATA  (IO_BASE + 0)
#define REG_SECN  (IO_BASE + 2)
#define REG_LBA0  (IO_BASE + 3)
#define REG_LBA1  (IO_BASE + 4)
#define REG_LBA2  (IO_BASE + 5)
#define REG_DRIVE (IO_BASE + 6)
#define REG_CMD   (IO_BASE + 7)
#define REG_STAT  (IO_BASE + 7)
#define REG_CTL   0x3F6

#define ST_ERR  0x01
#define ST_DRQ  0x08
#define ST_BSY  0x80

static bool present;
static u32 total_sectors;

static void io_delay(void)
{
    for (int i = 0; i < 4; i++)
        inb(REG_CTL);
}

static int wait_busy_clear(void)
{
    for (int i = 0; i < 1000000; i++) {
        u8 s = inb(REG_STAT);
        if (!(s & ST_BSY))
            return 0;
    }
    return -1;
}

static int wait_drq(void)
{
    for (int i = 0; i < 1000000; i++) {
        u8 s = inb(REG_STAT);
        if (s & ST_ERR)
            return -1;
        if (!(s & ST_BSY) && (s & ST_DRQ))
            return 0;
    }
    return -1;
}

bool ata_init(void)
{
    outb(REG_CTL, 0x02);                /* nIEN: no IRQs, we poll */
    outb(REG_DRIVE, 0xA0);              /* master */
    io_delay();
    outb(REG_SECN, 0);
    outb(REG_LBA0, 0);
    outb(REG_LBA1, 0);
    outb(REG_LBA2, 0);
    outb(REG_CMD, 0xEC);                /* IDENTIFY */
    io_delay();

    if (inb(REG_STAT) == 0)
        return false;
    if (wait_drq() != 0)
        return false;

    u16 id[256];
    for (int i = 0; i < 256; i++)
        id[i] = inw(REG_DATA);

    total_sectors = id[60] | ((u32)id[61] << 16);
    present = total_sectors > 0;
    return present;
}

u32 ata_sectors(void) { return present ? total_sectors : 0; }

static int setup(u32 lba, u8 cmd)
{
    if (wait_busy_clear() != 0)
        return -1;
    outb(REG_DRIVE, 0xE0 | ((lba >> 24) & 0x0F));
    io_delay();
    outb(REG_SECN, 1);
    outb(REG_LBA0, lba & 0xFF);
    outb(REG_LBA1, (lba >> 8) & 0xFF);
    outb(REG_LBA2, (lba >> 16) & 0xFF);
    outb(REG_CMD, cmd);
    return wait_drq();
}

int ata_read(u32 lba, u32 count, void *buf)
{
    if (!present)
        return -1;
    u16 *p = buf;
    for (u32 s = 0; s < count; s++) {
        if (setup(lba + s, 0x20) != 0)
            return -1;
        for (int i = 0; i < 256; i++)
            *p++ = inw(REG_DATA);
    }
    return 0;
}

int ata_write(u32 lba, u32 count, const void *buf)
{
    if (!present)
        return -1;
    const u16 *p = buf;
    for (u32 s = 0; s < count; s++) {
        if (setup(lba + s, 0x30) != 0)
            return -1;
        for (int i = 0; i < 256; i++)
            outw(REG_DATA, *p++);
        if (wait_busy_clear() != 0)
            return -1;
    }
    outb(REG_CMD, 0xE7);                /* flush cache */
    wait_busy_clear();
    return 0;
}
