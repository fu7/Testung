#include "shell.h"
#include "common.h"
#include "console.h"
#include "vga.h"
#include "string.h"
#include "timer.h"
#include "rtc.h"
#include "pmm.h"
#include "heap.h"
#include "fs.h"
#include "pci.h"
#include "io.h"
#include "power.h"
#include "notify.h"
#include "task.h"
#include "exec.h"
#include "disk.h"
#include "net.h"
#include "ac97.h"

#define LINE_MAX 256
#define ARG_MAX  16
#define HIST_MAX 16

static char history[HIST_MAX][LINE_MAX];
static int hist_count;

static const char *color_names[16] = {
    "black", "blue", "green", "cyan", "red", "magenta", "brown", "grey",
    "darkgrey", "lightblue", "lightgreen", "lightcyan",
    "lightred", "pink", "yellow", "white",
};

/* ---------- line input with editing + history ---------- */

static void erase_line(int len)
{
    while (len--)
        putch('\b');
}

static int read_line(char *line)
{
    int len = 0;
    int hist_pos = hist_count;

    for (;;) {
        int c = console_getc();

        if (c == '\n') {
            putch('\n');
            line[len] = 0;
            return len;
        }
        if (c == '\b') {
            if (len > 0) {
                len--;
                putch('\b');
            }
            continue;
        }
        if (c == KEY_UP || c == KEY_DOWN) {
            int next = hist_pos + (c == KEY_UP ? -1 : 1);
            if (next < 0 || next > hist_count)
                continue;
            hist_pos = next;
            erase_line(len);
            if (hist_pos == hist_count) {
                len = 0;
            } else {
                strcpy(line, history[hist_pos]);
                len = strlen(line);
                kprint(line);
            }
            continue;
        }
        if (c >= 32 && c < 127 && len < LINE_MAX - 1) {
            line[len++] = (char)c;
            putch((char)c);
        }
    }
}

static void hist_add(const char *line)
{
    if (!line[0])
        return;
    if (hist_count && strcmp(history[hist_count - 1], line) == 0)
        return;
    if (hist_count == HIST_MAX) {
        memmove(history[0], history[1], (HIST_MAX - 1) * LINE_MAX);
        hist_count--;
    }
    strcpy(history[hist_count++], line);
}

static int split_args(char *line, char **argv)
{
    int argc = 0;
    char *p = line;
    while (*p && argc < ARG_MAX) {
        while (*p == ' ') *p++ = 0;
        if (!*p)
            break;
        argv[argc++] = p;
        while (*p && *p != ' ') p++;
    }
    return argc;
}

/* ---------- helpers ---------- */

static void print_kb(u32 bytes)
{
    kprintf("%u KiB", bytes / 1024);
}

static void cpuid(u32 leaf, u32 *a, u32 *b, u32 *c, u32 *d)
{
    __asm__ volatile("cpuid"
                     : "=a"(*a), "=b"(*b), "=c"(*c), "=d"(*d)
                     : "a"(leaf), "c"(0));
}

/* ---------- commands ---------- */

static void demo_thread(void)
{
    for (int i = 1; i <= 3; i++) {
        task_sleep_ms(2000);
        char b[48];
        ksprintf(b, "background ping %d/3", i);
        notify("Thread", b);
    }
}

static void cmd_ps(void)
{
    static const char *states[] = { "ready", "sleeping", "zombie" };
    kprint(" id  name             state     cpu-ticks\n");
    int n = task_count();
    for (int i = 0; i < n; i++) {
        task_t *t = task_at(i);
        if (!t)
            break;
        kprintf(" %2d  %s", t->id, t->name);
        for (int p = strlen(t->name); p < 17; p++)
            putch(' ');
        kprintf("%s%s  %u\n", states[t->state], t->user ? " (user)" : "",
                t->ticks_run);
    }
}

