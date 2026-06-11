#pragma once
#include "common.h"

#define RGB(r, g, b) (((u32)(r) << 16) | ((u32)(g) << 8) | (u32)(b))

void gfx_init(void);                 /* reads BOOTINFO, allocates backbuffer */
bool gfx_active(void);
int  gfx_w(void);
int  gfx_h(void);
u32 *gfx_back(void);

void gfx_present(void);              /* backbuffer -> framebuffer */

void gfx_set_clip(int x, int y, int w, int h);
void gfx_reset_clip(void);

void gfx_pixel(int x, int y, u32 c);
void gfx_fill(int x, int y, int w, int h, u32 c);
void gfx_blend(int x, int y, int w, int h, u32 c, u8 alpha);
void gfx_rect(int x, int y, int w, int h, u32 c);
void gfx_fill_rounded(int x, int y, int w, int h, int r, u32 c);
void gfx_blend_rounded(int x, int y, int w, int h, int r, u32 c, u8 alpha);

/* Copy a w x h pixel block from src (row stride in pixels) to (x, y). */
void gfx_blit(int x, int y, int w, int h, const u32 *src, int src_stride);

/* Nearest-neighbour scaled blit of a sw x sh image into a dw x dh rect. */
void gfx_blit_scaled(int dx, int dy, int dw, int dh,
                     const u32 *src, int sw, int sh);

void gfx_char(int x, int y, char ch, u32 c);
void gfx_text(int x, int y, const char *s, u32 c);
void gfx_text2(int x, int y, const char *s, u32 c);   /* 2x scale */
int  gfx_text_w(const char *s);

u32  gfx_mix(u32 a, u32 b, u8 t);    /* lerp two colors, t=0..255 -> b..a */

void gfx_panic_screen(const char *msg);  /* draws straight to the front buffer */
