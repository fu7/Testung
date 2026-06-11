#include "task.h"
#include "heap.h"
#include "string.h"
#include "timer.h"
#include "io.h"
#include "gdt.h"

#define KSTACK_SIZE 16384

bool task_started;

static task_t boot_task;
static task_t *current;
static int next_id = 1;
static int last_exit_id = -1, last_exit_code;

void task_init(void)
{
    memset(&boot_task, 0, sizeof(boot_task));
    strcpy(boot_task.name, "desktop");
    boot_task.kstack_top = 0x90000;
    boot_task.state = T_READY;
    boot_task.next = &boot_task;
    current = &boot_task;
    task_started = true;
}

int task_current_id(void) { return current ? current->id : 0; }

/* Build the fake interrupt frame isr_common unwinds. Returns the new esp. */
static u32 build_frame(u8 *kstack_top, u32 entry, bool user, u32 user_esp,
                       u32 ret_addr)
{
    u32 *sp = (u32 *)kstack_top;

    if (user) {
        *--sp = 0x23;              /* ss */
        *--sp = user_esp;          /* esp */
    } else if (ret_addr) {
        *--sp = ret_addr;          /* where 'entry' returns to */
    }
    *--sp = 0x202;                 /* eflags (IF set) */
    *--sp = user ? 0x1B : 0x08;    /* cs */
    *--sp = entry;                 /* eip */
    *--sp = 0;                     /* err_code */
    *--sp = 0;                     /* int_no */
    for (int i = 0; i < 8; i++)    /* pusha block */
        *--sp = 0;
    *--sp = user ? 0x23 : 0x10;    /* saved ds */
    return (u32)sp;
}

static void task_exit0(void)
{
    task_exit(0);
}

static task_t *task_alloc(const char *name)
{
    task_t *t = kmalloc(sizeof(task_t));
    if (!t)
        return NULL;
    memset(t, 0, sizeof(*t));
    t->kstack = kmalloc(KSTACK_SIZE);
    if (!t->kstack) {
        kfree(t);
        return NULL;
    }
    t->kstack_top = (u32)t->kstack + KSTACK_SIZE;
    strncpy(t->name, name, sizeof(t->name) - 1);
    t->state = T_READY;
    return t;
}

static void enqueue(task_t *t)
{
    u32 f = irq_save();
    t->id = next_id++;
    t->next = current->next;
    current->next = t;
    irq_restore(f);
}

task_t *task_create(const char *name, void (*entry)(void))
{
    task_t *t = task_alloc(name);
    if (!t)
        return NULL;
    t->esp = build_frame((u8 *)t->kstack_top, (u32)entry, false, 0,
                         (u32)task_exit0);
    enqueue(t);
    return t;
}

task_t *task_create_user(const char *name, u32 entry, u32 user_esp)
{
    task_t *t = task_alloc(name);
    if (!t)
        return NULL;
    t->user = true;
    t->esp = build_frame((u8 *)t->kstack_top, entry, true, user_esp, 0);
    enqueue(t);
    return t;
}

void task_yield(void)
{
    if (task_started)
        __asm__ volatile("int $48");
}

void task_mark_exit(int code)
{
    current->exit_code = code;
    current->state = T_ZOMBIE;
    last_exit_id = current->id;
    last_exit_code = code;
}

void task_mark_sleep(u32 ms)
{
    current->wake_tick = timer_ticks() + (ms * TIMER_HZ + 999) / 1000;
    current->state = T_SLEEPING;
}

void task_exit(int code)
{
    u32 f = irq_save();
    task_mark_exit(code);
    irq_restore(f);
    for (;;)
        task_yield();
}

void task_sleep_ms(u32 ms)
{
    current->wake_tick = timer_ticks() + (ms * TIMER_HZ + 999) / 1000;
    current->state = T_SLEEPING;
    task_yield();
}

static task_t *find(int id)
{
    task_t *t = current;
    do {
        if (t->id == id)
            return t;
        t = t->next;
    } while (t != current);
    return NULL;
}

bool task_alive(int id)
{
    u32 f = irq_save();
    task_t *t = find(id);
    bool alive = t && t->state != T_ZOMBIE;
    irq_restore(f);
    return alive;
}

int task_exit_code(int id)
{
    u32 f = irq_save();
    task_t *t = find(id);
    int code = t ? t->exit_code
                 : (id == last_exit_id ? last_exit_code : -1);
    irq_restore(f);
    return code;
}

int task_kill(int id)
{
    u32 f = irq_save();
    task_t *t = find(id);
    int rc = -1;
    if (t && t != &boot_task) {
        t->state = T_ZOMBIE;
        t->exit_code = -9;
        last_exit_id = t->id;
        last_exit_code = -9;
        rc = 0;
    }
    irq_restore(f);
    return rc;
}

int task_count(void)
{
    if (!task_started)
        return 0;
    u32 f = irq_save();
    int n = 0;
    task_t *t = current;
    do {
        n++;
        t = t->next;
    } while (t != current && n < 64);
    irq_restore(f);
    return n;
}

task_t *task_at(int idx)
{
    u32 f = irq_save();
    task_t *t = current;
    while (idx-- > 0 && t)
        t = t->next == current ? NULL : t->next;
    irq_restore(f);
    return t;
}

/*
 * Round-robin scheduler. Runs with interrupts disabled (interrupt gate).
 * cur_esp is the interrupted task's stack pointer holding its frame;
 * the return value is the stack pointer of the task to resume.
 */
u32 schedule(u32 cur_esp)
{
    if (!task_started)
        return cur_esp;

    current->esp = cur_esp;
    current->ticks_run++;

    task_t *prev = current;
    task_t *t = current->next;
    for (int guard = 0; guard < 128; guard++) {
        if (t->state == T_ZOMBIE && t != current) {
            /* reap: unlink and free */
            task_t *dead = t;
            prev->next = t->next;
            t = t->next;
            kfree(dead->kstack);
            kfree(dead);
            continue;
        }
        if (t->state == T_SLEEPING && timer_ticks() >= t->wake_tick)
            t->state = T_READY;
        if (t->state == T_READY)
            break;
        prev = t;
        t = t->next;
    }

    if (t->state != T_READY)
        t = &boot_task;            /* the desktop task is always runnable */

    current = t;
    tss_set_esp0(t->kstack_top);
    return t->esp;
}