static void cmd_help(void)
{
    kprint(
        "Glass 67 shell commands:\n"
        "  help              this text\n"
        "  about             OS info and banner\n"
        "  clear             clear the screen\n"
        "  echo <text>       print text\n"
        "  uptime            time since boot\n"
        "  date              read the hardware clock\n"
        "  ticks             raw timer ticks (100 Hz)\n"
        "  sleep <ms>        sleep for <ms> milliseconds\n"
        "  mem               memory statistics\n"
        "  e820              BIOS memory map\n"
        "  cpu               CPU vendor/brand via CPUID\n"
        "  lspci             scan the PCI bus\n"
        "  color <fg> [bg]   set text color (name or 0-15)\n"
        "  beep [hz] [ms]    PC speaker beep\n"
        "  history           recent commands (also: arrow up/down)\n"
        "  ls [path]         list directory\n"
        "  tree [path]       recursive listing\n"
        "  cd <path>         change directory\n"
        "  pwd               current directory\n"
        "  mkdir <path>      create directory\n"
        "  touch <path>      create empty file\n"
        "  rm <path>         remove file or directory\n"
        "  cat <file>        show file contents\n"
        "  hexdump <file>    hex view of a file\n"
        "  write <f> <text>  overwrite file with text\n"
        "  append <f> <text> append text to file\n"
        "  sync              flush /disk to the hard disk now\n"
        "  ifconfig          network interface state\n"
        "  dhcp              acquire an IP address via DHCP\n"
        "  ping <a.b.c.d>    ICMP echo (4 tries)\n"
        "  sound [hz] [ms]   play a tone through the AC'97 sound card\n"
        "  exec <path>       run an ELF program in ring 3 (try /bin/hello)\n"
        "  ps                list tasks\n"
        "  spawn             start a demo background thread\n"
        "  kill <id>         kill a task\n"
        "  panic             test the kernel panic screen\n"
        "  reboot            reboot the machine\n"
        "  shutdown          power off the VM\n");
}

static void cmd_banner(void)
{
    u8 old = vga_get_color();
    vga_set_color(VGA_LIGHT_CYAN, VGA_BLACK);
    kprint(
        "   ____ _                  __    _____\n"
        "  / ___| | __ _ ___ ___   / /_  |___  |\n"
        " | |  _| |/ _` / __/ __| | '_ \\    / /\n"
        " | |_| | | (_| \\__ \\__ \\ | (_) |  / /\n"
        "  \\____|_|\\__,_|___/___/  \\___/  /_/\n");
    vga_set_raw_color(old);
    kprint("\n  Glass 67 -- a 32-bit operating system built from scratch\n"
           "  bootloader + kernel + drivers + ramfs + shell, zero dependencies\n\n");
}

static void cmd_about(void)
{
    cmd_banner();
    kprintf("  Kernel:    glass67 2.0 (i386, protected mode, PSE paging)\n");
    kprintf("  RAM:       %u MiB detected\n", (u32)(pmm_ram_bytes() / (1024 * 1024)));
    kprintf("  Uptime:    %u s\n", timer_uptime_seconds());
    kprintf("  Console:   VGA text 80x25 + COM1 serial mirror\n\n");
}

static void cmd_uptime(void)
{
    u32 s = timer_uptime_seconds();
    kprintf("up %u:%02u:%02u (%u ticks)\n",
            s / 3600, (s / 60) % 60, s % 60, timer_ticks());
}

static void cmd_date(void)
{
    rtc_time_t t = rtc_read();
    kprintf("%u-%02u-%02u %02u:%02u:%02u UTC\n",
            t.year, t.month, t.day, t.hour, t.minute, t.second);
}

static void cmd_mem(void)
{
    kprint("physical memory (first 128 MiB window):\n  total ");
    print_kb(pmm_total_bytes());
    kprint(", used ");
    print_kb(pmm_used_bytes());
    kprint(", free ");
    print_kb(pmm_free_bytes());
    kprint("\nkernel heap:\n  total ");
    print_kb(heap_total_bytes());
    kprint(", used ");
    print_kb(heap_used_bytes());
    kprint(", free ");
    print_kb(heap_free_bytes());
    kprintf("\ntotal RAM reported by BIOS: %u MiB\n",
            (u32)(pmm_ram_bytes() / (1024 * 1024)));
}

