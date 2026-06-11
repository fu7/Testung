; Glass 67 user program startup
[bits 32]
section .text
global _start
extern main

_start:
    call main
    mov ebx, eax        ; exit(main's return value)
    xor eax, eax
    int 0x80
.hang:
    jmp .hang
