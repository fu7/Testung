#include "heap.h"
#include "pmm.h"
#include "string.h"
#include "console.h"
#include "io.h"

#define HEAP_FRAMES 8192              /* 32 MiB (1080p backbuffer + wallpaper live here) */
#define ALIGN_UP(x, a) (((x) + (a) - 1) & ~((a) - 1))
#define MIN_SPLIT 16

typedef struct block {
    u32 size;                          /* payload size in bytes */
    u32 free;
    struct block *next;
} block_t;

static block_t *head;
static u32 heap_size;

void heap_init(void)
{
    u32 base = pmm_alloc_contig(HEAP_FRAMES);
    if (!base)
        panic("heap_init: out of physical memory", NULL);
    heap_size = HEAP_FRAMES * FRAME_SIZE;

    head = (block_t *)base;
    head->size = heap_size - sizeof(block_t);
    head->free = 1;
    head->next = NULL;
}

static void coalesce(void)
{
    for (block_t *b = head; b && b->next; ) {
        u8 *end = (u8 *)b + sizeof(block_t) + b->size;
        if (b->free && b->next->free && end == (u8 *)b->next) {
            b->size += sizeof(block_t) + b->next->size;
            b->next = b->next->next;
        } else {
            b = b->next;
        }
    }
}

static void *kmalloc_u(size_t size)
{
    if (size == 0)
        return NULL;
    size = ALIGN_UP(size, 8);

    for (block_t *b = head; b; b = b->next) {
        if (!b->free || b->size < size)
            continue;
        if (b->size >= size + sizeof(block_t) + MIN_SPLIT) {
            block_t *split = (block_t *)((u8 *)b + sizeof(block_t) + size);
            split->size = b->size - size - sizeof(block_t);
            split->free = 1;
            split->next = b->next;
            b->size = size;
            b->next = split;
        }
        b->free = 0;
        return (u8 *)b + sizeof(block_t);
    }
    return NULL;
}

static void kfree_u(void *ptr)
{
    if (!ptr)
        return;
    block_t *b = (block_t *)((u8 *)ptr - sizeof(block_t));
    b->free = 1;
    coalesce();
}

static void *krealloc_u(void *ptr, size_t size)
{
    if (!ptr)
        return kmalloc_u(size);
    if (size == 0) {
        kfree_u(ptr);
        return NULL;
    }
    block_t *b = (block_t *)((u8 *)ptr - sizeof(block_t));
    if (b->size >= size)
        return ptr;
    void *p = kmalloc_u(size);
    if (!p)
        return NULL;
    memcpy(p, ptr, b->size);
    kfree_u(ptr);
    return p;
}

/* public, interrupt-safe entry points (tasks may allocate concurrently) */
void *kmalloc(size_t size)
{
    u32 f = irq_save();
    void *p = kmalloc_u(size);
    irq_restore(f);
    return p;
}

void kfree(void *ptr)
{
    u32 f = irq_save();
    kfree_u(ptr);
    irq_restore(f);
}

void *krealloc(void *ptr, size_t size)
{
    u32 f = irq_save();
    void *p = krealloc_u(ptr, size);
    irq_restore(f);
    return p;
}

u32 heap_total_bytes(void) { return heap_size; }

u32 heap_used_bytes(void)
{
    u32 used = 0;
    for (block_t *b = head; b; b = b->next)
        if (!b->free)
            used += b->size + sizeof(block_t);
    return used;
}

u32 heap_free_bytes(void)
{
    u32 fr = 0;
    for (block_t *b = head; b; b = b->next)
        if (b->free)
            fr += b->size;
    return fr;
}