static void cmd_cpu(void)
{
    u32 a, b, c, d;
    char vendor[13];
    cpuid(0, &a, &b, &c, &d);
    memcpy(vendor + 0, &b, 4);
    memcpy(vendor + 4, &d, 4);
    memcpy(vendor + 8, &c, 4);
    vendor[12] = 0;
    kprintf("vendor: %s\n", vendor);

    cpuid(0x80000000, &a, &b, &c, &d);
    if (a >= 0x80000004) {
        char brand[49];
        u32 *p = (u32 *)brand;
        for (u32 leaf = 0; leaf < 3; leaf++) {
            cpuid(0x80000002 + leaf, &a, &b, &c, &d);
            *p++ = a; *p++ = b; *p++ = c; *p++ = d;
        }
        brand[48] = 0;
        kprintf("brand:  %s\n", brand);
    }
}

static int parse_color(const char *s)
{
    for (int i = 0; i < 16; i++)
        if (strcmp(s, color_names[i]) == 0)
            return i;
    if (s[0] >= '0' && s[0] <= '9') {
        int v = atoi(s);
        if (v >= 0 && v <= 15)
            return v;
    }
    return -1;
}

static void cmd_color(int argc, char **argv)
{
    if (argc < 2) {
        kprint("usage: color <fg> [bg]   (names: ");
        for (int i = 0; i < 16; i++)
            kprintf("%s%s", color_names[i], i < 15 ? " " : ")\n");
        return;
    }
    int fg = parse_color(argv[1]);
    int bg = argc > 2 ? parse_color(argv[2]) : 0;
    if (fg < 0 || bg < 0) {
        kprint("unknown color\n");
        return;
    }
    vga_set_color(fg, bg);
}

/* ---------- filesystem commands ---------- */

static void cmd_ls(int argc, char **argv)
{
    fs_node_t *dir = argc > 1 ? fs_resolve(argv[1]) : fs_cwd();
    if (!dir) {
        kprintf("ls: %s: not found\n", argv[1]);
        return;
    }
    if (dir->type == FS_FILE) {
        kprintf("%s  (%u bytes)\n", dir->name, dir->size);
        return;
    }
    for (fs_node_t *c = dir->child; c; c = c->next) {
        if (c->type == FS_DIR)
            kprintf("  %s/\n", c->name);
        else
            kprintf("  %s  (%u bytes)\n", c->name, c->size);
    }
}

static void tree_rec(fs_node_t *dir, int depth)
{
    for (fs_node_t *c = dir->child; c; c = c->next) {
        for (int i = 0; i < depth; i++)
            kprint("  ");
        if (c->type == FS_DIR) {
            kprintf("%s/\n", c->name);
            tree_rec(c, depth + 1);
        } else {
            kprintf("%s (%u)\n", c->name, c->size);
        }
    }
}

static void cmd_tree(int argc, char **argv)
{
    fs_node_t *dir = argc > 1 ? fs_resolve(argv[1]) : fs_cwd();
    if (!dir || dir->type != FS_DIR) {
        kprint("tree: not a directory\n");
        return;
    }
    char path[256];
    fs_full_path(dir, path, sizeof(path));
    kprintf("%s\n", path);
    tree_rec(dir, 1);
}

static void cmd_cd(int argc, char **argv)
{
    if (argc < 2) {
        fs_set_cwd(fs_root());
        return;
    }
    fs_node_t *dir = fs_resolve(argv[1]);
    if (!dir || dir->type != FS_DIR) {
        kprintf("cd: %s: not a directory\n", argv[1]);
        return;
    }
    fs_set_cwd(dir);
}

