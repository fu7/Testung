#include "gui.h"
#include "gfx.h"
#include "theme.h"
#include "wm.h"
#include "icons.h"
#include "mouse.h"
#include "keyboard.h"
#include "console.h"
#include "timer.h"
#include "rtc.h"
#include "string.h"
#include "heap.h"
#include "power.h"
#include "apps.h"
#include "notify.h"
#include "disk.h"
#include "net.h"
#include "io.h"

#define TB_H   46

static u32 *wallpaper;
static int wall_style = WALL_BLOOM;
static u32 *wall_custom;
static int wall_cw, wall_ch;

static bool start_open;
static u32 start_t0;
static bool nc_open;                     /* notification center */
static bool ctx_open;                    /* desktop context menu */
static int ctx_x, ctx_y;

static window_t *drag_win;
static int drag_dx, drag_dy;
static window_t *resize_win;
static window_t *capture_win;
static u8 prev_buttons;

static char drag_path[256];
static bool drag_file_active;

static char clock_str[8] = "--:--";
static char date_str[16] = "";
static u32 last_clock;
static int desk_sel = -1;
static u32 desk_click_tick;
static int desk_click_idx = -1;
static u32 toast_seen_tick;

/* window open/minimize animations */
typedef struct {
    bool active;
    bool opening;                        /* false = minimizing */
    int icon;
    int wx, wy, ww, wh;                  /* window rect */
    u32 t0;
} anim_t;
static anim_t anim;
#define ANIM_T 14                        /* ticks */

static const int all_apps[] = {
    ICON_TERMINAL, ICON_EXPLORER, ICON_NOTEPAD, ICON_PAINT, ICON_SYSMON,
    ICON_SETTINGS, ICON_CALC, ICON_SNAKE, ICON_VIEWER, ICON_TASKMGR,
};
#define NAPPS 10
static const int pinned[] = {
    ICON_TERMINAL, ICON_EXPLORER, ICON_NOTEPAD,
    ICON_PAINT, ICON_SYSMON, ICON_SETTINGS,
};
#define NPIN 6

/* taskbar geometry (left-aligned) */
#define START_X   6
#define START_W   48
#define PIN_X     (START_X + START_W + 6)
#define PIN_W     48
#define THEME_BTN_W 36

static int tb_y(void)      { return gfx_h() - TB_H; }
static int clock_x(void)   { return gfx_w() - 92; }
static int theme_x(void)   { return clock_x() - THEME_BTN_W - 8; }

/* taskbar item list: pinned apps + running unpinned windows */
static int tb_items(int *icons)
{
    int n = 0;
    for (int i = 0; i < NPIN; i++)
        icons[n++] = pinned[i];
    for (int i = 0; i < wm_count; i++) {
        int ic = wm_order[i]->icon;
        bool have = false;
        for (int j = 0; j < n; j++)
            if (icons[j] == ic)
                have = true;
        if (!have && n < 16)
            icons[n++] = ic;
    }
    return n;
}

static int tb_icon_x(int idx) { return PIN_X + idx * PIN_W; }

/* ---------- wallpaper ---------- */

static const i8 sin64[64] = {
    0, 12, 25, 37, 49, 60, 70, 80, 90, 98, 106, 112, 117, 122, 125, 126,
    127, 126, 125, 122, 117, 112, 106, 98, 90, 80, 70, 60, 49, 37, 25, 12,
    0, -12, -25, -37, -49, -60, -70, -80, -90, -98, -106, -112, -117, -122,
    -125, -126, -127, -126, -125, -122, -117, -112, -106, -98, -90, -80,
    -70, -60, -49, -37, -25, -12,
};

static void glow(int gx, int gy, int R, u32 color, u8 max_a)
{
    int W = gfx_w(), H = gfx_h();
    int x0 = gx - R, x1 = gx + R, y0 = gy - R, y1 = gy + R;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W) x1 = W;
    if (y1 > H) y1 = H;
    u32 R2 = (u32)R * R;
    for (int y = y0; y < y1; y++) {
        int dy = y - gy;
        for (int x = x0; x < x1; x++) {
            int dx = x - gx;
            u32 d2 = (u32)(dx * dx + dy * dy);
            if (d2 >= R2)
                continue;
            u8 a = (u8)((u32)max_a * ((R2 - d2) >> 8) / (R2 >> 8));
            wallpaper[y * W + x] = gfx_mix(color, wallpaper[y * W + x], a);
        }
    }
}

static void wall_gradient(void)
{
    int W = gfx_w(), H = gfx_h();
    for (int y = 0; y < H; y++) {
        u32 c = gfx_mix(TH->wall_bottom, TH->wall_top, (u8)(y * 255 / H));
        for (int x = 0; x < W; x++)
            wallpaper[y * W + x] = c;
    }
}

