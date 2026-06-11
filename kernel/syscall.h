#pragma once
#include "common.h"

/* Glass 67 syscalls (int 0x80, number in eax, args in ebx/ecx):
   0 exit(code)   1 write(buf, len)   2 getpid()   3 sleep(ms)   4 ticks() */

bool syscall_handle(regs_t *r);   /* true if the scheduler should run */
