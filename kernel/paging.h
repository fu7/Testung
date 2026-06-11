#pragma once
#include "common.h"

/* Identity-maps the first 128 MiB with 4 MiB pages; if fb_addr is nonzero,
   also identity-maps 16 MiB covering the linear framebuffer. */
void paging_init(u32 fb_addr);

/* user space: 4 MiB at virtual 0x40000000 backed by phys_base */
#define USER_VIRT 0x40000000u
#define USER_SIZE 0x00400000u
void paging_map_user(u32 phys_base);
void paging_map_mmio(u32 addr);     /* identity-map the 4 MiB around addr */
void paging_unmap_user(void);
