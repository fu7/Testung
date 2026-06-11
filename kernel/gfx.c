#include "gfx.h"
#include "bootinfo.h"
#include "heap.h"
#include "string.h"
#include "font.h"

static u32 *fb;                /* linear framebuffer (front) */
static u32 *back;              /* compositor backbuffer */
static int W, H;
static u32 fb_stride;          /* front buffer pixels per scanline */
static bool active;

static int cx0, cy0, cx1, cy1; /* clip rect (inclusive-exclusive) */

bool gfx_active(void) { return active; }
int  gfx_w(void)      { return W; }
int  gfx_h(void)      { return H; }
u32 *gfx_back(void)   { return back; }

void gfx_init(void)
{
    if (!bootinfo_gui())
        return;
    W = BOOTINFO->width;
    H = BOOTINFO->height;
    fb = (u32 *)BOOTINFO->fb;
    fb_stride = BOOTINFO->pitch / 4;
    back = kmalloc(W * H * 4);
    if (!back)
        return;
    memset(back, 0, W * H * 4);
    gfx_reset_clip();
    active = true;
}

void gfx_present(void)
{
    for (int y = 0; y < H; y++)
        memcpy(fb + y * fb_stride, back + y * W, W * 4);
}

void gfx_set_clip(int x, int y, int w, int h)
{
    cx0 = x < 0 ? 0 : x;
    cy0 = y < 0 ? 0 : y;
    cx1 = x + w > W ? W : x + w;
    cy1 = y + h > H ? H : y + h;
}

void gfx_reset_clip(void)
{
    cx0 = 0; cy0 = 0; cx1 = W; cy1 = H;
}

static inline u32 blend_px(u32 dst, u32 src, u8 a)
{
    u32 inv = 255 - a;
    u32 rb = ((((src & 0xFF00FF) * a) + ((dst & 0xFF00FF) * inv)) >> 8) & 0xFF00FF;
    u32 g  = ((((src & 0x00FF00) * a) + ((dst & 0x00FF00) * inv)) >> 8) & 0x00FF00;
    return rb | g;
}

u32 gfx_mix(u32 a, u32 b, u8 t)
{
    return blend_px(b, a, t);
}

void gfx_pixel(int x, int y, u32 c)
{
    if (x >= cx0 && x < cx1 && y >= cy0 && y < cy1)
        back[y * W + x] = c;
}

void gfx_fill(int x, int y, int w, int h, u32 c)
{
    int x1 = x + w, y1 = y + h;
    if (x < cx0) x = cx0;
    if (y < cy0) y = cy0;
    if (x1 > cx1) x1 = cx1;
    if (y1 > cy1) y1 = cy1;
    for (int j = y; j < y1; j++) {
        u32 *row = back + j * W;
        for (int i = x; i < x1; i++)
            row[i] = c;
    }
}

void gfx_blend(int x, int y, int w, int h, u32 c, u8 alpha)
{
    int x1 = x + w, y1 = y + h;
    if (x < cx0) x = cx0;
    if (y < cy0) y = cy0;
    if (x1 > cx1) x1 = cx1;
    if (y1 > cy1) y1 = cy1;
    for (int j = y; j < y1; j++) {
        u32 *row = back + j * W;
        for (int i = x; i < x1; i++)
            row[i] = blend_px(row[i], c, alpha);
    }
}

void gfx_rect(int x, int y, int w, int h, u32 c)
{
    gfx_fill(x, y, w, 1, c);
    gfx_fill(x, y + h - 1, w, 1, c);
    gfx_fill(x, y, 1, h, c);
    gfx_fill(x + w - 1, y, 1, h, c);
}

static int isqrt(int v)
{
    int r = 0;
    while ((r + 1) * (r + 1) <= v)
        r++;
    return r;
}

/* Horizontal inset of a rounded corner at row i (0 = outermost row). */
static int corner_inset(int r, int i)
{
    int dy = r - i;
    return r - isqrt(r * r - dy * dy);
}

void gfx_fill_rounded(int x, int y, int w, int h, int r, u32 c)
{
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    for (int i = 0; i < r; i++) {
        int in = corner_inset(r, i);
        gfx_fill(x + in, y + i, w - 2 * in, 1, c);
        gfx_fill(x + in, y + h - 1 - i, w - 2 * in, 1, c);
    }
    gfx_fill(x, y + r, w, h - 2 * r, c);
}