static void cmd_pwd(void)
{
    char path[256];
    fs_full_path(fs_cwd(), path, sizeof(path));
    kprintf("%s\n", path);
}

static void cmd_cat(int argc, char **argv)
{
    if (argc < 2) {
        kprint("usage: cat <file>\n");
        return;
    }
    fs_node_t *f = fs_resolve(argv[1]);
    if (!f || f->type != FS_FILE) {
        kprintf("cat: %s: no such file\n", argv[1]);
        return;
    }
    for (u32 i = 0; i < f->size; i++)
        putch(f->data[i]);
    if (f->size && f->data[f->size - 1] != '\n')
        putch('\n');
}

static void cmd_hexdump(int argc, char **argv)
{
    if (argc < 2) {
        kprint("usage: hexdump <file>\n");
        return;
    }
    fs_node_t *f = fs_resolve(argv[1]);
    if (!f || f->type != FS_FILE) {
        kprintf("hexdump: %s: no such file\n", argv[1]);
        return;
    }
    for (u32 off = 0; off < f->size; off += 16) {
        kprintf("%08x  ", off);
        for (u32 i = 0; i < 16; i++) {
            if (off + i < f->size)
                kprintf("%02x ", (u8)f->data[off + i]);
            else
                kprint("   ");
            if (i == 7)
                putch(' ');
        }
        kprint(" |");
        for (u32 i = 0; i < 16 && off + i < f->size; i++) {
            char c = f->data[off + i];
            putch((c >= 32 && c < 127) ? c : '.');
        }
        kprint("|\n");
    }
}

static void join_args(int argc, char **argv, int from, char *out, u32 cap)
{
    out[0] = 0;
    for (int i = from; i < argc; i++) {
        if (strlen(out) + strlen(argv[i]) + 2 >= cap)
            break;
        if (i > from)
            strcat(out, " ");
        strcat(out, argv[i]);
    }
}

static void cmd_write(int argc, char **argv, bool append)
{
    if (argc < 3) {
        kprintf("usage: %s <file> <text>\n", append ? "append" : "write");
        return;
    }
    fs_node_t *f = fs_resolve(argv[1]);
    if (!f) {
        f = fs_create(argv[1], FS_FILE);
        if (!f) {
            kprintf("%s: cannot create %s\n", append ? "append" : "write", argv[1]);
            return;
        }
    }
    char text[LINE_MAX];
    join_args(argc, argv, 2, text, sizeof(text));
    strcat(text, "\n");
    if (fs_write(f, text, strlen(text), append) != 0)
        kprint("write failed (out of memory?)\n");
}

static void cmd_mkdir(int argc, char **argv)
{
    if (argc < 2) {
        kprint("usage: mkdir <path>\n");
        return;
    }
    if (!fs_create(argv[1], FS_DIR))
        kprintf("mkdir: cannot create %s\n", argv[1]);
}

static void cmd_touch(int argc, char **argv)
{
    if (argc < 2) {
        kprint("usage: touch <path>\n");
        return;
    }
    if (fs_resolve(argv[1]))
        return;
    if (!fs_create(argv[1], FS_FILE))
        kprintf("touch: cannot create %s\n", argv[1]);
}

static void cmd_rm(int argc, char **argv)
{
    if (argc < 2) {
        kprint("usage: rm <path>\n");
        return;
    }
    int rc = fs_remove(argv[1]);
    if (rc == -1)
        kprintf("rm: %s: not found\n", argv[1]);
    else if (rc == -2)
        kprint("rm: cannot remove current directory\n");
}


/* ---------- dispatcher ---------- */

