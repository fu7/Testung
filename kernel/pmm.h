#pragma once
#include "common.h"

#define FRAME_SIZE 4096
/* The kernel identity-maps the first 128 MiB; the PMM manages that window. */
#define PMM_LIMIT  (128u * 1024 * 1024)

void pmm_init(void);
u32  pmm_alloc(void);                 /* one 4 KiB frame, 0 on failure */
u32  pmm_alloc_contig(u32 count);     /* contiguous frames, 0 on failure */
void pmm_free(u32 addr, u32 count);

u32  pmm_total_bytes(void);           /* usable RAM detected via E820 (capped) */
u32  pmm_free_bytes(void);
u32  pmm_used_bytes(void);
u64  pmm_ram_bytes(void);             /* total RAM reported by E820 (uncapped) */
void pmm_dump_e820(void);
