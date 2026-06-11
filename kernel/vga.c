#include "vga.h"
#include "io.h"
#include "string.h"

#define WIDTH  80
#define HEIGHT 25
#define VMEM   ((volatile u16 *)0xB8000)

static int row, col;
static u8 color = 0x07;

static void move_cursor(void)
{
    u16 pos = row * WIDTH + col;
    outb(0x3D4, 14);
    outb(0x3D5, pos >> 8);
    outb(0x3D4, 15);
    outb(0x3D5, pos & 0xFF);
}

void vga_set_color(u8 fg, u8 bg) { color = (bg << 4) | (fg & 0x0F); }
void vga_set_raw_color(u8 attr)  { color = attr; }
u8   vga_get_color(void)         { return color; }

void vga_clear(void)
{
    for (int i = 0; i < WIDTH * HEIGHT; i++)
        VMEM[i] = (color << 8) | ' ';
    row = col = 0;
    move_cursor();
}

static void scroll(void)
{
    if (row < HEIGHT)
        return;
    memmove((void *)VMEM, (const void *)(VMEM + WIDTH),
            (HEIGHT - 1) * WIDTH * 2);
    for (int i = 0; i < WIDTH; i++)
        VMEM[(HEIGHT - 1) * WIDTH + i] = (color << 8) | ' ';
    row = HEIGHT - 1;
}

void vga_putc(char c)
{
    switch (c) {
    case '\n':
        col = 0;
        row++;
        break;
    case '\r':
        col = 0;
        break;
    case '\b':
        if (col > 0) {
            col--;
            VMEM[row * WIDTH + col] = (color << 8) | ' ';
        }
        break;
    case '\t':
        col = (col + 8) & ~7;
        if (col >= WIDTH) { col = 0; row++; }
        break;
    default:
        VMEM[row * WIDTH + col] = (color << 8) | (u8)c;
        if (++col >= WIDTH) { col = 0; row++; }
        break;
    }
    scroll();
    move_cursor();
}