static void wallpaper_gen(void)
{
    int W = gfx_w(), H = gfx_h();

    switch (wall_style) {
    case WALL_CUSTOM:
        if (wall_custom) {
            for (int y = 0; y < H; y++) {
                const u32 *srow = wall_custom + (y * wall_ch / H) * wall_cw;
                for (int x = 0; x < W; x++)
                    wallpaper[y * W + x] = srow[x * wall_cw / W];
            }
            return;
        }
        /* fall through to bloom if no image set */
        /* FALLTHRU */
    case WALL_BLOOM:
        wall_gradient();
        glow(W * 5 / 8, H * 3 / 8, H * 11 / 16, TH->wall_glow, TH->dark ? 80 : 110);
        glow(W * 2 / 7, H * 5 / 8, H / 2, theme_accent, TH->dark ? 56 : 70);
        glow(W * 5 / 8, H * 3 / 8, H / 4, RGB(255, 255, 255), TH->dark ? 26 : 60);
        break;

    case WALL_WAVES: {
        wall_gradient();
        for (int b = 0; b < 4; b++) {
            int base = H * (b + 2) / 7;
            int amp = H / 18;
            int thick = H / 36 + 2;
            u8 alpha = 26 + b * 8;
            for (int x = 0; x < W; x++) {
                int ph = (x * 128 / W + b * 18) & 63;
                int yc = base + sin64[ph] * amp / 127;
                for (int t = -thick; t <= thick; t++) {
                    int y = yc + t;
                    if (y < 0 || y >= H)
                        continue;
                    wallpaper[y * W + x] =
                        gfx_mix(theme_accent, wallpaper[y * W + x],
                                (u8)(alpha - alpha * (t < 0 ? -t : t) / (thick + 1)));
                }
            }
        }
        break;
    }

    case WALL_GRID: {
        wall_gradient();
        for (int x = 0; x < W; x += 48)
            for (int y = 0; y < H; y++)
                wallpaper[y * W + x] = gfx_mix(theme_accent, wallpaper[y * W + x], 22);
        for (int y = 0; y < H; y += 48)
            for (int x = 0; x < W; x++)
                wallpaper[y * W + x] = gfx_mix(theme_accent, wallpaper[y * W + x], 22);
        for (int y = 0; y < H; y += 48)
            for (int x = 0; x < W; x += 48)
                for (int j = -1; j <= 1; j++)
                    for (int i = -1; i <= 1; i++)
                        if (x + i >= 0 && x + i < W && y + j >= 0 && y + j < H)
                            wallpaper[(y + j) * W + x + i] =
                                gfx_mix(theme_accent,
                                        wallpaper[(y + j) * W + x + i], 90);
        break;
    }

    case WALL_SOLID:
        for (int i = 0; i < W * H; i++)
            wallpaper[i] = TH->wall_bottom;
        glow(W / 2, H / 2, H / 2, TH->wall_glow, TH->dark ? 24 : 40);
        break;
    }
}

void gui_theme_changed(void) { wallpaper_gen(); }
int  gui_wallpaper_style(void) { return wall_style; }

void gui_set_wallpaper_style(int style)
{
    wall_style = style;
    wallpaper_gen();
}

void gui_set_wallpaper_image(const u32 *px, int w, int h)
{
    u32 *copy = kmalloc(w * h * 4);
    if (!copy)
        return;
    memcpy(copy, px, w * h * 4);
    kfree(wall_custom);
    wall_custom = copy;
    wall_cw = w;
    wall_ch = h;
    wall_style = WALL_CUSTOM;
    wallpaper_gen();
    notify("Wallpaper", "Your drawing is now the wallpaper");
}

/* ---------- cursor ---------- */

static const char *cursor_img[] = {
    "X           ",
    "XX          ",
    "X.X         ",
    "X..X        ",
    "X...X       ",
    "X....X      ",
    "X.....X     ",
    "X......X    ",
    "X.......X   ",
    "X........X  ",
    "X.....XXXXX ",
    "X..X..X     ",
    "X.X X..X    ",
    "XX  X..X    ",
    "X    X..X   ",
    "     X..X   ",
    "      X..X  ",
    "      X..X  ",
    "       XX   ",
};

static void draw_cursor(int x, int y)
{
    for (int j = 0; j < 19; j++)
        for (int i = 0; i < 12; i++) {
            char c = cursor_img[j][i];
            if (c == 'X')
                gfx_pixel(x + i, y + j, RGB(20, 20, 24));
            else if (c == '.')
                gfx_pixel(x + i, y + j, RGB(250, 250, 252));
        }
}

