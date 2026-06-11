; ValiOS stage-1 bootloader (MBR, 512 bytes)
; - collects the BIOS E820 memory map at 0x8000
; - enables the A20 line
; - loads the kernel (up to 256 KiB) from LBA 1 to 0x10000 via INT 13h extensions
; - enters 32-bit protected mode and jumps to the kernel

[org 0x7C00]
[bits 16]

KERNEL_SECTORS  equ 512                 ; 256 KiB
KERNEL_SEG      equ 0x1000              ; physical 0x10000
E820_COUNT      equ 0x8000              ; u32 entry count
E820_BUF        equ 0x8004              ; entries, 24 bytes each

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

    mov si, msg_boot
    call print

    ; ---- E820 memory map ----
    xor ebx, ebx
    mov di, E820_BUF
    xor bp, bp
.e820_loop:
    mov eax, 0xE820
    mov edx, 0x534D4150                 ; 'SMAP'
    mov ecx, 24
    int 0x15
    jc .e820_done
    cmp eax, 0x534D4150
    jne .e820_done
    inc bp
    add di, 24
    cmp bp, 64
    jae .e820_done
    test ebx, ebx
    jnz .e820_loop
.e820_done:
    mov [E820_COUNT], bp
    mov word [E820_COUNT+2], 0

    ; ---- enable A20 (fast gate) ----
    in al, 0x92
    or al, 2
    out 0x92, al

    ; ---- require INT 13h extensions ----
    mov ah, 0x41
    mov bx, 0x55AA
    mov dl, [boot_drive]
    int 0x13
    jc disk_fail
    cmp bx, 0xAA55
    jne disk_fail

    ; ---- read kernel: 8 chunks of 64 sectors ----
    mov cx, KERNEL_SECTORS / 64
.read_loop:
    push cx
    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    jc disk_fail
    add word [dap_seg], (64*512)/16     ; advance buffer by 32 KiB
    add dword [dap_lba], 64
    pop cx
    loop .read_loop

    ; ---- protected mode ----
    cli
    lgdt [gdt_desc]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp 0x08:pm_start

disk_fail:
    mov si, msg_disk
    call print
.hang:
    hlt
    jmp .hang

print:                                  ; SI = NUL-terminated string
    pusha
.next:
    lodsb
    test al, al
    jz .done
    mov ah, 0x0E
    mov bx, 0x0007
    int 0x10
    jmp .next
.done:
    popa
    ret

[bits 32]
pm_start:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x90000
    jmp dword 0x10000

[bits 16]
align 8
gdt:
    dq 0
    dq 0x00CF9A000000FFFF               ; ring0 code, base 0, limit 4G
    dq 0x00CF92000000FFFF               ; ring0 data, base 0, limit 4G
gdt_desc:
    dw gdt_desc - gdt - 1
    dd gdt

align 4
dap:
    db 0x10, 0
    dw 64                               ; sectors per read
dap_off: dw 0
dap_seg: dw KERNEL_SEG
dap_lba: dq 1

boot_drive: db 0
msg_boot:   db "ValiOS: loading kernel...", 13, 10, 0
msg_disk:   db "ValiOS: DISK READ ERROR", 13, 10, 0

times 510-($-$$) db 0
dw 0xAA55
