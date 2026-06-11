# ValiOS

A complete 32-bit x86 operating system written from scratch — no GRUB, no libc,
no external dependencies. It boots from its own 512-byte bootloader straight
into a protected-mode kernel with an interactive shell.

![ValiOS booting](docs/screenshot.png)

## What's inside

| Component | Description |
|---|---|
| `boot/boot.asm` | Custom MBR bootloader: collects the BIOS E820 memory map, enables the A20 line, loads the kernel from disk via INT 13h extensions, sets up a GDT and jumps to 32-bit protected mode |
| `kernel/entry.asm` | Kernel entry stub: zeroes BSS, sets up the stack, calls `kmain` |
| `kernel/gdt.c` | Flat ring-0 segmentation |
| `kernel/idt.c` | Full IDT: 32 CPU exception handlers with a register-dump panic screen, remapped 8259 PICs, IRQ dispatch |
| `kernel/timer.c` | PIT at 100 Hz, uptime, sleep, PC-speaker beep |
| `kernel/keyboard.c` | Interrupt-driven PS/2 keyboard driver (US layout, shift/caps, arrow keys) |
| `kernel/vga.c` | 80x25 VGA text console: 16 colors, scrolling, hardware cursor |
| `kernel/serial.c` | COM1 UART at 115200 — the whole console is mirrored to serial, and the shell accepts serial input too |
| `kernel/pmm.c` | Physical memory manager: bitmap allocator over the BIOS E820 map |
| `kernel/paging.c` | Paging enabled with 4 MiB PSE pages (identity map, first 128 MiB) |
| `kernel/heap.c` | Kernel heap: first-fit free-list `kmalloc`/`kfree`/`krealloc` with block splitting and coalescing |
| `kernel/fs.c` | Hierarchical in-RAM filesystem (directories, files, paths with `.`/`..`) |
| `kernel/pci.c` | PCI bus scanner |
| `kernel/rtc.c` | CMOS real-time clock (BCD + 12h handling) |
| `kernel/shell.c` | Interactive shell: ~30 commands, line editing, command history (arrow keys) |

## Building

Requirements: `nasm`, `gcc` (with 32-bit codegen), `binutils`, `make`.
Optional: `qemu-system-i386` to run it, `qemu-img` to convert images.

```sh
make            # build/valios.img  (raw disk image, boots anywhere)
make run        # boot it in a QEMU window
make run-serial # headless QEMU, shell on your terminal via serial
```

## Running in a virtual machine

**QEMU**

```sh
qemu-system-i386 -m 128 -drive format=raw,file=build/valios.img
```

**VirtualBox**

```sh
make vdi        # build/valios.vdi
```

Create a new VM (type *Other/Unknown*), attach `build/valios.vdi` as an IDE
hard disk, and boot.

**VMware**

```sh
make vmdk       # build/valios.vmdk
```

Attach `build/valios.vmdk` as an IDE disk on a new VM.

**Hyper-V**

```sh
make vhd        # build/valios.vhd  (Generation 1 VM, IDE disk)
```

## Try it

```
vali@valios:/$ help
vali@valios:/$ mkdir /home/vali/docs
vali@valios:/$ write /home/vali/docs/note.txt hello world
vali@valios:/$ tree /
vali@valios:/$ lspci
vali@valios:/$ cpu
vali@valios:/$ mem
vali@valios:/$ color yellow blue
vali@valios:/$ shutdown
```

The RAM filesystem resets on every boot — it lives entirely in memory.

## How it boots

1. The BIOS loads sector 0 (`boot.bin`) to `0x7C00`.
2. The bootloader queries the E820 memory map (stashed at `0x8000` for the
   kernel), enables A20, and reads 512 sectors of kernel to `0x10000` using
   LBA disk reads.
3. It loads a flat GDT, sets `CR0.PE`, and far-jumps into 32-bit code, which
   jumps to the kernel entry at `0x10000`.
4. `kmain` brings up the GDT/IDT, PIC, PIT, keyboard, physical memory
   manager, paging, heap, and RAM filesystem, then enables interrupts and
   starts the shell.

## Layout

```
boot/        stage-1 bootloader (NASM)
kernel/      kernel sources (C + NASM stubs)
linker.ld    links the kernel as a flat binary at 0x10000
Makefile     builds build/valios.img (513 sectors: MBR + kernel)
```
