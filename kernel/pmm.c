#include "pmm.h"
#include "console.h"
#include "string.h"

#define MAX_FRAMES (PMM_LIMIT / FRAME_SIZE)

/* E820 map stashed by the bootloader (above stage 2). */
#define E820_COUNT_ADDR 0x9000
#define E820_BUF_ADDR   0x9004

struct e820_entry {
    u64 base;
    u64 len;
    u32 type;
    u32 ext;
} __attribute__((packed));

extern char __kernel_end[];           /* from linker.ld */

static u32 bitmap[MAX_FRAMES / 32];   /* bit set = frame in use */
static u32 total_frames, used_frames;
static u64 ram_bytes;

static inline void set_used(u32 f)  { bitmap[f / 32] |=  (1u << (f % 32)); }
static inline void set_free(u32 f)  { bitmap[f / 32] &= ~(1u << (f % 32)); }
static inline bool is_used(u32 f)   { return bitmap[f / 32] & (1u << (f % 32)); }

static u32 e820_count(void)               { return *(u32 *)E820_COUNT_ADDR; }
static struct e820_entry *e820_entries(void) { return (struct e820_entry *)E820_BUF_ADDR; }

void pmm_init(void)
{
    memset(bitmap, 0xFF, sizeof(bitmap));
    total_frames = used_frames = 0;
    ram_bytes = 0;

    struct e820_entry *e = e820_entries();
    u32 n = e820_count();

    for (u32 i = 0; i < n; i++) {
        if (e[i].type != 1)
            continue;
        ram_bytes += e[i].len;

        u64 start = e[i].base;
        u64 end   = e[i].base + e[i].len;
        if (start >= PMM_LIMIT)
            continue;
        if (end > PMM_LIMIT)
            end = PMM_LIMIT;

        u32 first = (u32)((start + FRAME_SIZE - 1) / FRAME_SIZE);
        u32 last  = (u32)(end / FRAME_SIZE);
        for (u32 f = first; f < last; f++) {
            if (is_used(f)) {
                set_free(f);
                total_frames++;
            }
        }
    }

    /* Reserve everything below the end of the kernel image (BIOS area,
       bootloader scratch, kernel text/data/bss), with a floor of 1 MiB. */
    u32 reserved_end = (u32)__kernel_end;
    if (reserved_end < 0x100000)
        reserved_end = 0x100000;
    u32 last_reserved = (reserved_end + FRAME_SIZE - 1) / FRAME_SIZE;
    for (u32 f = 0; f < last_reserved && f < MAX_FRAMES; f++) {
        if (!is_used(f)) {
            set_used(f);
            used_frames++;
        }
    }
}

u32 pmm_alloc(void)
{
    return pmm_alloc_contig(1);
}

u32 pmm_alloc_contig(u32 count)
{
    if (count == 0)
        return 0;
    u32 run = 0;
    for (u32 f = 0; f < MAX_FRAMES; f++) {
        if (is_used(f)) {
            run = 0;
            continue;
        }
        if (++run == count) {
            u32 first = f - count + 1;
            for (u32 i = first; i <= f; i++)
                set_used(i);
            used_frames += count;
            return first * FRAME_SIZE;
        }
    }
    return 0;
}

void pmm_free(u32 addr, u32 count)
{
    u32 first = addr / FRAME_SIZE;
    for (u32 f = first; f < first + count && f < MAX_FRAMES; f++) {
        if (is_used(f)) {
            set_free(f);
            used_frames--;
        }
    }
}

u32 pmm_total_bytes(void) { return total_frames * FRAME_SIZE; }
u32 pmm_used_bytes(void)  { return used_frames * FRAME_SIZE; }
u32 pmm_free_bytes(void)  { return (total_frames - used_frames) * FRAME_SIZE; }
u64 pmm_ram_bytes(void)   { return ram_bytes; }

void pmm_dump_e820(void)
{
    struct e820_entry *e = e820_entries();
    u32 n = e820_count();
    static const char *types[] = {
        "?", "usable", "reserved", "ACPI data", "ACPI NVS", "bad",
    };
    kprintf("BIOS E820 memory map (%u entries):\n", n);
    for (u32 i = 0; i < n; i++) {
        u32 t = e[i].type <= 5 ? e[i].type : 0;
        kprintf("  %08x%08x - %08x%08x  %s\n",
                (u32)(e[i].base >> 32), (u32)e[i].base,
                (u32)((e[i].base + e[i].len) >> 32),
                (u32)(e[i].base + e[i].len),
                types[t]);
    }
}
