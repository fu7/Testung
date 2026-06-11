#include "console.h"
#include "vga.h"
#include "serial.h"
#include "string.h"
#include "keyboard.h"

static void (*out_hook)(char);
static bool vga_disabled;

void console_set_hook(void (*fn)(char)) { out_hook = fn; }
void console_disable_vga(void)          { vga_disabled = true; }

void putch(char c)
{
    if (out_hook)
        out_hook(c);
    else if (!vga_disabled)
        vga_putc(c);
    if (c == '\n') {
        serial_putc('\r');
        serial_putc('\n');
    } else if (c == '\b') {
        serial_putc('\b');
        serial_putc(' ');
        serial_putc('\b');
    } else {
        serial_putc(c);
    }
}

void kprint(const char *s)
{
    while (*s)
        putch(*s++);
}

static void print_uint(u32 v, u32 base, int width, char pad, bool upper)
{
    static const char *digl = "0123456789abcdef";
    static const char *digu = "0123456789ABCDEF";
    const char *dig = upper ? digu : digl;
    char buf[16];
    int n = 0;

    if (v == 0)
        buf[n++] = '0';
    while (v) {
        buf[n++] = dig[v % base];
        v /= base;
    }
    while (n < width && n < 16)
        buf[n++] = pad;
    while (n--)
        putch(buf[n]);
}

void kprintf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);

    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            putch(*fmt);
            continue;
        }
        fmt++;
        char pad = ' ';
        int width = 0;
        if (*fmt == '0') { pad = '0'; fmt++; }
        while (*fmt >= '0' && *fmt <= '9')
            width = width * 10 + (*fmt++ - '0');

        switch (*fmt) {
        case 'c':
            putch((char)va_arg(ap, int));
            break;
        case 's': {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            kprint(s);
            break;
        }
        case 'd': {
            i32 v = va_arg(ap, i32);
            if (v < 0) { putch('-'); v = -v; }
            print_uint((u32)v, 10, width, pad, false);
            break;
        }
        case 'u':
            print_uint(va_arg(ap, u32), 10, width, pad, false);
            break;
        case 'x':
            print_uint(va_arg(ap, u32), 16, width, pad, false);
            break;
        case 'X':
            print_uint(va_arg(ap, u32), 16, width, pad, true);
            break;
        case 'p':
            kprint("0x");
            print_uint(va_arg(ap, u32), 16, 8, '0', false);
            break;
        case '%':
            putch('%');
            break;
        default:
            putch('%');
            if (*fmt) putch(*fmt);
            break;
        }
        if (!*fmt)
            break;
    }
    va_end(ap);
}

/*
 * Blocking console input. Merges the PS/2 keyboard with serial RX so the
 * shell is usable from both the VGA console and a serial terminal.
 * Minimal ANSI escape parsing maps arrow keys from serial terminals.
 */
int console_getc(void)
{
    int esc_state = 0;

    for (;;) {
        int c = kbd_try_getc();
        if (c >= 0)
            return c;

        c = serial_try_read();
        if (c < 0)
            continue;

        if (esc_state == 0) {
            if (c == 0x1B) { esc_state = 1; continue; }
            if (c == '\r') return '\n';
            if (c == 0x7F) return '\b';
            return c;
        }
        if (esc_state == 1) {
            if (c == '[') { esc_state = 2; continue; }
            esc_state = 0;
            return c;
        }
        /* esc_state == 2: ESC [ <c> */
        esc_state = 0;
        switch (c) {
        case 'A': return KEY_UP;
        case 'B': return KEY_DOWN;
        case 'C': return KEY_RIGHT;
        case 'D': return KEY_LEFT;
        default:  continue;
        }
    }
}
