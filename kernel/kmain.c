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
#include "bootinfo.h"
#include "gfx.h"
#include "gui.h"
#include "task.h"
#include "disk.h"
#include "net.h"
#include "ac97.h"

static void step(const char *what)
{
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
    kprint("  [");
    vga_set_color(VGA_LIGHT_GREEN, VGA_BLACK);
    kprint("ok");
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
    kprintf("] %s\n", what);
}

extern u8 _binary_hello_elf_start[], _binary_hello_elf_end[];
extern u8 _binary_count_elf_start[], _binary_count_elf_end[];

static void install_bin(const char *path, u8 *start, u8 *end)
{
    fs_node_t *f = fs_create(path, FS_FILE);
    if (f)
        fs_write(f, (char *)start, end - start, false);
}

static void fs_populate(void)
{
    fs_create("/etc", FS_DIR);
    fs_create("/home", FS_DIR);
    fs_create("/home/vali", FS_DIR);
    fs_create("/home/vali/pictures", FS_DIR);

    fs_node_t *f = fs_create("/etc/motd", FS_FILE);
    if (f) {
        const char *motd =
            "Welcome to Glass 67!\n"
            "Bootloader, kernel, drivers, GUI and this file system were all\n"
            "built from scratch. Type 'help' to see what the shell can do.\n";
        fs_write(f, motd, strlen(motd), false);
    }

    f = fs_create("/README.txt", FS_FILE);
    if (f) {
        const char *txt =
            "Glass 67 RAM filesystem.\n"
            "Files live in memory and reset on reboot.\n"
            "Open this file in Notepad, or try the terminal:\n"
            "  write /home/vali/note.txt hello world\n";
        fs_write(f, txt, strlen(txt), false);
    }

    fs_create("/bin", FS_DIR);
    install_bin("/bin/hello", _binary_hello_elf_start, _binary_hello_elf_end);
    install_bin("/bin/count", _binary_count_elf_start, _binary_count_elf_end);

    f = fs_create("/home/vali/welcome.txt", FS_FILE);
    if (f) {
        const char *txt =
            "Hi vali!\n\n"
            "This file is editable: open it in Notepad (double-click it in\n"
            "Files), change something, and press Save.\n";
        fs_write(f, txt, strlen(txt), false);
    }
}

void kmain(void)
{
    bool gui = bootinfo_gui();

    serial_init();
    if (gui)
        console_disable_vga();

    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);
    if (!gui)
        vga_clear();

    vga_set_color(VGA_LIGHT_CYAN, VGA_BLACK);
    kprint("\n  Glass 67 booting...\n\n");
    vga_set_color(VGA_LIGHT_GREY, VGA_BLACK);

    gdt_init();         step("GDT installed (flat ring-0 segments)");
    idt_init();         step("IDT + PIC remapped (exceptions, IRQs)");
    timer_init();       step("PIT timer at 100 Hz");
    kbd_init();         step("PS/2 keyboard driver");
    pmm_init();         step("physical memory manager (E820 bitmap)");
    paging_init(gui ? BOOTINFO->fb : 0);
                        step("paging enabled (identity map + framebuffer)");
    heap_init();        step("kernel heap (16 MiB)");
    fs_init();
    fs_populate();      step("RAM filesystem mounted at /");
    disk_init();
    if (disk_present())
                        step("persistent storage mounted at /disk (16 MiB)");
    net_init();
    if (net_present())
                        step("e1000 network interface (run 'dhcp' to go online)");
    if (ac97_init())    step("AC'97 audio (PCM out, 48 kHz)");
    task_init();        step("scheduler online (preemptive, 100 Hz slices)");

    sti();
    step("interrupts enabled");

    kprintf("\n  RAM: %u MiB usable  |  serial console on COM1\n",
            (u32)(pmm_ram_bytes() / (1024 * 1024)));

    if (gui) {
        kprintf("  display: %ux%ux32 linear framebuffer at %p\n",
                BOOTINFO->width, BOOTINFO->height, BOOTINFO->fb);
        gfx_init();
        if (gfx_active())
            gui_run();
        kprint("  gfx init failed; falling back to text shell\n");
    }

    fs_node_t *motd = fs_resolve("/etc/motd");
    if (motd) {
        kprint("\n");
        for (u32 i = 0; i < motd->size; i++)
            putch(motd->data[i]);
    }
    kprint("\n");

    shell_run();
}
