#include "keyboard.h"
#include "console.h"
#include "idt.h"
#include "io.h"

#define BUF_SIZE 256

static volatile u16 buf[BUF_SIZE];
static volatile u32 head, tail;
static bool shift, caps, extended, ctrl;

/* US QWERTY, scancode set 1 */
static const char map_normal[128] = {
    0, 27, '1','2','3','4','5','6','7','8','9','0','-','=','\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0, 'a','s','d','f','g','h','j','k','l',';','\'','`',
    0, '\\','z','x','c','v','b','n','m',',','.','/',
    0, '*', 0, ' ', 0,
};

static const char map_shift[128] = {
    0, 27, '!','@','#','$','%','^','&','*','(',')','_','+','\b',
    '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
    0, 'A','S','D','F','G','H','J','K','L',':','"','~',
    0, '|','Z','X','C','V','B','N','M','<','>','?',
    0, '*', 0, ' ', 0,
};

static void push(u16 c)
{
    u32 next = (head + 1) % BUF_SIZE;
    if (next != tail) {
        buf[head] = c;
        head = next;
    }
}

static void kbd_irq(regs_t *r)
{
    UNUSED(r);
    u8 sc = inb(0x60);

    if (sc == 0xE0) {
        extended = true;
        return;
    }

    if (sc & 0x80) {                    /* key release */
        u8 make = sc & 0x7F;
        if (!extended && (make == 0x2A || make == 0x36))
            shift = false;
        if (make == 0x1D)
            ctrl = false;
        extended = false;
        return;
    }

    if (extended) {
        extended = false;
        switch (sc) {
        case 0x48: push(KEY_UP);    return;
        case 0x50: push(KEY_DOWN);  return;
        case 0x4B: push(KEY_LEFT);  return;
        case 0x4D: push(KEY_RIGHT); return;
        case 0x53: push(KEY_DEL);   return;
        case 0x1C: push('\n');      return;
        case 0x1D: ctrl = true;     return;
        default: return;
        }
    }

    switch (sc) {
    case 0x2A: case 0x36: shift = true; return;
    case 0x3A: caps = !caps; return;
    case 0x1D: ctrl = true; return;
    }

    if (sc < 128) {
        char c = shift ? map_shift[sc] : map_normal[sc];
        if (ctrl && c) {
            char low = (c >= 'A' && c <= 'Z') ? c + 32 : c;
            if (low >= 'a' && low <= 'z') {
                push(KEY_CTRL(low));
                return;
            }
        }
        if (c >= 'a' && c <= 'z' && caps)
            c -= 32;
        else if (c >= 'A' && c <= 'Z' && caps)
            c += 32;
        if (c)
            push((u16)c);
    }
}

void kbd_init(void)
{
    irq_register(1, kbd_irq);
}

int kbd_try_getc(void)
{
    if (head == tail)
        return -1;
    u16 c = buf[tail];
    tail = (tail + 1) % BUF_SIZE;
    return c;
}
