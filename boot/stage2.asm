; Glass 67 stage-2 bootloader (sectors 1-8, loaded at 0x7E00)
; - collects the BIOS E820 memory map at 0x8000
; - enables the A20 line
; - shows a display-mode menu and sets a VESA linear framebuffer
; - stores boot info for the kernel at 0x8E00
; - loads the kernel (sectors 9+, 256 KiB) to 0x10000
; - enters 32-bit protected mode

[org 0x7E00]
[bits 16]

KERNEL_LBA      equ 9
KERNEL_SECTORS  equ 512
KERNEL_SEG      equ 0x1000

E820_COUNT      equ 0x9000          ; above stage2 (0x7E00-0x8DFF)
E820_BUF        equ 0x9004

BOOTINFO        equ 0x9800          ; magic u32, gui u8, pad[3], fb u32,
                                    ; pitch u32, w u16, h u16, bpp u8
BOOTINFO_MAGIC  equ 0x21373647      ; "G67!"

VBE_INFO        equ 0x6000          ; VbeInfoBlock (512 bytes)
MODE_INFO       equ 0x6200          ; ModeInfoBlock (256 bytes)

MENU_TIMEOUT    equ 55              ; BIOS ticks (~18.2/s) => ~3 s

start:
    mov [boot_drive], dl

    ; ---- E820 memory map ----
    xor ebx, ebx
    mov di, E820_BUF
    xor bp, bp
.e820_loop:
    mov eax, 0xE820
    mov edx, 0x534D4150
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

    ; ---- enable A20 ----
    in al, 0x92
    or al, 2
    out 0x92, al

    ; ---- display mode menu ----
    mov si, msg_menu
    call print

    mov ah, 0
    int 0x1A                        ; CX:DX = tick count
    mov [tick_lo], dx
.menu_poll:
    mov ah, 1
    int 0x16
    jnz .menu_key
    mov ah, 0
    int 0x1A
    sub dx, [tick_lo]
    cmp dx, MENU_TIMEOUT
    jb .menu_poll
    mov al, '2'                     ; default: 1024x768
    jmp .menu_pick
.menu_key:
    mov ah, 0
    int 0x16
.menu_pick:
    cmp al, '1'
    je .res_800
    cmp al, '3'
    je .res_1280
    cmp al, '4'
    je .res_1920
    cmp al, '5'
    je .text_mode
    ; default / '2'
    mov word [want_w], 1024
    mov word [want_h], 768
    jmp .have_res
.res_800:
    mov word [want_w], 800
    mov word [want_h], 600
    jmp .have_res
.res_1280:
    mov word [want_w], 1280
    mov word [want_h], 720
    jmp .have_res
.res_1920:
    mov word [want_w], 1920
    mov word [want_h], 1080
.have_res:

    ; ---- find + set the VBE mode (32 bpp linear framebuffer) ----
    call vbe_set_mode
    jnc load_kernel                 ; success: bootinfo filled, GUI on

    ; requested mode unavailable: try the safe fallbacks
    mov word [want_w], 1024
    mov word [want_h], 768
    call vbe_set_mode
    jnc load_kernel
    mov word [want_w], 800
    mov word [want_h], 600
    call vbe_set_mode
    jnc load_kernel

.text_mode:
    mov byte [gui_flag], 0

load_kernel:
    ; ---- store boot info ----
    mov dword [BOOTINFO], BOOTINFO_MAGIC
    mov al, [gui_flag]
    mov [BOOTINFO+4], al
    mov eax, [fb_addr]
    mov [BOOTINFO+8], eax
    mov eax, [fb_pitch]
    mov [BOOTINFO+12], eax
    mov ax, [want_w]
    mov [BOOTINFO+16], ax
    mov ax, [want_h]
    mov [BOOTINFO+18], ax
    mov byte [BOOTINFO+20], 32

    ; ---- read kernel: 8 chunks of 64 sectors ----
    mov cx, KERNEL_SECTORS / 64