void shell_execute(char *line)
{
    char *argv[ARG_MAX];
    int argc = split_args(line, argv);
    if (argc == 0)
        return;
    const char *cmd = argv[0];

    if      (strcmp(cmd, "help") == 0)     cmd_help();
    else if (strcmp(cmd, "about") == 0)    cmd_about();
    else if (strcmp(cmd, "banner") == 0)   cmd_banner();
    else if (strcmp(cmd, "clear") == 0)    vga_clear();
    else if (strcmp(cmd, "echo") == 0) {
        char text[LINE_MAX];
        join_args(argc, argv, 1, text, sizeof(text));
        kprintf("%s\n", text);
    }
    else if (strcmp(cmd, "uptime") == 0)   cmd_uptime();
    else if (strcmp(cmd, "date") == 0)     cmd_date();
    else if (strcmp(cmd, "ticks") == 0)    kprintf("%u\n", timer_ticks());
    else if (strcmp(cmd, "sleep") == 0)    sleep_ms(argc > 1 ? (u32)atoi(argv[1]) : 1000);
    else if (strcmp(cmd, "mem") == 0)      cmd_mem();
    else if (strcmp(cmd, "free") == 0)     cmd_mem();
    else if (strcmp(cmd, "e820") == 0)     pmm_dump_e820();
    else if (strcmp(cmd, "cpu") == 0)      cmd_cpu();
    else if (strcmp(cmd, "cpuid") == 0)    cmd_cpu();
    else if (strcmp(cmd, "lspci") == 0)    pci_scan();
    else if (strcmp(cmd, "color") == 0)    cmd_color(argc, argv);
    else if (strcmp(cmd, "beep") == 0)
        beep(argc > 1 ? (u32)atoi(argv[1]) : 880, argc > 2 ? (u32)atoi(argv[2]) : 150);
    else if (strcmp(cmd, "notify") == 0) {
        char text[LINE_MAX];
        join_args(argc, argv, 1, text, sizeof(text));
        notify("Shell", text[0] ? text : "ping!");
        kprint("notification sent\n");
    }
    else if (strcmp(cmd, "history") == 0) {
        for (int i = 0; i < hist_count; i++)
            kprintf("  %d  %s\n", i + 1, history[i]);
    }
    else if (strcmp(cmd, "ls") == 0)       cmd_ls(argc, argv);
    else if (strcmp(cmd, "tree") == 0)     cmd_tree(argc, argv);
    else if (strcmp(cmd, "cd") == 0)       cmd_cd(argc, argv);
    else if (strcmp(cmd, "pwd") == 0)      cmd_pwd();
    else if (strcmp(cmd, "cat") == 0)      cmd_cat(argc, argv);
    else if (strcmp(cmd, "hexdump") == 0)  cmd_hexdump(argc, argv);
    else if (strcmp(cmd, "write") == 0)    cmd_write(argc, argv, false);
    else if (strcmp(cmd, "append") == 0)   cmd_write(argc, argv, true);
    else if (strcmp(cmd, "mkdir") == 0)    cmd_mkdir(argc, argv);
    else if (strcmp(cmd, "touch") == 0)    cmd_touch(argc, argv);
    else if (strcmp(cmd, "rm") == 0)       cmd_rm(argc, argv);
    else if (strcmp(cmd, "ifconfig") == 0) {
        if (!net_present()) {
            kprint("no e1000 network device found\n");
        } else {
            const u8 *m = net_mac();
            char ip[20], gw[20];
            net_format_ip(net_ip(), ip);
            net_format_ip(net_gateway(), gw);
            kprintf("eth0: mac %02x:%02x:%02x:%02x:%02x:%02x\n",
                    m[0], m[1], m[2], m[3], m[4], m[5]);
            kprintf("      ip %s  gateway %s%s\n",
                    net_ip() ? ip : "(none - run 'dhcp')",
                    net_gateway() ? gw : "(none)",
                    net_ip() ? "" : "");
        }
    }
    else if (strcmp(cmd, "dhcp") == 0) {
        if (!net_present()) {
            kprint("no e1000 network device found\n");
        } else if (net_dhcp() == 0) {
            char ip[20], gw[20];
            net_format_ip(net_ip(), ip);
            net_format_ip(net_gateway(), gw);
            kprintf("bound: ip %s  gateway %s\n", ip, gw);
        } else {
            kprint("dhcp: no answer\n");
        }
    }
    else if (strcmp(cmd, "ping") == 0) {
        u32 ip = argc > 1 ? net_parse_ip(argv[1]) : 0;
        if (!ip) {
            kprint("usage: ping <a.b.c.d>\n");
        } else if (!net_ip()) {
            kprint("no IP address - run 'dhcp' first\n");
        } else {
            char ips[20];
            net_format_ip(ip, ips);
            for (int i = 0; i < 4; i++) {
                u32 rtt;
                int rc = net_ping(ip, &rtt);
                if (rc == 0)
                    kprintf("reply from %s: time %u ms\n", ips, rtt);
                else if (rc == -2)
                    kprintf("ping %s: host unreachable (no ARP)\n", ips);
                else
                    kprintf("ping %s: timeout\n", ips);
            }
        }
    }
    else if (strcmp(cmd, "sound") == 0) {
        if (!ac97_present()) {
            kprint("no AC'97 sound device found\n");
        } else {
            u32 hz = argc > 1 ? (u32)atoi(argv[1]) : 0;
            u32 ms = argc > 2 ? (u32)atoi(argv[2]) : 180;
            if (hz) {
                ac97_tone(hz, ms);
            } else {
                static const u32 melody[] = { 523, 659, 784, 1047 };
                for (int i = 0; i < 4; i++)
                    ac97_tone(melody[i], 160);
            }
            kprint("played\n");
        }
    }
    else if (strcmp(cmd, "sync") == 0) {
        if (!disk_present()) {
            kprint("no disk detected\n");
        } else {
            disk_sync();
            kprint("synced /disk\n");
        }
    }
    else if (strcmp(cmd, "exec") == 0) {
        if (argc < 2) {
            kprint("usage: exec <path>   (try: exec /bin/hello)\n");
        } else {
            int rc = exec_file(argv[1]);
            if (rc == -2)
                kprintf("exec: %s: not found\n", argv[1]);
            else if (rc == -4)
                kprintf("exec: %s: not a valid ELF executable\n", argv[1]);
            else if (rc == -3)
                kprint("exec: out of memory\n");
            else
                kprintf("[%s exited with code %d]\n", argv[1], rc);
        }
    }
    else if (strcmp(cmd, "ps") == 0)       cmd_ps();
    else if (strcmp(cmd, "spawn") == 0) {
        task_t *t = task_create("demo", demo_thread);
        if (t)
            kprintf("spawned kernel thread %d (3 pings, 2 s apart)\n", t->id);
    }
    else if (strcmp(cmd, "kill") == 0) {
        if (argc < 2 || task_kill(atoi(argv[1])) != 0)
            kprint("kill: bad task id\n");
        else
            kprint("killed\n");
    }
    else if (strcmp(cmd, "panic") == 0)    panic("user-requested test panic", NULL);
    else if (strcmp(cmd, "reboot") == 0)   power_reboot();
    else if (strcmp(cmd, "shutdown") == 0) power_shutdown();
    else if (strcmp(cmd, "poweroff") == 0) power_shutdown();
    else if (strcmp(cmd, "halt") == 0)     power_shutdown();
    else
        kprintf("%s: command not found (try 'help')\n", cmd);
}

void shell_run(void)
{
    char line[LINE_MAX];
    char path[256];

    for (;;) {
        fs_full_path(fs_cwd(), path, sizeof(path));
        u8 old = vga_get_color();
        vga_set_color(VGA_LIGHT_GREEN, VGA_BLACK);
        kprint("vali@glass67");
        vga_set_raw_color(old);
        kprintf(":%s$ ", path);

        read_line(line);
        char saved[LINE_MAX];
        strcpy(saved, line);
        shell_execute(line);
        hist_add(saved);
    }
}
