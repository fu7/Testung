# Glass 67

A complete 32-bit x86 operating system with a Windows 11-style desktop,
written entirely from scratch — no GRUB, no libc, no external dependencies.
It boots from its own bootloader into a VESA framebuffer and runs a
compositing GUI with windows, a taskbar, a start menu and six apps.

![Glass 67 desktop](docs/desktop-dark.png)

## The desktop

- **Compositing window manager** — rounded windows with soft shadows, accent
  borders, dragging, focus, minimize/close, hover states, z-ordering
- **Taskbar** (left-aligned) — start button, pinned apps with running
  indicators, theme toggle, live clock
- **Start menu** — pinned app grid, user area, reboot/shutdown buttons
- **Dark & light themes** with six accent colors, switchable at runtime
  (Settings app or the sun/moon button in the taskbar)
- **Boot-time resolution menu** — 800x600 / 1024x768 / 1280x720 / text mode

| | |
|---|---|
| ![Start menu](docs/start-menu.png) | ![Light theme](docs/settings-light.png) |

### Apps

| App | What it does |
|---|---|
| **Terminal** | The full Glass 67 shell (~30 commands) in a window |
| **Files** | Browse the RAM filesystem, create/delete, double-click to open |
| **Notepad** | Edit and save files, cursor keys, click-to-position, Open/Save |
| **Paint** | Freehand drawing, 10 colors, 3 brush sizes |
| **System Monitor** | Live RAM/heap bars and a heap-usage sparkline |
| **Settings** | Theme, accent color, display info, about |

![Paint](docs/paint.png)

## Under the hood

| Component | Description |
|---|---|
| `boot/stage1.asm` | 512-byte MBR: loads stage 2 |
| `boot/stage2.asm` | E820 memory map, A20, resolution menu, VBE mode-set (32-bpp linear framebuffer), kernel loading, protected-mode switch |
| `kernel/gfx.c` | Double-buffered renderer: alpha blending, rounded rects, blits, 8x16 Terminus font |
| `kernel/wm.c` | Window manager (chrome, hit-testing, z-order) |
| `kernel/gui.c` | Desktop shell: wallpaper with bloom, taskbar, start menu, cursor, event loop |
| `kernel/mouse.c` | Interrupt-driven PS/2 mouse driver |
| `kernel/keyboard.c` | Interrupt-driven PS/2 keyboard (US layout, arrows) |
| `kernel/idt.c` | Exceptions with panic screen, remapped PICs, IRQ dispatch |
| `kernel/pmm.c` / `paging.c` / `heap.c` | E820 bitmap allocator, PSE paging (+framebuffer mapping), first-fit heap |
| `kernel/fs.c` | Hierarchical in-RAM filesystem |
| `kernel/shell.c` | The text shell, also embedded in the Terminal app |
| `kernel/serial.c` | COM1 console mirror (and full text-mode shell over serial) |

If the chosen VBE mode is unavailable, stage 2 falls back through
1024x768 → 800x600 → text mode; the kernel then runs the classic VGA text
shell, so the OS works even without VESA support.

## Building

Requirements: `nasm`, `gcc` (32-bit codegen), `binutils`, `make`.
Optional: `qemu-system-i386`, `qemu-img`, `python3` (font regeneration).

```sh
make            # build/glass67.img (raw disk image)
make run        # boot it in a QEMU window
make run-serial # headless; press 4 at the menu for the serial text shell
```

## Running in a virtual machine

**QEMU**

```sh
qemu-system-i386 -m 128 -drive format=raw,file=build/glass67.img
```

**VirtualBox** — `make vdi`, attach `build/glass67.vdi` as an IDE disk on an
*Other/Unknown* VM.

**VMware** — `make vmdk`, attach as an IDE disk.

**Hyper-V** — `make vhd`, Generation 1 VM, IDE disk.

At the boot menu, press 1-3 to pick a resolution (default 1024x768 after 3 s)
or 4 for the text console.

## How it boots

1. BIOS loads stage 1 (sector 0) at `0x7C00`; stage 1 loads stage 2
   (sectors 1-8) at `0x7E00`.
2. Stage 2 collects the E820 memory map (stored at `0x9000`), enables A20,
   shows the resolution menu, walks the VBE mode list to find a matching
   32-bpp linear-framebuffer mode and sets it, then writes boot info to
   `0x9800`.
3. Stage 2 loads the kernel (sectors 9+, up to 256 KiB) at `0x10000`,
   installs a flat GDT and far-jumps into protected mode.
4. `kmain` brings up GDT/IDT, PIC, PIT, keyboard, mouse, the physical
   memory manager, paging (identity map + framebuffer), the heap and the
   RAM filesystem, then starts the GUI (or the text shell in text mode).

## Layout

```
boot/        two-stage bootloader (NASM)
kernel/      kernel + GUI + apps (C, NASM stubs)
tools/       mkfont.py: PSF console font -> kernel/font.h
linker.ld    links the kernel as a flat binary at 0x10000
Makefile     builds build/glass67.img (521 sectors)
```
