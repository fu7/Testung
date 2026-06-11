#include "paging.h"
#include "pmm.h"

static u32 page_dir[1024] __attribute__((aligned(4096)));
static u32 user_pt[1024] __attribute__((aligned(4096)));

static void reload_cr3(void)
{
    __asm__ volatile("mov %%cr3, %%eax; mov %%eax, %%cr3" ::: "eax");
}

void paging_map_user(u32 phys_base)
{
    for (u32 i = 0; i < 1024; i++)
        user_pt[i] = (phys_base + i * 4096) | 0x07;   /* user | rw | present */
    page_dir[USER_VIRT >> 22] = (u32)user_pt | 0x07;
    reload_cr3();
}

void paging_unmap_user(void)
{
    page_dir[USER_VIRT >> 22] = 0;
    reload_cr3();
}

void paging_map_mmio(u32 addr)
{
    page_dir[addr >> 22] = (addr & 0xFFC00000) | 0x83;
    reload_cr3();
}

void paging_init(u32 fb_addr)
{
    /* 4 MiB pages via PSE: present | writable | page size */
    for (u32 i = 0; i < PMM_LIMIT / (4 * 1024 * 1024); i++)
        page_dir[i] = (i << 22) | 0x83;

    if (fb_addr) {
        u32 first = fb_addr >> 22;
        for (u32 i = first; i < first + 4 && i < 1024; i++)
            page_dir[i] = (i << 22) | 0x83;
    }

    u32 cr;
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr));
    cr |= 0x10;                                   /* CR4.PSE */
    __asm__ volatile("mov %0, %%cr4" :: "r"(cr));

    __asm__ volatile("mov %0, %%cr3" :: "r"((u32)page_dir));

    __asm__ volatile("mov %%cr0, %0" : "=r"(cr));
    cr |= 0x80000000;                             /* CR0.PG */
    __asm__ volatile("mov %0, %%cr0" :: "r"(cr));
}
