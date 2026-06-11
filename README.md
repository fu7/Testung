# Glass 67

A complete 32-bit x86 operating system with a Windows 11-style desktop,
written entirely from scratch — no GRUB, no libc, no external dependencies.
Custom bootloader, preemptive-multitasking kernel, ring-3 user programs,
persistent storage, networking, sound, and a compositing GUI with 10 apps.

![Glass 67 desktop](docs/desktop-dark.png)

## Highlights

- **Desktop**: compositing window manager (rounded windows, shadows, drag,
  focus, minimize, **resize**, **snap layouts**), left-aligned taskbar with
  running indicators, start menu, **desktop icons**, right-click context
  menu, open/minimize **animations**, **toast notifications** + notification
  center (click the clock), dark/light **themes**, 6 accent colors,
  4 wallpaper styles + your own Paint drawing as wallpaper
- **Apps**: Terminal, Files (drag-and-drop to Notepad/Viewer, scroll wheel),
  Notepad (line numbers, Ctrl+S/F/C/V, find, comment highlighting), Paint
  (save to `.gim`, set as wallpaper), Image Viewer, Calculator, **Snake**,
  System Monitor, Task Manager, Settings
- **Kernel**: preemptive round-robin scheduler (100 Hz), kernel threads,
  **ring-3 user processes** loaded from **ELF** binaries with an
  `int 0x80` syscall ABI (`exec /bin/hello`), TSS, faulting user tasks are
  killed without taking the kernel down
- **Storage**: ATA PIO driver; `/disk` persists across reboots (16 MiB
  region of the boot image, synced automatically and on shutdown)
- **Networking**: e1000 driver + ARP/IPv4/ICMP/UDP/**DHCP** —
  `dhcp`, `ifconfig`, `ping 10.0.2.2`; UDP port 7777 shows toasts
- **Sound**: AC'97 PCM driver (`sound` command), plus the PC speaker
- **Input**: PS/2 keyboard (Ctrl combos) + IntelliMouse (scroll wheel)
- **Console**: everything mirrors to COM1; full text-mode shell fallback

| | |
|---|---|
| ![Start menu](docs/start-menu.png) | ![Light theme](docs/settings-light.png) |

## Building

Requirements: `nasm`, `gcc` (32-bit codegen), `binutils`, `make`,
optionally `qemu-system-i386`, `qemu-img`, `python3`.

```sh
make            # build/glass67.img (raw disk image, 17 MiB)
make run        # QEMU window with NIC + sound attached
make run-serial # headless; press 5 at the boot menu for the serial shell
make vdi        # VirtualBox image   (also: vmdk, vhd)
```

## Running in a VM

- **QEMU**: `make run`
- **VirtualBox**: `make vdi`, attach as IDE disk on an *Other/Unknown* VM;
  add an e1000 NIC and AC'97 audio for networking/sound
- **VMware**: `make vmdk` (IDE disk); **Hyper-V**: `make vhd` (Gen 1)

Boot menu: `1`-`4` pick a resolution (800x600 … 1920x1080, default
1024x768), `5` is the VGA text console.

## Try it

```
exec /bin/hello      # run a ring-3 ELF program
exec /bin/count      # sleeps in user space; the GUI keeps running
ps / spawn / kill    # scheduler tools
write /disk/a.txt hi # /disk survives reboots (sync runs automatically)
dhcp && ping 10.0.2.2
sound                # AC'97 melody
notify hello         # toast notification
```

In the GUI: drag windows to screen edges to snap, drag the bottom-right
corner to resize, right-click the desktop, double-click desktop icons,
drag a file from Files onto Notepad, click the clock for notifications.

## Architecture

```
boot/stage1.asm     MBR: loads stage 2
boot/stage2.asm     E820, A20, VESA mode menu + set, kernel load, PM switch
kernel/
  entry.asm, interrupts.asm    entry stub, ISR/IRQ stubs (switchable ESP)
  gdt.c idt.c task.c syscall.c ring-0/3 segments + TSS, IDT, scheduler,
                               int 0x80 ABI (exit/write/getpid/sleep/ticks)
  paging.c pmm.c heap.c        PSE paging + user page table, E820 bitmap
                               allocator, irq-safe first-fit heap
  elf.c exec.c                 ELF32 loader, ring-3 process launch/wait
  gfx.c wm.c gui.c theme.c     compositor, window manager, desktop shell
  app_*.c                      the ten applications
  fs.c disk.c ata.c            ramfs, persistent /disk serializer, ATA PIO
  e1000.c net.c                NIC driver, ARP/IPv4/ICMP/UDP/DHCP
  ac97.c timer.c rtc.c ...     sound, PIT, RTC, serial, PS/2 drivers
userland/                      crt0, syscall wrappers, hello.c, count.c
tools/mkfont.py                PSF console font -> kernel/font.h
```

Disk layout: sector 0 stage 1, sectors 1-8 stage 2, sectors 9-520 kernel
(flat binary at 0x10000), sector 2048+ the persistent `/disk` region.
