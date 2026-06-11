#pragma once
#include "common.h"

/* Identity-maps the first 128 MiB with 4 MiB pages; if fb_addr is nonzero,
   also identity-maps 16 MiB covering the linear framebuffer. */
void paging_init(u32 fb_addr);