static bool in_rect(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

/* ---------- desktop icons ---------- */

#define DESK_CELL_W 84
#define DESK_CELL_H 86

static int desk_rows(void)
{
    int r = (tb_y() - 16) / DESK_CELL_H;
    return r < 1 ? 1 : r;
}

static void desk_cell(int i, int *x, int *y)
{
    int rows = desk_rows();
    *x = 12 + (i / rows) * DESK_CELL_W;
    *y = 10 + (i % rows) * DESK_CELL_H;
}

static int desk_icon_at(int x, int y)
{
    for (int i = 0; i < NAPPS; i++) {
        int cx, cy;
        desk_cell(i, &cx, &cy);
        if (in_rect(x, y, cx, cy, DESK_CELL_W - 8, DESK_CELL_H - 6))
            return i;
    }
    return -1;
}

static void draw_desktop_icons(void)
{
    for (int i = 0; i < NAPPS; i++) {
        int cx, cy;
        desk_cell(i, &cx, &cy);
        if (i == desk_sel)
            gfx_blend_rounded(cx, cy, DESK_CELL_W - 8, DESK_CELL_H - 6, 6,
                              RGB(255, 255, 255), 40);
        icon_draw(all_apps[i], cx + (DESK_CELL_W - 8 - 32) / 2, cy + 8, 32);
        const char *name = icon_names[all_apps[i]];
        int tw = gfx_text_w(name);
        int tx = cx + (DESK_CELL_W - 8 - tw) / 2;
        /* label with a soft shadow for readability on any wallpaper */
        gfx_text(tx + 1, cy + 49, name, RGB(0, 0, 0));
        gfx_text(tx, cy + 48, name, RGB(245, 246, 250));
    }
}

/* ---------- taskbar ---------- */

static void draw_start_logo(int cx, int cy)
{
    int s = 8, gap = 2;
    u32 c = theme_accent;
    gfx_fill(cx - s - gap / 2, cy - s - gap / 2, s, s, c);
    gfx_fill(cx + gap / 2,     cy - s - gap / 2, s, s, c);
    gfx_fill(cx - s - gap / 2, cy + gap / 2,     s, s, c);
    gfx_fill(cx + gap / 2,     cy + gap / 2,     s, s, c);
}

static void draw_taskbar(void)
{
    int W = gfx_w(), y0 = tb_y();
    int mx = mouse_x(), my = mouse_y();

    gfx_blend(0, y0, W, TB_H, TH->taskbar, 235);
    gfx_fill(0, y0, W, 1, TH->border);

    if (in_rect(mx, my, START_X, y0 + 4, START_W, TB_H - 8) || start_open)
        gfx_blend_rounded(START_X, y0 + 4, START_W, TB_H - 8, 6, TH->hover, 30);
    draw_start_logo(START_X + START_W / 2, y0 + TB_H / 2);

    int icons[16];
    int n = tb_items(icons);
    for (int i = 0; i < n; i++) {
        int x = tb_icon_x(i);
        if (in_rect(mx, my, x, y0 + 4, PIN_W - 4, TB_H - 8))
            gfx_blend_rounded(x, y0 + 4, PIN_W - 4, TB_H - 8, 6, TH->hover, 30);
        icon_draw(icons[i], x + (PIN_W - 4 - 24) / 2, y0 + (TB_H - 24) / 2, 24);

        window_t *w = wm_find_icon(icons[i]);
        if (w) {
            bool foc = (w == wm_focused());
            gfx_fill_rounded(x + (PIN_W - 4) / 2 - (foc ? 8 : 3), y0 + TB_H - 5,
                             foc ? 16 : 6, 3, 1, foc ? theme_accent : TH->text_dim);
        }
    }

    /* theme toggle (sun / moon) */
    int txx = theme_x();
    if (in_rect(mx, my, txx, y0 + 7, THEME_BTN_W, TB_H - 14))
        gfx_blend_rounded(txx, y0 + 7, THEME_BTN_W, TB_H - 14, 6, TH->hover, 30);
    int ccx = txx + THEME_BTN_W / 2, ccy = y0 + TB_H / 2;
    if (theme_is_dark()) {
        for (int j = -7; j <= 7; j++)
            for (int i = -7; i <= 7; i++)
                if (i * i + j * j <= 49 && ((i - 4) * (i - 4) + (j - 3) * (j - 3) > 36))
                    gfx_pixel(ccx + i, ccy + j, RGB(240, 230, 160));
    } else {
        for (int j = -5; j <= 5; j++)
            for (int i = -5; i <= 5; i++)
                if (i * i + j * j <= 25)
                    gfx_pixel(ccx + i, ccy + j, RGB(250, 180, 40));
        for (int k = 7; k <= 9; k++) {
            gfx_pixel(ccx + k, ccy, RGB(250, 180, 40));
            gfx_pixel(ccx - k, ccy, RGB(250, 180, 40));
            gfx_pixel(ccx, ccy + k, RGB(250, 180, 40));
            gfx_pixel(ccx, ccy - k, RGB(250, 180, 40));
        }
    }

    /* clock (click opens the notification center) */
    if (in_rect(mx, my, clock_x(), y0 + 2, 88, TB_H - 4) || nc_open)
        gfx_blend_rounded(clock_x(), y0 + 4, 84, TB_H - 8, 6, TH->hover, 26);
    gfx_text(clock_x() + (84 - gfx_text_w(clock_str)) / 2, y0 + 6,
             clock_str, TH->text);
    gfx_text(clock_x() + (84 - gfx_text_w(date_str)) / 2, y0 + 24,
             date_str, TH->text_dim);
    if (notify_count() > 0)
        gfx_fill_rounded(clock_x() + 76, y0 + 6, 7, 7, 3, theme_accent);
}

/* ---------- start menu ---------- */

#define SM_W   448
#define SM_H   494
#define CELL_W 140
#define CELL_H 88
#define GRID_X 14
#define GRID_Y 86

static int sm_x(void) { return 8; }
static int sm_y(void) { return tb_y() - SM_H - 10; }

static int sm_anim_off(void)
{
    u32 dt = timer_ticks() - start_t0;
    if (dt >= 8)
        return 0;
    return (8 - (int)dt) * 5;
}

static void ring(int cx, int cy, int ro, int ri, u32 c)
{
    for (int j = -ro; j <= ro; j++)
        for (int i = -ro; i <= ro; i++) {
            int d2 = i * i + j * j;
            if (d2 <= ro * ro && d2 >= ri * ri)
                gfx_pixel(cx + i, cy + j, c);
        }
}

static void draw_start_menu(void)
{
    int x = sm_x(), y = sm_y() + sm_anim_off();
    int mx = mouse_x(), my = mouse_y();

    gfx_blend_rounded(x - 3, y - 3, SM_W + 10, SM_H + 10, 14, RGB(0, 0, 0), 50);
    gfx_blend_rounded(x, y, SM_W, SM_H, 12, TH->menu, 244);

    gfx_fill_rounded(x + 16, y + 18, SM_W - 32, 34, 17, TH->field);
    gfx_text(x + 40, y + 27, "Type here to search", TH->text_dim);
    ring(x + 28, y + 35, 6, 4, TH->text_dim);

    gfx_text(x + 22, y + 62, "Pinned", TH->text);

    for (int i = 0; i < NAPPS; i++) {
        int cx = x + GRID_X + (i % 3) * CELL_W;
        int cy = y + GRID_Y + (i / 3) * CELL_H;
        if (in_rect(mx, my, cx, cy, CELL_W - 8, CELL_H - 8))
            gfx_blend_rounded(cx, cy, CELL_W - 8, CELL_H - 8, 8, TH->hover, 26);
        icon_draw(all_apps[i], cx + (CELL_W - 8 - 32) / 2, cy + 8, 32);
        const char *name = icon_names[all_apps[i]];
        gfx_text(cx + (CELL_W - 8 - gfx_text_w(name)) / 2, cy + 50, name, TH->text);
    }

    int by = y + SM_H - 56;
    gfx_fill(x + 12, by, SM_W - 24, 1, TH->border);
    gfx_fill_rounded(x + 22, by + 12, 30, 30, 15, theme_accent);
    gfx_text(x + 33, by + 19, "v", RGB(255, 255, 255));
    gfx_text(x + 62, by + 19, "vali", TH->text);

    int rx = x + SM_W - 104;
    if (in_rect(mx, my, rx, by + 8, 38, 38))
        gfx_blend_rounded(rx, by + 8, 38, 38, 8, TH->hover, 30);
    ring(rx + 19, by + 27, 9, 6, TH->text);
    gfx_fill(rx + 19, by + 14, 8, 8, TH->menu);
    gfx_fill(rx + 24, by + 16, 6, 3, TH->text);

    int sx = x + SM_W - 56;
    if (in_rect(mx, my, sx, by + 8, 38, 38))
        gfx_blend_rounded(sx, by + 8, 38, 38, 8, TH->hover, 30);
    ring(sx + 19, by + 27, 9, 6, TH->text);
    gfx_fill(sx + 17, by + 13, 4, 10, TH->menu);
    gfx_fill(sx + 18, by + 13, 2, 10, TH->text);
}

static bool start_menu_click(int x, int y)
{
    int bx = sm_x(), by0 = sm_y();
    if (!in_rect(x, y, bx, by0, SM_W, SM_H))
        return false;

    for (int i = 0; i < NAPPS; i++) {
        int cx = bx + GRID_X + (i % 3) * CELL_W;
        int cy = by0 + GRID_Y + (i / 3) * CELL_H;
        if (in_rect(x, y, cx, cy, CELL_W - 8, CELL_H - 8)) {
            start_open = false;
            gui_launch(all_apps[i]);
            return true;
        }
    }
    int by = by0 + SM_H - 56;
    if (in_rect(x, y, bx + SM_W - 104, by + 8, 38, 38))
        power_reboot();
    if (in_rect(x, y, bx + SM_W - 56, by + 8, 38, 38))
        power_shutdown();
    return true;
}

/* ---------- desktop context menu ---------- */

static const char *ctx_items[] = {
    "Open Terminal", "New note", "Next wallpaper",
    "Display settings", "About Glass 67",
};
#define CTX_N 5
#define CTX_W 188
#define CTX_IH 30

static void draw_ctx_menu(void)
{
    int h = CTX_N * CTX_IH + 12;
    gfx_blend_rounded(ctx_x + 2, ctx_y + 3, CTX_W, h, 10, RGB(0, 0, 0), 50);
    gfx_blend_rounded(ctx_x, ctx_y, CTX_W, h, 10, TH->menu, 248);
    for (int i = 0; i < CTX_N; i++) {
        int iy = ctx_y + 6 + i * CTX_IH;
        if (in_rect(mouse_x(), mouse_y(), ctx_x + 6, iy, CTX_W - 12, CTX_IH - 2))
            gfx_blend_rounded(ctx_x + 6, iy, CTX_W - 12, CTX_IH - 2, 6,
                              TH->hover, 28);
        gfx_text(ctx_x + 18, iy + 6, ctx_items[i], TH->text);
    }
}

static bool ctx_click(int x, int y)
{
    int h = CTX_N * CTX_IH + 12;
    if (!in_rect(x, y, ctx_x, ctx_y, CTX_W, h))
        return false;
    int idx = (y - ctx_y - 6) / CTX_IH;
    switch (idx) {
    case 0: gui_launch(ICON_TERMINAL); break;
    case 1: gui_launch(ICON_NOTEPAD);  break;
    case 2:
        gui_set_wallpaper_style((wall_style + 1) % 4);
        break;
    case 3: gui_launch(ICON_SETTINGS); break;
    case 4:
        notify("Glass 67",
               "A from-scratch OS: kernel, GUI, apps & all");
        break;
    }
    return true;
}

/* ---------- notifications ---------- */

#define TOAST_TICKS 400

static bool toast_visible(void)
{
    u32 t = notify_last_tick();
    return t > toast_seen_tick && timer_ticks() - t < TOAST_TICKS;
}

static void toast_rect(int *x, int *y, int *w, int *h)
{
    *w = 320;
    *h = 64;
    *x = gfx_w() - *w - 14;
    *y = tb_y() - *h - 14;
}

static void draw_toast(void)
{
    const notification_t *n = notify_get(0);
    if (!n)
        return;
    int x, y, w, h;
    toast_rect(&x, &y, &w, &h);
    u32 dt = timer_ticks() - n->tick;
    if (dt < 8)
        x += (8 - (int)dt) * 8;          /* slide in from the right */
    gfx_blend_rounded(x + 2, y + 3, w, h, 10, RGB(0, 0, 0), 50);
    gfx_blend_rounded(x, y, w, h, 10, TH->menu, 248);
    gfx_fill_rounded(x, y, 4, h, 2, theme_accent);
    gfx_text(x + 16, y + 12, n->title, TH->text);
    gfx_text(x + 16, y + 34, n->text, TH->text_dim);
}

#define NC_W 340

static int nc_h(void)
{
    int n = notify_count();
    return 56 + (n ? n : 1) * 58;
}

static void draw_notif_center(void)
{
    int w = NC_W, h = nc_h();
    int x = gfx_w() - w - 10, y = tb_y() - h - 10;
    gfx_blend_rounded(x + 2, y + 3, w, h, 12, RGB(0, 0, 0), 50);
    gfx_blend_rounded(x, y, w, h, 12, TH->menu, 246);
    gfx_text(x + 16, y + 12, "Notifications", TH->text);
    gfx_text(x + w - 16 - gfx_text_w("Clear all"), y + 12, "Clear all",
             theme_accent);
    if (notify_count() == 0)
        gfx_text(x + 16, y + 50, "All caught up.", TH->text_dim);
    for (int i = 0; i < notify_count(); i++) {
        const notification_t *n = notify_get(i);
        int iy = y + 40 + i * 58;
        gfx_fill_rounded(x + 10, iy, w - 20, 52, 8, TH->field);
        gfx_text(x + 22, iy + 8, n->title, TH->text);
        gfx_text(x + 22, iy + 28, n->text, TH->text_dim);
    }
}

static bool nc_click(int x, int y)
{
    int w = NC_W, h = nc_h();
    int nx = gfx_w() - w - 10, ny = tb_y() - h - 10;
    if (!in_rect(x, y, nx, ny, w, h))
        return false;
    if (y < ny + 32 && x > nx + w - 110)
        notify_clear();
    return true;
}

/* ---------- app launching + animations ---------- */

static void start_anim(window_t *w, bool opening)
{
    anim.active = true;
    anim.opening = opening;
    anim.icon = w->icon;
    anim.wx = w->x;
    anim.wy = w->y;
    anim.ww = w->w;
    anim.wh = w->h;
    anim.t0 = timer_ticks();
}

static void draw_anim(void)
{
    if (!anim.active)
        return;
    u32 dt = timer_ticks() - anim.t0;
    if (dt >= ANIM_T) {
        anim.active = false;
        return;
    }
    int p = anim.opening ? (int)dt : (int)(ANIM_T - dt);   /* 0..ANIM_T */

    /* source: taskbar icon slot for this app */
    int icons[16];
    int n = tb_items(icons);
    int sx = START_X + START_W / 2, sy = tb_y() + TB_H / 2;
    for (int i = 0; i < n; i++)
        if (icons[i] == anim.icon)
            sx = tb_icon_x(i) + PIN_W / 2;

    int x = sx + (anim.wx - sx) * p / ANIM_T;
    int y = sy + (anim.wy - sy) * p / ANIM_T;
    int w = 24 + (anim.ww - 24) * p / ANIM_T;
    int h = 24 + (anim.wh - 24) * p / ANIM_T;
    gfx_blend_rounded(x, y, w, h, 10, theme_accent, 60);
    gfx_blend_rounded(x + 2, y + 2, w - 4, h - 4, 9, TH->surface, 90);
}

void gui_launch(int icon)
{
    window_t *w = wm_find_icon(icon);
    if (w) {
        if (w == wm_focused() && !w->minimized) {
            start_anim(w, false);
            w->minimized = true;
        } else {
            wm_focus(w);
        }
        return;
    }
    switch (icon) {
    case ICON_TERMINAL: app_terminal(); break;
    case ICON_EXPLORER: app_explorer(); break;
    case ICON_NOTEPAD:  app_notepad();  break;
    case ICON_PAINT:    app_paint();    break;
    case ICON_SYSMON:   app_sysmon();   break;
    case ICON_SETTINGS: app_settings(); break;
    case ICON_CALC:     app_calc();     break;
    case ICON_SNAKE:    app_snake();    break;
    case ICON_VIEWER:   app_viewer();   break;
    case ICON_TASKMGR:  app_taskmgr();  break;
    }
    w = wm_find_icon(icon);
    if (w)
        start_anim(w, true);
}

/* ---------- file drag-and-drop ---------- */

void gui_drag_file(const char *path)
{
    strncpy(drag_path, path, sizeof(drag_path) - 1);
    drag_path[sizeof(drag_path) - 1] = 0;
    drag_file_active = true;
}

static bool is_gim(const char *path)
{
    int n = strlen(path);
    return n > 4 && strcmp(path + n - 4, ".gim") == 0;
}

static void drop_file(int x, int y)
{
    window_t *w = wm_window_at(x, y);
    if (w) {
        if (w->icon == ICON_NOTEPAD)
            notepad_open(drag_path);
        else if (w->icon == ICON_VIEWER)
            viewer_open(drag_path);
    } else if (y < tb_y() && is_gim(drag_path)) {
        viewer_open(drag_path);          /* drop an image on the desktop */
    }
    drag_file_active = false;
}

/* ---------- compose + present ---------- */

static void update_clock(void)
{
    rtc_time_t t = rtc_read();
    ksprintf(clock_str, "%02d:%02d", t.hour, t.minute);
    ksprintf(date_str, "%02d/%02d/%d", t.day, t.month, t.year);
}

static void compose(void)
{
    int mx = mouse_x(), my = mouse_y();

    wm_hover_win = NULL;
    wm_hover_btn = 0;
    if (!drag_win && !resize_win && !start_open && !ctx_open && my < tb_y()) {
        window_t *w = wm_window_at(mx, my);
        if (w) {
            wm_hover_win = w;
            wm_hover_btn = wm_titlebar_button(w, mx, my);
        }
    }

    gfx_blit(0, 0, gfx_w(), gfx_h(), wallpaper, gfx_w());
    draw_desktop_icons();
    wm_draw_all();
    draw_anim();
    draw_taskbar();
    if (start_open)
        draw_start_menu();
    if (nc_open)
        draw_notif_center();
    else if (toast_visible())
        draw_toast();
    if (ctx_open)
        draw_ctx_menu();
    if (drag_file_active) {
        icon_draw(is_gim(drag_path) ? ICON_VIEWER : ICON_NOTEPAD,
                  mx + 10, my + 6, 20);
    }
    draw_cursor(mx, my);
    gfx_present();
}

/* ---------- input handling ---------- */

static void forward_mouse(window_t *w, int x, int y, int ev)
{
    if (!w || !w->on_mouse)
        return;
    int cx, cy, cw, ch;
    wm_content_rect(w, &cx, &cy, &cw, &ch);
    w->on_mouse(w, x - cx, y - cy, ev);
}

static void apply_snap(window_t *w, int x, int y)
{
    int W = gfx_w(), work_h = tb_y();
    int nx = w->x, ny = w->y, nw = w->w, nh = w->h;

    if (y <= 2) {
        nx = 0; ny = 0; nw = W; nh = work_h;
    } else if (x <= 2) {
        nx = 0; ny = 0; nw = W / 2; nh = work_h;
    } else if (x >= W - 3) {
        nx = W / 2; ny = 0; nw = W - W / 2; nh = work_h;
    } else {
        return;
    }
    w->x = nx; w->y = ny; w->w = nw; w->h = nh;
    if (w->on_resize)
        w->on_resize(w);
}

static void handle_taskbar_click(int x, int y)
{
    int y0 = tb_y();
    if (in_rect(x, y, START_X, y0, START_W, TB_H)) {
        start_open = !start_open;
        if (start_open)
            start_t0 = timer_ticks();
        nc_open = false;
        return;
    }
    int icons[16];
    int n = tb_items(icons);
    for (int i = 0; i < n; i++)
        if (in_rect(x, y, tb_icon_x(i), y0, PIN_W - 4, TB_H)) {
            gui_launch(icons[i]);
            return;
        }
    if (in_rect(x, y, theme_x(), y0, THEME_BTN_W, TB_H)) {
        theme_set_dark(!theme_is_dark());
        gui_theme_changed();
        return;
    }
    if (in_rect(x, y, clock_x(), y0, 92, TB_H)) {
        nc_open = !nc_open;
        toast_seen_tick = timer_ticks();
    }
}

static void desktop_click(int x, int y)
{
    int idx = desk_icon_at(x, y);
    desk_sel = idx;
    if (idx < 0)
        return;
    u32 now = timer_ticks();
    if (idx == desk_click_idx && now - desk_click_tick < 45) {
        gui_launch(all_apps[idx]);
        desk_click_tick = 0;
        return;
    }
    desk_click_idx = idx;
    desk_click_tick = now;
}

static void handle_mouse(mouse_event_t *ev)
{
    int x = ev->x, y = ev->y;
    bool down   = (ev->buttons & 1) && !(prev_buttons & 1);
    bool up     = !(ev->buttons & 1) && (prev_buttons & 1);
    bool rdown  = (ev->buttons & 2) && !(prev_buttons & 2);
    bool held   = (ev->buttons & 1) != 0;
    prev_buttons = ev->buttons;

    if (ev->wheel) {
        window_t *w = wm_window_at(x, y);
        if (w) {
            wm_wheel = ev->wheel;
            forward_mouse(w, x, y, M_WHEEL);
        }
    }

    if (resize_win) {
        if (held) {
            int nw = x - resize_win->x;
            int nh = y - resize_win->y;
            if (nw < resize_win->min_w) nw = resize_win->min_w;
            if (nh < resize_win->min_h) nh = resize_win->min_h;
            if (nw > gfx_w()) nw = gfx_w();
            if (nh > tb_y()) nh = tb_y();
            if (nw != resize_win->w || nh != resize_win->h) {
                resize_win->w = nw;
                resize_win->h = nh;
                if (resize_win->on_resize)
                    resize_win->on_resize(resize_win);
            }
        } else {
            resize_win = NULL;
        }
        return;
    }

    if (drag_win) {
        if (held) {
            drag_win->x = x - drag_dx;
            drag_win->y = y - drag_dy;
            if (drag_win->x < -drag_win->w + 80) drag_win->x = -drag_win->w + 80;
            if (drag_win->x > gfx_w() - 60)      drag_win->x = gfx_w() - 60;
            if (drag_win->y < 0)                 drag_win->y = 0;
            if (drag_win->y > tb_y() - 24)       drag_win->y = tb_y() - 24;
        } else {
            apply_snap(drag_win, x, y);
            drag_win = NULL;
        }
        return;
    }

    if (capture_win) {
        forward_mouse(capture_win, x, y, up ? M_UP : (held ? M_DRAG : M_MOVE));
        if (up) {
            capture_win = NULL;
            if (drag_file_active)
                drop_file(x, y);
        }
        return;
    }

    if (rdown) {
        start_open = false;
        nc_open = false;
        if (!wm_window_at(x, y) && y < tb_y()) {
            ctx_open = true;
            ctx_x = x;
            ctx_y = y;
            if (ctx_x + CTX_W > gfx_w())
                ctx_x = gfx_w() - CTX_W - 4;
            if (ctx_y + CTX_N * CTX_IH + 12 > tb_y())
                ctx_y = tb_y() - CTX_N * CTX_IH - 16;
        }
        return;
    }

    if (down) {
        if (ctx_open) {
            ctx_open = false;
            if (ctx_click(x, y))
                return;
        }
        if (start_open) {
            if (start_menu_click(x, y))
                return;
            start_open = false;
            if (y < tb_y())
                return;
        }
        if (nc_open) {
            if (nc_click(x, y))
                return;
            nc_open = false;
            if (y < tb_y())
                return;
        }
        if (toast_visible()) {
            int tx, ty, tw, th;
            toast_rect(&tx, &ty, &tw, &th);
            if (in_rect(x, y, tx, ty, tw, th)) {
                toast_seen_tick = timer_ticks();
                return;
            }
        }
        if (y >= tb_y()) {
            handle_taskbar_click(x, y);
            return;
        }
        window_t *w = wm_window_at(x, y);
        if (!w) {
            desktop_click(x, y);
            return;
        }
        desk_sel = -1;
        wm_focus(w);
        int btn = wm_titlebar_button(w, x, y);
        if (btn == 1) {
            wm_close(w);
        } else if (btn == 2) {
            start_anim(w, false);
            w->minimized = true;
        } else if (wm_in_titlebar(w, x, y)) {
            drag_win = w;
            drag_dx = x - w->x;
            drag_dy = y - w->y;
        } else if (w->resizable &&
                   x > w->x + w->w - 18 && y > w->y + w->h - 18) {
            resize_win = w;
        } else {
            capture_win = w;
            forward_mouse(w, x, y, M_DOWN);
        }
        return;
    }

    window_t *w = wm_window_at(x, y);
    if (w && !wm_in_titlebar(w, x, y))
        forward_mouse(w, x, y, held ? M_DRAG : M_MOVE);
}

void gui_run(void)
{
    theme_set_dark(true);
    wallpaper = kmalloc(gfx_w() * gfx_h() * 4);
    if (!wallpaper)
        panic("gui: cannot allocate wallpaper buffer", NULL);
    wallpaper_gen();
    mouse_init(gfx_w(), gfx_h());
    update_clock();
    last_clock = timer_ticks();

    app_terminal();
    compose();

    for (;;) {
        bool dirty = false;

        mouse_event_t ev;
        while (mouse_poll(&ev)) {
            handle_mouse(&ev);
            dirty = true;
        }

        int k;
        while ((k = kbd_try_getc()) >= 0) {
            if (k == 27 && (start_open || nc_open || ctx_open)) {
                start_open = nc_open = ctx_open = false;
            } else {
                window_t *f = wm_focused();
                if (f && f->on_key)
                    f->on_key(f, k);
            }
            dirty = true;
        }

        for (int i = 0; i < wm_count; i++) {
            window_t *w = wm_order[i];
            if (w->on_tick && w->on_tick(w))
                dirty = true;
        }

        net_poll();

        if (anim.active || (toast_visible() && timer_ticks() - notify_last_tick() < 10)
            || (start_open && timer_ticks() - start_t0 < 10))
            dirty = true;

        if (timer_ticks() - last_clock >= 100) {
            last_clock = timer_ticks();
            update_clock();
            sysmon_second();
            if (timer_uptime_seconds() % 10 == 0)
                disk_sync();             /* persist /disk every ~10 s */
            dirty = true;
        }

        if (dirty)
            compose();
        hlt();
    }
}
