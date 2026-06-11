#pragma once
#include "common.h"

/* Load an ELF32 executable linked at USER_VIRT into the (already mapped)
   user region backed by phys_base. Returns the entry point or 0. */
u32 elf_load(const u8 *data, u32 size, u32 phys_base);
