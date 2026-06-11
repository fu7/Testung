#pragma once
#include "common.h"

typedef struct {
    bool dark;
    u32 wall_top, wall_bottom;     /* wallpaper gradient */
    u32 wall_glow;                 /* bloom highlight */
    u32 taskbar;
    u32 surface;                   /* window background */
    u32 titlebar;
    u32 titlebar_unfocused;
    u32 border;
    u32 text;
    u32 text_dim;
    u32 accent;
    u32 hover;                     /* generic hover wash */
    u32 close_hover;
    u32 menu;                      /* start menu surface */
    u32 field;                     /* input field background */
} theme_t;

extern const theme_t *TH;
extern u32 theme_accent;

void theme_set_dark(bool dark);
void theme_set_accent(u32 color);
bool theme_is_dark(void);
