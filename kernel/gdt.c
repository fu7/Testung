#include "gdt.h"
#include "string.h"

struct gdt_entry {
    u16 limit_low;
    u16 base_low;
    u8  base_mid;
    u8  access;
    u8  gran;
    u8  base_high;
} __attribute__((packed));

struct gdt_ptr {
    u16 limit;
    u32 base;
} __attribute__((packed));

struct tss_entry {
    u32 prev, esp0, ss0, esp1, ss1, esp2, ss2, cr3;
    u32 eip, eflags, eax, ecx, edx, ebx, esp, ebp, esi, edi;
    u32 es, cs, ss, ds, fs, gs, ldt;
    u16 trap, iomap_base;
} __attribute__((packed));

static struct gdt_entry gdt[6];
static struct gdt_ptr gp;
static struct tss_entry tss;

extern void gdt_flush(u32 gdtr_addr);

static void gdt_set(int i, u32 base, u32 limit, u8 access, u8 gran)
{
    gdt[i].base_low  = base & 0xFFFF;
    gdt[i].base_mid  = (base >> 16) & 0xFF;
    gdt[i].base_high = (base >> 24) & 0xFF;
    gdt[i].limit_low = limit & 0xFFFF;
    gdt[i].gran      = ((limit >> 16) & 0x0F) | (gran & 0xF0);
    gdt[i].access    = access;
}

void tss_set_esp0(u32 esp0)
{
    tss.esp0 = esp0;
}

void gdt_init(void)
{
    gp.limit = sizeof(gdt) - 1;
    gp.base  = (u32)&gdt;

    gdt_set(0, 0, 0, 0, 0);
    gdt_set(1, 0, 0xFFFFF, 0x9A, 0xCF);   /* 0x08 ring0 code */
    gdt_set(2, 0, 0xFFFFF, 0x92, 0xCF);   /* 0x10 ring0 data */
    gdt_set(3, 0, 0xFFFFF, 0xFA, 0xCF);   /* 0x1B ring3 code */
    gdt_set(4, 0, 0xFFFFF, 0xF2, 0xCF);   /* 0x23 ring3 data */

    memset(&tss, 0, sizeof(tss));
    tss.ss0 = 0x10;
    tss.esp0 = 0x90000;
    tss.iomap_base = sizeof(tss);
    gdt_set(5, (u32)&tss, sizeof(tss) - 1, 0x89, 0x00);   /* 0x28 TSS */

    gdt_flush((u32)&gp);
    __asm__ volatile("ltr %%ax" :: "a"((u16)0x28));
}
