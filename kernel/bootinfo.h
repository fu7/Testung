#pragma once
#include "common.h"

/* Filled in by boot/stage2.asm at 0x8E00. */
typedef struct {
    u32 magic;
    u8  gui;             /* 1 = VESA framebuffer set, 0 = text mode */
    u8  pad[3];
    u32 fb;              /* physical framebuffer address */
    u32 pitch;           /* bytes per scanline */
    u16 width, height;
    u8  bpp;
} __attribute__((packed)) bootinfo_t;

#define BOOTINFO_MAGIC 0x21373647u   /* "G67!" */
#define BOOTINFO ((volatile bootinfo_t *)0x9800)

static inline bool bootinfo_gui(void)
{
    return BOOTINFO->magic == BOOTINFO_MAGIC && BOOTINFO->gui == 1;
}
