#pragma once
#include "common.h"

void kbd_init(void);
int  kbd_try_getc(void);   /* -1 if buffer empty; else char or KEY_* code */
