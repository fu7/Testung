#include "syscall.h"
#include "task.h"
#include "console.h"
#include "timer.h"
#include "paging.h"

bool syscall_handle(regs_t *r)
{
    switch (r->eax) {
    case 0:                                  /* exit(code) */
        task_mark_exit((int)r->ebx);
        return true;

    case 1: {                                /* write(buf, len) */
        u32 p = r->ebx, len = r->ecx;
        if (len > 65536 || p < USER_VIRT || p + len > USER_VIRT + USER_SIZE) {
            r->eax = (u32)-1;
            return false;
        }
        const char *s = (const char *)p;
        for (u32 i = 0; i < len; i++)
            putch(s[i]);
        r->eax = len;
        return false;
    }

    case 2:                                  /* getpid */
        r->eax = task_current_id();
        return false;

    case 3:                                  /* sleep(ms) */
        task_mark_sleep(r->ebx);
        return true;

    case 4:                                  /* ticks */
        r->eax = timer_ticks();
        return false;

    default:
        r->eax = (u32)-1;
        return false;
    }
}