.read_loop:
    push cx
    mov si, dap
    mov ah, 0x42
    mov dl, [boot_drive]
    int 0x13
    jc disk_fail
    add word [dap_seg], (64*512)/16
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
    mov [disk_err], ah
    mov si, msg_disk
    call print
    mov al, [disk_err]                  ; print BIOS error code as hex
    shr al, 4
    call print_nib
    mov al, [disk_err]
    call print_nib
.hang:
    hlt
    jmp .hang

print_nib:
    and al, 0x0F
    add al, '0'
    cmp al, '9'
    jbe .out
    add al, 7
.out:
    mov ah, 0x0E
    mov bx, 0x0007
    int 0x10
    ret

; ---------------------------------------------------------------
; vbe_set_mode: find a [want_w] x [want_h] x 32bpp LFB mode and set it.
; On success: CF clear, fb_addr/fb_pitch filled, gui_flag = 1.
; ---------------------------------------------------------------
vbe_set_mode:
    pusha
    push es
    push fs

    mov di, VBE_INFO
    mov dword [di], 'VBE2'
    mov ax, 0x4F00
    int 0x10
    cmp ax, 0x004F
    jne .fail

    mov si, [VBE_INFO+14]           ; mode list far pointer
    mov ax, [VBE_INFO+16]
    mov fs, ax

.next_mode:
    mov cx, [fs:si]
    add si, 2
    cmp cx, 0xFFFF
    je .fail

    push cx
    xor ax, ax
    mov es, ax
    mov di, MODE_INFO
    mov ax, 0x4F01
    int 0x10
    pop cx
    cmp ax, 0x004F
    jne .next_mode

    mov ax, [MODE_INFO+0x00]        ; mode attributes
    and ax, 0x0099                  ; supported, color, graphics, LFB
    cmp ax, 0x0099
    jne .next_mode
    cmp byte [MODE_INFO+0x19], 32   ; bits per pixel
    jne .next_mode
    cmp byte [MODE_INFO+0x1B], 6    ; direct color
    jne .next_mode
    mov ax, [MODE_INFO+0x12]        ; X resolution
    cmp ax, [want_w]
    jne .next_mode
    mov ax, [MODE_INFO+0x14]        ; Y resolution
    cmp ax, [want_h]
    jne .next_mode

    ; found: set it with the LFB bit
    mov bx, cx
    or bx, 0x4000
    mov ax, 0x4F02
    int 0x10
    cmp ax, 0x004F
    jne .next_mode

    mov eax, [MODE_INFO+0x28]       ; PhysBasePtr
    mov [fb_addr], eax
    movzx eax, word [MODE_INFO+0x10]
    mov [fb_pitch], eax
    mov byte [gui_flag], 1

    pop fs
    pop es
    popa
    clc
    ret
.fail:
    pop fs
    pop es
    popa
    stc
    ret

print:                              ; SI = NUL-terminated string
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
    dq 0x00CF9A000000FFFF
    dq 0x00CF92000000FFFF
gdt_desc:
    dw gdt_desc - gdt - 1
    dd gdt

align 4
dap:
    db 0x10, 0
    dw 64
dap_off: dw 0
dap_seg: dw KERNEL_SEG
dap_lba: dq KERNEL_LBA

boot_drive: db 0
gui_flag:   db 1
tick_lo:    dw 0
want_w:     dw 1024
want_h:     dw 768
fb_addr:    dd 0
fb_pitch:   dd 0

msg_menu:
    db "Glass 67", 13, 10
    db "Select display mode:", 13, 10
    db "  1) 800x600  2) 1024x768  3) 1280x720  4) 1920x1080  5) text console", 13, 10
    db "Booting 1024x768 in 3s...", 13, 10, 0
disk_err: db 0
msg_disk:
    db "Glass 67: kernel disk read error", 13, 10, 0

times 4096-($-$$) db 0
