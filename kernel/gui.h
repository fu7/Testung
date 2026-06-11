#pragma once
#include "common.h"

void gui_run(void) __attribute__((noreturn));
void gui_launch(int icon);
void gui_theme_changed(void);    /* regenerates the wallpaper */
