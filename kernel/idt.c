#include "idt.h"
#include "io.h"
#include "console.h"
#include "vga.h"
#include "gfx.h"
#include "string.h"
#include "task.h"
#include "syscall.h"

struct idt_entry {
    u16 base_low;
    u16 sel;
    u8  zero;
    u8  flags;
    u16 base_high;
} __attribute__((packed));

struct idt_ptr {
    u16 limit;
    u32 base;
} __attribute__((packed));

static struct idt_entry idt[256];
static struct idt_ptr ip;
static irq_handler_t irq_handlers[16];

extern void idt_load(u32 idtr_addr);

#define ISR(n) extern void isr##n(void);
ISR(0)  ISR(1)  ISR(2)  ISR(3)  ISR(4)  ISR(5)  ISR(6)  ISR(7)
ISR(8)  ISR(9)  ISR(10) ISR(11) ISR(12) ISR(13) ISR(14) ISR(15)
ISR(16) ISR(17) ISR(18) ISR(19) ISR(20) ISR(21) ISR(22) ISR(23)
ISR(24) ISR(25) ISR(26) ISR(27) ISR(28) ISR(29) ISR(30) ISR(31)
ISR(48) ISR(128)
#define IRQ(n) extern void irq##n(void);
IRQ(0)  IRQ(1)  IRQ(2)  IRQ(3)  IRQ(4)  IRQ(5)  IRQ(6)  IRQ(7)
IRQ(8)  IRQ(9)  IRQ(10) IRQ(11) IRQ(12) IRQ(13) IRQ(14) IRQ(15)

static const char *exception_names[32] = {
    "Divide-by-zero", "Debug", "NMI", "Breakpoint",
    "Overflow", "Bound range exceeded", "Invalid opcode", "Device not available",
    "Double fault", "Coprocessor segment overrun", "Invalid TSS", "Segment not present",
    "Stack-segment fault", "General protection fault", "Page fault", "Reserved",
    "x87 FP exception", "Alignment check", "Machine check", "SIMD FP exception",
    "Virtualization exception", "Control protection", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved",
};

static void idt_set_dpl(int n, u32 base, u8 flags)
{
    idt[n].base_low  = base & 0xFFFF;
    idt[n].base_high = (base >> 16) & 0xFFFF;
    idt[n].sel       = 0x08;
    idt[n].zero      = 0;
    idt[n].flags     = flags;
}

static void idt_set(int n, u32 base)
{
    idt_set_dpl(n, base, 0x8E);         /* present, ring0, 32-bit interrupt gate */
}

static void pic_remap(void)
{
    outb(0x20, 0x11); io_wait();        /* ICW1: init, cascade, ICW4 */
    outb(0xA0, 0x11); io_wait();
    outb(0x21, 0x20); io_wait();        /* master offset 0x20 */
    outb(0xA1, 0x28); io_wait();        /* slave offset 0x28 */
    outb(0x21, 0x04); io_wait();        /* slave on IRQ2 */
    outb(0xA1, 0x02); io_wait();
    outb(0x21, 0x01); io_wait();        /* 8086 mode */
    outb(0xA1, 0x01); io_wait();
    outb(0x21, 0xF8);                   /* unmask IRQ0 (timer), IRQ1 (kbd), IRQ2 (cascade) */
    outb(0xA1, 0xEF);                   /* unmask IRQ12 (PS/2 mouse) */
}

void idt_init(void)
{
    memset(idt, 0, sizeof(idt));

#define S(n) idt_set(n, (u32)isr##n);
    S(0)  S(1)  S(2)  S(3)  S(4)  S(5)  S(6)  S(7)
    S(8)  S(9)  S(10) S(11) S(12) S(13) S(14) S(15)
    S(16) S(17) S(18) S(19) S(20) S(21) S(22) S(23)
    S(24) S(25) S(26) S(27) S(28) S(29) S(30) S(31)
#undef S
#define Q(n) idt_set(32 + n, (u32)irq##n);
    Q(0)  Q(1)  Q(2)  Q(3)  Q(4)  Q(5)  Q(6)  Q(7)
    Q(8)  Q(9)  Q(10) Q(11) Q(12) Q(13) Q(14) Q(15)
#undef Q
    idt_set(48, (u32)isr48);                  /* kernel yield */
    idt_set_dpl(128, (u32)isr128, 0xEE);      /* syscall, callable from ring 3 */

    pic_remap();

    ip.limit = sizeof(idt) - 1;
    ip.base  = (u32)&idt;
    idt_load((u32)&ip);
}

void irq_register(int irq, irq_handler_t handler)
{
    if (irq >= 0 && irq < 16)
        irq_handlers[irq] = handler;
}

void panic(const char *msg, regs_t *r)
{
    cli();
    console_set_hook(NULL);
    gfx_panic_screen(msg);              /* no-op when not in graphics mode */
    vga_set_color(VGA_WHITE, VGA_BLUE);
    vga_clear();
    kprintf("\n  *** KERNEL PANIC ***\n\n  %s\n\n", msg);
    if (r) {
        kprintf("  int=%u err=0x%x\n", r->int_no, r->err_code);
        kprintf("  eip=%p cs=0x%x eflags=0x%x\n", r->eip, r->cs, r->eflags);
        kprintf("  eax=%p ebx=%p ecx=%p edx=%p\n", r->eax, r->ebx, r->ecx, r->edx);
        kprintf("  esi=%p edi=%p ebp=%p ds=0x%x\n", r->esi, r->edi, r->ebp, r->ds);
        if (r->int_no == 14) {
            u32 cr2;
            __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
            kprintf("  cr2=%p\n", cr2);
        }
    }
    kprint("\n  System halted.\n");
    for (;;)
        hlt();
}

u32 isr_dispatch(regs_t *r)
{
    if (r->int_no == 128) {                  /* syscall */
        if (syscall_handle(r))
            return schedule((u32)r);
        return (u32)r;
    }
    if (r->int_no == 48)                     /* voluntary yield */
        return schedule((u32)r);

    if (r->int_no >= 32 && r->int_no < 48) {
        int irq = r->int_no - 32;
        if (irq_handlers[irq])
            irq_handlers[irq](r);
        if (irq >= 8)
            outb(0xA0, 0x20);
        outb(0x20, 0x20);
        if (irq == 0)                        /* timer: preempt */
            return schedule((u32)r);
        return (u32)r;
    }
    if (r->int_no < 32) {
        if ((r->cs & 3) == 3) {              /* fault in ring 3: kill the task */
            kprintf("\nuser task killed: %s (eip=%p err=0x%x)\n",
                    exception_names[r->int_no], r->eip, r->err_code);
            task_kill(task_current_id());
            return schedule((u32)r);
        }
        panic(exception_names[r->int_no], r);
    }
    return (u32)r;
}
