#pragma once
#include "common.h"

void serial_init(void);
void serial_putc(char c);
int  serial_try_read(void);   /* -1 if no byte pending */
