#pragma once
#include "common.h"

void gui_run(void) __attribute__((noreturn));
void gui_launch(int icon);
void gui_theme_changed(void);    /* regenerates the wallpaper */

/* wallpaper styles */
#define WALL_BLOOM  0
#define WALL_WAVES  1
#define WALL_GRID   2
#define WALL_SOLID  3
#define WALL_CUSTOM 4
void gui_set_wallpaper_style(int style);
int  gui_wallpaper_style(void);
void gui_set_wallpaper_image(const u32 *px, int w, int h);

/* file drag-and-drop (started by Files, dropped on Notepad/Viewer) */
void gui_drag_file(const char *path);
