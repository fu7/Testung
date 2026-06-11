#pragma once
#include "common.h"

enum {
    ICON_TERMINAL,
    ICON_EXPLORER,
    ICON_NOTEPAD,
    ICON_PAINT,
    ICON_SYSMON,
    ICON_SETTINGS,
    ICON_COUNT,
};

extern const char *icon_names[ICON_COUNT];

void icon_draw(int id, int x, int y, int size);