void gfx_blend_rounded(int x, int y, int w, int h, int r, u32 c, u8 alpha)
{
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    for (int i = 0; i < r; i++) {
        int in = corner_inset(r, i);
        gfx_blend(x + in, y + i, w - 2 * in, 1, c, alpha);
        gfx_blend(x + in, y + h - 1 - i, w - 2 * in, 1, c, alpha);
    }
    gfx_blend(x, y + r, w, h - 2 * r, c, alpha);
}

void gfx_blit(int x, int y, int w, int h, const u32 *src, int src_stride)
{
    int sx = 0, sy = 0;
    if (x < cx0) { sx = cx0 - x; w -= sx; x = cx0; }
    if (y < cy0) { sy = cy0 - y; h -= sy; y = cy0; }
    if (x + w > cx1) w = cx1 - x;
    if (y + h > cy1) h = cy1 - y;
    if (w <= 0 || h <= 0)
        return;
    for (int j = 0; j < h; j++)
        memcpy(back + (y + j) * W + x,
               src + (sy + j) * src_stride + sx, w * 4);
}

void gfx_blit_scaled(int dx, int dy, int dw, int dh,
                     const u32 *src, int sw, int sh)
{
    if (dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0)
        return;
    for (int j = 0; j < dh; j++) {
        int yy = dy + j;
        if (yy < cy0 || yy >= cy1)
            continue;
        const u32 *srow = src + (j * sh / dh) * sw;
        u32 *drow = back + yy * W;
        for (int i = 0; i < dw; i++) {
            int xx = dx + i;
            if (xx >= cx0 && xx < cx1)
                drow[xx] = srow[i * sw / dw];
        }
    }
}

void gfx_char(int x, int y, char ch, u32 c)
{
    if (ch < 32 || ch > 126)
        ch = '?';
    const u8 *g = font8x16[ch - 32];
    for (int j = 0; j < FONT_H; j++) {
        u8 bits = g[j];
        for (int i = 0; i < FONT_W; i++)
            if (bits & (0x80 >> i))
                gfx_pixel(x + i, y + j, c);
    }
}

void gfx_text(int x, int y, const char *s, u32 c)
{
    for (; *s; s++, x += FONT_W)
        gfx_char(x, y, *s, c);
}

void gfx_text2(int x, int y, const char *s, u32 c)
{
    for (; *s; s++, x += FONT_W * 2) {
        char ch = *s;
        if (ch < 32 || ch > 126)
            ch = '?';
        const u8 *g = font8x16[ch - 32];
        for (int j = 0; j < FONT_H; j++) {
            u8 bits = g[j];
            for (int i = 0; i < FONT_W; i++)
                if (bits & (0x80 >> i)) {
                    gfx_pixel(x + i * 2,     y + j * 2,     c);
                    gfx_pixel(x + i * 2 + 1, y + j * 2,     c);
                    gfx_pixel(x + i * 2,     y + j * 2 + 1, c);
                    gfx_pixel(x + i * 2 + 1, y + j * 2 + 1, c);
                }
        }
    }
}

int gfx_text_w(const char *s)
{
    return strlen(s) * FONT_W;
}

/* Direct-to-front rendering for kernel panics (no compositor). */
static void front_char(int x, int y, char ch, u32 c)
{
    if (ch < 32 || ch > 126)
        ch = '?';
    const u8 *g = font8x16[ch - 32];
    for (int j = 0; j < FONT_H; j++)
        for (int i = 0; i < FONT_W; i++)
            if (g[j] & (0x80 >> i))
                fb[(y + j) * fb_stride + x + i] = c;
}

static void front_text(int x, int y, const char *s, u32 c)
{
    for (; *s; s++, x += FONT_W)
        front_char(x, y, *s, c);
}

void gfx_panic_screen(const char *msg)
{
    if (!active)
        return;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            fb[y * fb_stride + x] = RGB(0, 60, 160);

    front_text(60, 80,  ":(   Glass 67 ran into a problem", RGB(255, 255, 255));
    front_text(60, 120, msg, RGB(255, 255, 255));
    front_text(60, 150, "Register dump is on the serial console (COM1).",
               RGB(200, 220, 255));
    front_text(60, 170, "Reset the VM to reboot.", RGB(200, 220, 255));
}
