#pragma once
#include "common.h"

/* Special key codes returned by console_getc (above the ASCII range). */
#define KEY_UP    0x100
#define KEY_DOWN  0x101
#define KEY_LEFT  0x102
#define KEY_RIGHT 0x103
#define KEY_DEL   0x104

void putch(char c);                 /* write to VGA + mirror to serial */
void kprint(const char *s);
void kprintf(const char *fmt, ...);
int  console_getc(void);            /* blocking; polls keyboard + serial */
