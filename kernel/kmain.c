#include "common.h"
#include "io.h"
#include "vga.h"
#include "serial.h"
#include "console.h"
#include "gdt.h"
#include "idt.h"
#include "timer.h"
#include "keyboard.h"
#include "pmm.h"
#include "paging.h"
#include "heap.h"
#include "fs.h"
#include "string.h"
#include "shell.h"

static void step(const char *what)
{
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
    kprint("  [");
    vga_set_color(VGA_LIGHT_GREEN, VGA_BLACK);
    kprint("ok");
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
    kprintf("] %s\n", what);
}

static void fs_populate(void)
{
    fs_create("/etc", FS_DIR);
    fs_create("/home", FS_DIR);
    fs_create("/home/vali", FS_DIR);

    fs_node_t *f = fs_create("/etc/motd", FS_FILE);
    if (f) {
        const char *motd =
            "Welcome to ValiOS!\n"
            "This whole OS -- bootloader, kernel, drivers, this file system --\n"
            "was built from scratch. Type 'help' to see what it can do.\n";
        fs_write(f, motd, strlen(motd), false);
    }

    f = fs_create("/README.txt", FS_FILE);
    if (f) {
        const char *txt =
            "ValiOS 1.0 RAM filesystem.\n"
            "Files live in memory and reset on reboot.\n"
            "Try: write /home/vali/note.txt hello world\n";
        fs_write(f, txt, strlen(txt), false);
    }
}

void kmain(void)
{
    serial_init();
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
    vga_clear();

    vga_set_color(VGA_LIGHT_CYAN, VGA_BLACK);
    kprint("\n  ValiOS 1.0 booting...\n\n");
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);

    gdt_init();         step("GDT installed (flat ring-0 segments)");
    idt_init();         step("IDT + PIC remapped (exceptions, IRQs)");
    timer_init();       step("PIT timer at 100 Hz");
    kbd_init();         step("PS/2 keyboard driver");
    pmm_init();         step("physical memory manager (E820 bitmap)");
    paging_init();      step("paging enabled (identity map, 4 MiB pages)");
    heap_init();        step("kernel heap (8 MiB)");
    fs_init();
    fs_populate();      step("RAM filesystem mounted at /");

    sti();
    step("interrupts enabled");

    kprintf("\n  RAM: %u MiB usable  |  serial console on COM1\n",
            (u32)(pmm_ram_bytes() / (1024 * 1024)));

    fs_node_t *motd = fs_resolve("/etc/motd");
    if (motd) {
        kprint("\n");
        for (u32 i = 0; i < motd->size; i++)
            putch(motd->data[i]);
    }
    kprint("\n");

    shell_run();
}
