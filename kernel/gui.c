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
#include "io.h"

#define TB_H   46
#define SM_W   452
#define SM_H   400

static u32 *wallpaper;
static bool start_open;
static window_t *drag_win;
static int drag_dx, drag_dy;
static window_t *capture_win;
static u8 prev_buttons;
static char clock_str[8] = "--:--";
static char date_str[16] = "";
static u32 last_clock;

static const int pinned[] = {
    ICON_TERMINAL, ICON_EXPLORER, ICON_NOTEPAD,
    ICON_PAINT, ICON_SYSMON, ICON_SETTINGS,
};
#define NPIN 6

/* taskbar geometry (left-aligned, as requested) */
#define START_X   6
#define START_W   48
#define PIN_X     (START_X + START_W + 6)
#define PIN_W     48
#define THEME_BTN_W 36

static int tb_y(void)      { return gfx_h() - TB_H; }
static int clock_x(void)   { return gfx_w() - 92; }
static int theme_x(void)   { return clock_x() - THEME_BTN_W - 8; }

/* ---------- wallpaper ---------- */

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

static void wallpaper_gen(void)
{
    int W = gfx_w(), H = gfx_h();
    for (int y = 0; y < H; y++) {
        u32 c = gfx_mix(TH->wall_bottom, TH->wall_top, (u8)(y * 255 / H));
        for (int x = 0; x < W; x++)
            wallpaper[y * W + x] = c;
    }
    glow(W * 5 / 8, H * 3 / 8, H * 11 / 16, TH->wall_glow, TH->dark ? 80 : 110);
    glow(W * 2 / 7, H * 5 / 8, H / 2, theme_accent, TH->dark ? 56 : 70);
    glow(W * 5 / 8, H * 3 / 8, H / 4, RGB(255, 255, 255), TH->dark ? 26 : 60);
}

