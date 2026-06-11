#include "pci.h"
#include "io.h"
#include "console.h"

static u32 pci_read(u8 bus, u8 dev, u8 fn, u8 off)
{
    u32 addr = 0x80000000u | ((u32)bus << 16) | ((u32)dev << 11)
             | ((u32)fn << 8) | (off & 0xFC);
    outl(0xCF8, addr);
    return inl(0xCFC);
}

static void pci_write(u8 bus, u8 dev, u8 fn, u8 off, u32 val)
{
    u32 addr = 0x80000000u | ((u32)bus << 16) | ((u32)dev << 11)
             | ((u32)fn << 8) | (off & 0xFC);
    outl(0xCF8, addr);
    outl(0xCFC, val);
}

bool pci_find_device(u16 vendor, u16 device, pci_dev_t *out)
{
    u32 want = (u32)vendor | ((u32)device << 16);
    for (u8 bus = 0; bus < 8; bus++)
        for (u8 dev = 0; dev < 32; dev++)
            for (u8 fn = 0; fn < 8; fn++) {
                if (pci_read(bus, dev, fn, 0) != want)
                    continue;
                out->bus = bus;
                out->dev = dev;
                out->fn = fn;
                out->bar[0] = pci_read(bus, dev, fn, 0x10);
                out->bar[1] = pci_read(bus, dev, fn, 0x14);
                return true;
            }
    return false;
}

void pci_enable_master(const pci_dev_t *d)
{
    u32 cmd = pci_read(d->bus, d->dev, d->fn, 0x04);
    pci_write(d->bus, d->dev, d->fn, 0x04, cmd | 0x07);
}

static const char *class_name(u8 cls, u8 sub)
{
    switch (cls) {
    case 0x00: return "Legacy";
    case 0x01:
        switch (sub) {
        case 0x01: return "IDE controller";
        case 0x06: return "SATA controller";
        default:   return "Storage controller";
        }
    case 0x02: return "Network controller";
    case 0x03: return "Display controller";
    case 0x04: return "Multimedia device";
    case 0x05: return "Memory controller";
    case 0x06:
        switch (sub) {
        case 0x00: return "Host bridge";
        case 0x01: return "ISA bridge";
        case 0x04: return "PCI-PCI bridge";
        default:   return "Bridge";
        }
    case 0x0C: return "Serial bus controller";
    case 0x0D: return "Wireless controller";
    default:   return "Device";
    }
}

static void pci_report(u8 bus, u8 dev, u8 fn)
{
    u32 id = pci_read(bus, dev, fn, 0x00);
    if ((id & 0xFFFF) == 0xFFFF)
        return;
    u32 cls = pci_read(bus, dev, fn, 0x08);
    kprintf("  %02x:%02x.%u  %04x:%04x  %s\n",
            bus, dev, fn, id & 0xFFFF, id >> 16,
            class_name((cls >> 24) & 0xFF, (cls >> 16) & 0xFF));
}

void pci_scan(void)
{
    kprint("PCI devices:\n");
    for (u8 bus = 0; bus < 8; bus++) {
        for (u8 dev = 0; dev < 32; dev++) {
            u32 id = pci_read(bus, dev, 0, 0x00);
            if ((id & 0xFFFF) == 0xFFFF)
                continue;
            pci_report(bus, dev, 0);
            u32 hdr = pci_read(bus, dev, 0, 0x0C);
            if ((hdr >> 16) & 0x80)            /* multifunction */
                for (u8 fn = 1; fn < 8; fn++)
                    pci_report(bus, dev, fn);
        }
    }
}
