#include "mouse.h"
#include "idt.h"
#include "io.h"

#define QSIZE 128

static volatile mouse_event_t queue[QSIZE];
static volatile u32 qhead, qtail;

static int mx, my, max_x, max_y;
static u8 cycle;
static u8 packet[3];

static void wait_write(void)
{
    for (int i = 0; i < 100000; i++)
        if (!(inb(0x64) & 2))
            return;
}

static void wait_read(void)
{
    for (int i = 0; i < 100000; i++)
        if (inb(0x64) & 1)
            return;
}

static void mouse_send(u8 cmd)
{
    wait_write();
    outb(0x64, 0xD4);
    wait_write();
    outb(0x60, cmd);
    wait_read();
    inb(0x60);                          /* eat the ACK */
}

static void push_event(void)
{
    u32 next = (qhead + 1) % QSIZE;
    if (next == qtail)
        return;
    queue[qhead].x = (i16)mx;
    queue[qhead].y = (i16)my;
    queue[qhead].buttons = packet[0] & 7;
    qhead = next;
}

static void mouse_irq(regs_t *r)
{
    UNUSED(r);
    u8 status = inb(0x64);
    if (!(status & 1))
        return;
    u8 b = inb(0x60);
    if (!(status & 0x20))               /* byte came from the keyboard */
        return;

    if (cycle == 0 && !(b & 0x08))      /* resync on bad first byte */
        return;
    packet[cycle++] = b;
    if (cycle < 3)
        return;
    cycle = 0;

    if (packet[0] & 0xC0)               /* overflow: drop the packet */
        return;

    int dx = packet[1] - ((packet[0] & 0x10) ? 256 : 0);
    int dy = packet[2] - ((packet[0] & 0x20) ? 256 : 0);
    mx += dx;
    my -= dy;
    if (mx < 0) mx = 0;
    if (my < 0) my = 0;
    if (mx > max_x) mx = max_x;
    if (my > max_y) my = max_y;
    push_event();
}

void mouse_init(int screen_w, int screen_h)
{
    max_x = screen_w - 1;
    max_y = screen_h - 1;
    mx = screen_w / 2;
    my = screen_h / 2;

    wait_write();
    outb(0x64, 0xA8);                   /* enable aux device */

    wait_write();
    outb(0x64, 0x20);                   /* read controller config */
    wait_read();
    u8 cfg = inb(0x60);
    cfg |= 0x02;                        /* IRQ12 on */
    cfg &= ~0x20;                       /* mouse clock on */
    wait_write();
    outb(0x64, 0x60);
    wait_write();
    outb(0x60, cfg);

    mouse_send(0xF6);                   /* defaults */
    mouse_send(0xF4);                   /* enable reporting */

    irq_register(12, mouse_irq);
}

bool mouse_poll(mouse_event_t *ev)
{
    if (qhead == qtail)
        return false;
    *ev = queue[qtail];
    qtail = (qtail + 1) % QSIZE;
    return true;
}

int mouse_x(void) { return mx; }
int mouse_y(void) { return my; }
