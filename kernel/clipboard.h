#pragma once
#include "common.h"

void clipboard_set(const char *text, int len);
const char *clipboard_get(void);           /* NUL-terminated, may be empty */
