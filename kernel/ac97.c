/* AC'97 audio (Intel 82801AA), PCM out with a buffer descriptor list. */
#include "ac97.h"
#include "pci.h"
#include "heap.h"
#include "string.h"
#include "timer.h"
#include "io.h"

#define RATE 48000
#define MAX_MS 1500
#define CHUNK 0x8000                     /* samples per BDL entry */

typedef struct {
    u32 addr;
    u16 samples;
    u16 flags;
} __attribute__((packed)) bdl_t;

static u16 nam, nabm;                    /* mixer + bus-master I/O bases */
static bool present;
static bdl_t bdl[32] __attribute__((aligned(8)));
static i16 *pcm;

bool ac97_present(void) { return present; }

bool ac97_init(void)
{
    pci_dev_t dev;
    if (!pci_find_device(0x8086, 0x2415, &dev))
        return false;
    pci_enable_master(&dev);
    nam  = dev.bar[0] & ~0x3;
    nabm = dev.bar[1] & ~0x3;

    outl(nabm + 0x2C, 0x02);             /* global control: cold reset off */
    for (volatile int i = 0; i < 100000; i++) ;
    outw(nam + 0x00, 0xFFFF);            /* codec reset */
    for (volatile int i = 0; i < 100000; i++) ;
    outw(nam + 0x02, 0x0000);            /* master volume: max */
    outw(nam + 0x18, 0x0000);            /* PCM out volume: max */

    pcm = kmalloc(RATE * 2 * 2 * MAX_MS / 1000);   /* stereo s16 */
    present = pcm != NULL;
    return present;
}

int ac97_tone(u32 freq_hz, u32 ms)
{
    if (!present)
        return -1;
    if (ms > MAX_MS)
        ms = MAX_MS;
    if (freq_hz < 20)
        freq_hz = 20;
    if (freq_hz > 12000)
        freq_hz = 12000;

    u32 frames = RATE * ms / 1000;
    u32 period = RATE / freq_hz;
    for (u32 i = 0; i < frames; i++) {
        i16 v = ((i % period) < period / 2) ? 5000 : -5000;
        /* fade in/out to avoid clicks */
        u32 edge = frames / 16 + 1;
        if (i < edge)
            v = v * (int)i / (int)edge;
        else if (frames - i < edge)
            v = v * (int)(frames - i) / (int)edge;
        pcm[i * 2] = v;
        pcm[i * 2 + 1] = v;
    }

    u32 samples = frames * 2;            /* s16 count, stereo */
    u32 nbdl = 0;
    u32 off = 0;
    while (samples && nbdl < 32) {
        u32 n = samples > CHUNK ? CHUNK : samples;
        bdl[nbdl].addr = (u32)(pcm + off);
        bdl[nbdl].samples = (u16)n;
        bdl[nbdl].flags = 0;
        off += n;
        samples -= n;
        nbdl++;
    }
    bdl[nbdl - 1].flags = 0x8000;        /* IOC on the last entry */

    outb(nabm + 0x1B, 0x02);             /* reset PCM-out box */
    for (volatile int i = 0; i < 10000; i++) ;
    outl(nabm + 0x10, (u32)bdl);         /* BDBAR */
    outb(nabm + 0x15, nbdl - 1);         /* last valid index */
    outw(nabm + 0x16, 0x1C);             /* clear status */
    outb(nabm + 0x1B, 0x01);             /* run */

    sleep_ms(ms + 30);
    outb(nabm + 0x1B, 0x00);             /* stop */
    return 0;
}
