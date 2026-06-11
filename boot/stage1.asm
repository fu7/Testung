; Glass 67 stage-1 bootloader (MBR, 512 bytes)
; Loads stage 2 (sectors 1-8) to 0x7E00 and jumps to it.

[org 0x7C00]
[bits 16]

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti
    cld
    mov [boot_drive], dl

    ; require INT 13h extensions
    mov ah, 0x41
    mov bx, 0x55AA
    int 0x13
    jc fail
    cmp bx, 0xAA55
    jne fail

    ; read stage 2
    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    jc fail

    mov dl, [boot_drive]
    jmp 0:0x7E00

fail:
    mov si, msg_fail
.print:
    lodsb
    test al, al
    jz .hang
    mov ah, 0x0E
    mov bx, 0x0007
    int 0x10
    jmp .print
.hang:
    hlt
    jmp .hang

align 4
dap:
    db 0x10, 0
    dw 8                    ; 8 sectors = 4 KiB
    dw 0x7E00               ; offset
    dw 0                    ; segment
    dq 1                    ; LBA

boot_drive: db 0
msg_fail:   db "Glass 67: stage1 disk error", 13, 10, 0

times 510-($-$$) db 0
dw 0xAA55
