; Kernel entry: first bytes of the flat binary at 0x10000.
[bits 32]

section .text.entry

global _start
extern kmain
extern __bss_start
extern __bss_end

_start:
    cli
    cld
    mov esp, 0x90000

    ; zero the BSS (the flat binary only contains text/data)
    mov edi, __bss_start
    mov ecx, __bss_end
    sub ecx, edi
    shr ecx, 2
    xor eax, eax
    rep stosd

    call kmain
.hang:
    cli
    hlt
    jmp .hang

section .text

; void gdt_flush(u32 gdtr_addr)
global gdt_flush
gdt_flush:
    mov eax, [esp+4]
    lgdt [eax]
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    jmp 0x08:.reload
.reload:
    ret

; void idt_load(u32 idtr_addr)
global idt_load
idt_load:
    mov eax, [esp+4]
    lidt [eax]
    ret
