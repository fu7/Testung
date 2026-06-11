#pragma once
#include "common.h"

typedef enum { T_READY, T_SLEEPING, T_ZOMBIE } tstate_t;

typedef struct task {
    u32 esp;                   /* saved kernel stack pointer */
    u32 kstack_top;            /* for TSS.esp0 */
    u8 *kstack;                /* kmalloc base, NULL for the boot task */
    int id;
    char name[16];
    tstate_t state;
    bool user;
    u32 wake_tick;
    u32 ticks_run;
    int exit_code;
    struct task *next;         /* ring */
} task_t;

extern bool task_started;

void    task_init(void);       /* makes the boot flow task 0 ("desktop") */
task_t *task_create(const char *name, void (*entry)(void));
task_t *task_create_user(const char *name, u32 entry, u32 user_esp);
void    task_yield(void);
void    task_exit(int code) __attribute__((noreturn));
void    task_sleep_ms(u32 ms);
bool    task_alive(int id);
int     task_exit_code(int id);
int     task_current_id(void);
int     task_kill(int id);     /* 0 ok */
void    task_mark_exit(int code);   /* from interrupt context (syscalls) */
void    task_mark_sleep(u32 ms);

u32     schedule(u32 cur_esp); /* called from isr_dispatch only */

/* iteration for ps / task manager */
int     task_count(void);
task_t *task_at(int idx);