void gui_theme_changed(void)
{
    wallpaper_gen();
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

/* ---------- taskbar ---------- */

static bool in_rect(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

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

    /* start button */
    if (in_rect(mx, my, START_X, y0 + 4, START_W, TB_H - 8) || start_open)
        gfx_blend_rounded(START_X, y0 + 4, START_W, TB_H - 8, 6, TH->hover, 30);
    draw_start_logo(START_X + START_W / 2, y0 + TB_H / 2);

    /* pinned apps */
    for (int i = 0; i < NPIN; i++) {
        int x = PIN_X + i * PIN_W;
        if (in_rect(mx, my, x, y0 + 4, PIN_W - 4, TB_H - 8))
            gfx_blend_rounded(x, y0 + 4, PIN_W - 4, TB_H - 8, 6, TH->hover, 30);
        icon_draw(pinned[i], x + (PIN_W - 4 - 24) / 2, y0 + (TB_H - 24) / 2, 24);

        window_t *w = wm_find_icon(pinned[i]);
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
        /* moon: disk with a bite */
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

    /* clock */
    gfx_text(clock_x() + (84 - gfx_text_w(clock_str)) / 2, y0 + 6,
             clock_str, TH->text);
    gfx_text(clock_x() + (84 - gfx_text_w(date_str)) / 2, y0 + 24,
             date_str, TH->text_dim);
}

/* ---------- start menu ---------- */

static int sm_x(void) { return 8; }
static int sm_y(void) { return tb_y() - SM_H - 10; }

#define CELL_W 142
#define CELL_H 102
#define GRID_X 14
#define GRID_Y 86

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
    int x = sm_x(), y = sm_y();
    int mx = mouse_x(), my = mouse_y();

    gfx_blend_rounded(x - 3, y - 3, SM_W + 10, SM_H + 10, 14, RGB(0, 0, 0), 50);
    gfx_blend_rounded(x, y, SM_W, SM_H, 12, TH->menu, 244);

    /* search pill (decorative, like Win11) */
    gfx_fill_rounded(x + 16, y + 18, SM_W - 32, 34, 17, TH->field);
    gfx_text(x + 40, y + 27, "Type here to search", TH->text_dim);
    ring(x + 28, y + 35, 6, 4, TH->text_dim);

    gfx_text(x + 22, y + 62, "Pinned", TH->text);

    for (int i = 0; i < NPIN; i++) {
        int cx = x + GRID_X + (i % 3) * CELL_W;
        int cy = y + GRID_Y + (i / 3) * CELL_H;
        if (in_rect(mx, my, cx, cy, CELL_W - 8, CELL_H - 8))
            gfx_blend_rounded(cx, cy, CELL_W - 8, CELL_H - 8, 8, TH->hover, 26);
        icon_draw(pinned[i], cx + (CELL_W - 8 - 32) / 2, cy + 14, 32);
        const char *name = icon_names[pinned[i]];
        gfx_text(cx + (CELL_W - 8 - gfx_text_w(name)) / 2, cy + 58, name, TH->text);
    }

    /* bottom bar: user + power */
    int by = y + SM_H - 56;
    gfx_fill(x + 12, by, SM_W - 24, 1, TH->border);
    gfx_fill_rounded(x + 22, by + 12, 30, 30, 15, theme_accent);
    gfx_text(x + 33, by + 19, "v", RGB(255, 255, 255));
    gfx_text(x + 62, by + 19, "vali", TH->text);

    /* reboot */
    int rx = x + SM_W - 104;
    if (in_rect(mx, my, rx, by + 8, 38, 38))
        gfx_blend_rounded(rx, by + 8, 38, 38, 8, TH->hover, 30);
    ring(rx + 19, by + 27, 9, 6, TH->text);
    gfx_fill(rx + 19, by + 14, 8, 8, TH->menu);     /* gap in the ring */
    gfx_fill(rx + 24, by + 16, 6, 3, TH->text);     /* arrow head */

    /* shutdown */
    int sx = x + SM_W - 56;
    if (in_rect(mx, my, sx, by + 8, 38, 38))
        gfx_blend_rounded(sx, by + 8, 38, 38, 8, TH->hover, 30);
    ring(sx + 19, by + 27, 9, 6, TH->text);
    gfx_fill(sx + 17, by + 13, 4, 10, TH->menu);
    gfx_fill(sx + 18, by + 13, 2, 10, TH->text);
}

static bool start_menu_click(int x, int y)
{
    int bx = sm_x(), by = sm_y();
    if (!in_rect(x, y, bx, by, SM_W, SM_H))
        return false;

    for (int i = 0; i < NPIN; i++) {
        int cx = bx + GRID_X + (i % 3) * CELL_W;
        int cy = by + GRID_Y + (i / 3) * CELL_H;
        if (in_rect(x, y, cx, cy, CELL_W - 8, CELL_H - 8)) {
            start_open = false;
            gui_launch(pinned[i]);
            return true;
        }
    }
    int bby = by + SM_H - 56;
    if (in_rect(x, y, bx + SM_W - 104, bby + 8, 38, 38))
        power_reboot();
    if (in_rect(x, y, bx + SM_W - 56, bby + 8, 38, 38))
        power_shutdown();
    return true;
}

/* ---------- app launching ---------- */

void gui_launch(int icon)
{
    window_t *w = wm_find_icon(icon);
    if (w) {
        if (w == wm_focused() && !w->minimized)
            w->minimized = true;
        else
            wm_focus(w);
        return;
    }
    switch (icon) {
    case ICON_TERMINAL: app_terminal(); break;
    case ICON_EXPLORER: app_explorer(); break;
    case ICON_NOTEPAD:  app_notepad();  break;
    case ICON_PAINT:    app_paint();    break;
    case ICON_SYSMON:   app_sysmon();   break;
    case ICON_SETTINGS: app_settings(); break;
    }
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

    /* hover state for window chrome */
    wm_hover_win = NULL;
    wm_hover_btn = 0;
    if (!drag_win && !start_open && my < tb_y()) {
        window_t *w = wm_window_at(mx, my);
        if (w) {
            wm_hover_win = w;
            wm_hover_btn = wm_titlebar_button(w, mx, my);
        }
    }

    gfx_blit(0, 0, gfx_w(), gfx_h(), wallpaper, gfx_w());
    wm_draw_all();
    draw_taskbar();
    if (start_open)
        draw_start_menu();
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

static void handle_taskbar_click(int x, int y)
{
    int y0 = tb_y();
    if (in_rect(x, y, START_X, y0, START_W, TB_H)) {
        start_open = !start_open;
        return;
    }
    for (int i = 0; i < NPIN; i++)
        if (in_rect(x, y, PIN_X + i * PIN_W, y0, PIN_W - 4, TB_H)) {
            gui_launch(pinned[i]);
            return;
        }
    if (in_rect(x, y, theme_x(), y0, THEME_BTN_W, TB_H)) {
        theme_set_dark(!theme_is_dark());
        gui_theme_changed();
    }
}

static void handle_mouse(mouse_event_t *ev)
{
    int x = ev->x, y = ev->y;
    bool down = (ev->buttons & 1) && !(prev_buttons & 1);
    bool up   = !(ev->buttons & 1) && (prev_buttons & 1);
    bool held = (ev->buttons & 1) != 0;
    prev_buttons = ev->buttons;

    if (drag_win) {
        if (held) {
            drag_win->x = x - drag_dx;
            drag_win->y = y - drag_dy;
            if (drag_win->x < -drag_win->w + 80) drag_win->x = -drag_win->w + 80;
            if (drag_win->x > gfx_w() - 60)      drag_win->x = gfx_w() - 60;
            if (drag_win->y < 0)                 drag_win->y = 0;
            if (drag_win->y > tb_y() - 24)       drag_win->y = tb_y() - 24;
        } else {
            drag_win = NULL;
        }
        return;
    }

    if (capture_win) {
        forward_mouse(capture_win, x, y, up ? M_UP : (held ? M_DRAG : M_MOVE));
        if (up)
            capture_win = NULL;
        return;
    }

    if (down) {
        if (start_open) {
            if (start_menu_click(x, y))
                return;
            start_open = false;          /* click outside closes the menu */
            if (y < tb_y())
                return;                  /* swallow the click */
        }
        if (y >= tb_y()) {
            handle_taskbar_click(x, y);
            return;
        }
        window_t *w = wm_window_at(x, y);
        if (!w)
            return;
        wm_focus(w);
        int btn = wm_titlebar_button(w, x, y);
        if (btn == 1) {
            wm_close(w);
        } else if (btn == 2) {
            w->minimized = true;
        } else if (wm_in_titlebar(w, x, y)) {
            drag_win = w;
            drag_dx = x - w->x;
            drag_dy = y - w->y;
        } else {
            capture_win = w;
            forward_mouse(w, x, y, M_DOWN);
        }
        return;
    }

    /* plain movement */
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

    app_terminal();                      /* greet the user with a terminal */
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
            if (k == 27 && start_open) {
                start_open = false;
            } else {
                window_t *f = wm_focused();
                if (f && f->on_key)
                    f->on_key(f, k);
            }
            dirty = true;
        }

        if (timer_ticks() - last_clock >= 100) {
            last_clock = timer_ticks();
            update_clock();
            sysmon_second();
            dirty = true;
        }

        if (dirty)
            compose();
        hlt();
    }
}
