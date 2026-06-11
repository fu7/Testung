#pragma once
#include "common.h"

void  heap_init(void);
void *kmalloc(size_t size);
void *krealloc(void *ptr, size_t size);
void  kfree(void *ptr);

u32 heap_total_bytes(void);
u32 heap_used_bytes(void);
u32 heap_free_bytes(void);
