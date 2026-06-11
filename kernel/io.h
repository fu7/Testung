#pragma once
#include "common.h"

static inline void outb(u16 port, u8 val)  { __asm__ volatile("outb %0, %1" :: "a"(val), "Nd"(port)); }
static inline void outw(u16 port, u16 val) { __asm__ volatile("outw %0, %1" :: "a"(val), "Nd"(port)); }
static inline void outl(u16 port, u32 val) { __asm__ volatile("outl %0, %1" :: "a"(val), "Nd"(port)); }

static inline u8  inb(u16 port) { u8 v;  __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static inline u16 inw(u16 port) { u16 v; __asm__ volatile("inw %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static inline u32 inl(u16 port) { u32 v; __asm__ volatile("inl %1, %0" : "=a"(v) : "Nd"(port)); return v; }

static inline void io_wait(void) { outb(0x80, 0); }

static inline void cli(void) { __asm__ volatile("cli"); }
static inline void sti(void) { __asm__ volatile("sti"); }
static inline void hlt(void) { __asm__ volatile("hlt"); }

/* interrupt-safe critical sections */
static inline u32 irq_save(void)
{
    u32 f;
    __asm__ volatile("pushf; pop %0; cli" : "=r"(f));
    return f;
}

static inline void irq_restore(u32 f)
{
    if (f & 0x200)
        sti();
}
