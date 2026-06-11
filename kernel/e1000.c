/* Intel e1000 (82540EM) network driver, polled. */
#include "e1000.h"
#include "pci.h"
#include "paging.h"
#include "heap.h"
#include "string.h"

#define NRX 32
#define NTX 8
#define RXBUF 2048

typedef struct {
    u64 addr;
    u16 len, csum;
    u8 status, err;
    u16 special;
} __attribute__((packed)) rx_desc_t;

typedef struct {
    u64 addr;
    u16 len;
    u8 cso, cmd, status, css;
    u16 special;
} __attribute__((packed)) tx_desc_t;

static volatile u32 *mm;
static rx_desc_t rx[NRX] __attribute__((aligned(16)));
static tx_desc_t tx[NTX] __attribute__((aligned(16)));
static u8 *rxbuf[NRX];
static u8 *txbuf[NTX];
static u32 rx_tail, tx_tail;
static u8 mac[6];
static bool present;

static u32 rd(u32 reg)         { return mm[reg / 4]; }
static void wr(u32 reg, u32 v) { mm[reg / 4] = v; }

static u16 eeprom_read(u8 addr)
{
    wr(0x14, 1 | ((u32)addr << 8));
    for (int i = 0; i < 100000; i++) {
        u32 v = rd(0x14);
        if (v & (1 << 4))
            return v >> 16;
    }
    return 0;
}

bool e1000_init(void)
{
    pci_dev_t dev;
    if (!pci_find_device(0x8086, 0x100E, &dev))
        return false;
    pci_enable_master(&dev);

    u32 base = dev.bar[0] & ~0xFu;
    paging_map_mmio(base);
    mm = (volatile u32 *)base;

    /* MAC: receive-address registers, falling back to the EEPROM */
    u32 ral = rd(0x5400), rah = rd(0x5404);
    if (ral) {
        memcpy(mac, &ral, 4);
        mac[4] = rah & 0xFF;
        mac[5] = (rah >> 8) & 0xFF;
    } else {
        for (int i = 0; i < 3; i++) {
            u16 w = eeprom_read(i);
            mac[i * 2] = w & 0xFF;
            mac[i * 2 + 1] = w >> 8;
        }
        memcpy(&ral, mac, 4);
        wr(0x5400, ral);
        wr(0x5404, (mac[4] | (mac[5] << 8)) | (1u << 31));
    }

    for (int i = 0; i < 128; i++)
        wr(0x5200 + i * 4, 0);           /* multicast table */
    wr(0xD8, 0xFFFFFFFF);                /* mask all interrupts: we poll */

    for (int i = 0; i < NRX; i++) {
        rxbuf[i] = kmalloc(RXBUF);
        rx[i].addr = (u32)rxbuf[i];
        rx[i].status = 0;
    }
    wr(0x2800, (u32)rx);                 /* RDBAL */
    wr(0x2804, 0);
    wr(0x2808, NRX * sizeof(rx_desc_t)); /* RDLEN */
    wr(0x2810, 0);                       /* RDH */
    wr(0x2818, NRX - 1);                 /* RDT */
    rx_tail = NRX - 1;
    wr(0x100, (1 << 1) | (1 << 15) | (1 << 26));   /* RCTL: EN | BAM | SECRC */

    for (int i = 0; i < NTX; i++) {
        txbuf[i] = kmalloc(RXBUF);
        tx[i].addr = (u32)txbuf[i];
        tx[i].status = 1;                /* done */
    }
    wr(0x3800, (u32)tx);                 /* TDBAL */
    wr(0x3804, 0);
    wr(0x3808, NTX * sizeof(tx_desc_t)); /* TDLEN */
    wr(0x3810, 0);                       /* TDH */
    wr(0x3818, 0);                       /* TDT */
    tx_tail = 0;
    wr(0x400, (1 << 1) | (1 << 3) | (15 << 4) | (0x40 << 12));   /* TCTL */

    wr(0x0, rd(0x0) | (1 << 6));         /* CTRL: set link up */
    present = true;
    return true;
}

const u8 *e1000_mac(void) { return mac; }

int e1000_send(const void *frame, u32 len)
{
    if (!present || len > RXBUF)
        return -1;
    tx_desc_t *d = &tx[tx_tail];
    memcpy(txbuf[tx_tail], frame, len);
    d->len = len;
    d->cso = d->css = 0;
    d->cmd = 0x0B;                       /* EOP | IFCS | RS */
    d->status = 0;
    tx_tail = (tx_tail + 1) % NTX;
    wr(0x3818, tx_tail);
    for (int i = 0; i < 1000000; i++)
        if (d->status & 1)
            return 0;
    return -1;
}

int e1000_recv(void *buf, u32 cap)
{
    if (!present)
        return 0;
    u32 next = (rx_tail + 1) % NRX;
    if (!(rx[next].status & 1))
        return 0;
    u32 len = rx[next].len;
    if (len > cap)
        len = cap;
    memcpy(buf, rxbuf[next], len);
    rx[next].status = 0;
    wr(0x2818, next);                    /* hand the descriptor back */
    rx_tail = next;
    return len;
}
