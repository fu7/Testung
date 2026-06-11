#include "theme.h"
#include "gfx.h"

u32 theme_accent = RGB(76, 140, 255);

static theme_t dark_theme;
static theme_t light_theme;
static bool dark_mode = true;

const theme_t *TH = &dark_theme;

static void rebuild(void)
{
    dark_theme = (theme_t){
        .dark = true,
        .wall_top = RGB(16, 26, 54),
        .wall_bottom = RGB(8, 10, 22),
        .wall_glow = theme_accent,
        .taskbar = RGB(24, 26, 34),
        .surface = RGB(32, 34, 42),
        .titlebar = RGB(24, 26, 34),
        .titlebar_unfocused = RGB(30, 32, 40),
        .border = RGB(58, 60, 70),
        .text = RGB(235, 238, 245),
        .text_dim = RGB(150, 155, 168),
        .accent = theme_accent,
        .hover = RGB(255, 255, 255),
        .close_hover = RGB(214, 56, 56),
        .menu = RGB(28, 30, 38),
        .field = RGB(20, 22, 28),
    };
    light_theme = (theme_t){
        .dark = false,
        .wall_top = RGB(120, 170, 250),
        .wall_bottom = RGB(190, 215, 250),
        .wall_glow = RGB(255, 255, 255),
        .taskbar = RGB(238, 240, 246),
        .surface = RGB(248, 249, 252),
        .titlebar = RGB(230, 233, 240),
        .titlebar_unfocused = RGB(240, 242, 247),
        .border = RGB(190, 194, 204),
        .text = RGB(24, 26, 32),
        .text_dim = RGB(110, 115, 128),
        .accent = theme_accent,
        .hover = RGB(0, 0, 0),
        .close_hover = RGB(214, 56, 56),
        .menu = RGB(242, 244, 249),
        .field = RGB(255, 255, 255),
    };
    TH = dark_mode ? &dark_theme : &light_theme;
}

void theme_set_dark(bool dark)
{
    dark_mode = dark;
    rebuild();
}

void theme_set_accent(u32 color)
{
    theme_accent = color;
    rebuild();
}

bool theme_is_dark(void)
{
    return dark_mode;
}

/* No C runtime constructors in a freestanding kernel: the GUI calls
   theme_set_dark(true) during init, which builds both palettes. */
