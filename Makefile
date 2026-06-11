ASM     := nasm
CC      := gcc
LD      := ld
OBJCOPY := objcopy

CFLAGS := -m32 -ffreestanding -fno-pic -fno-pie -fno-stack-protector \
          -fno-builtin -nostdlib -mgeneral-regs-only -O2 -Wall -Wextra \
          -Ikernel
LDFLAGS := -m elf_i386 -T linker.ld -nostdlib

KERNEL_C   := $(wildcard kernel/*.c)
KERNEL_H   := $(wildcard kernel/*.h)
USER_PROGS := hello count
USER_BLOBS := $(patsubst %,build/%_blob.o,$(USER_PROGS))
KERNEL_OBJ := build/entry.o build/interrupts.o \
              $(patsubst kernel/%.c,build/%.o,$(KERNEL_C)) $(USER_BLOBS)

USER_CFLAGS := -m32 -ffreestanding -fno-pic -fno-pie -fno-stack-protector \
               -fno-builtin -nostdlib -mgeneral-regs-only -O2 -Wall

# disk layout: 1 boot sector + 8 stage-2 sectors + 512 kernel sectors,
# then a 16 MiB persistent data region at sector 2048
KERNEL_MAX := 262144
IMG_SIZE   := 17825792
IMG        := build/glass67.img

all: $(IMG)

build:
	mkdir -p build

build/stage1.bin: boot/stage1.asm | build
	$(ASM) -f bin $< -o $@

build/stage2.bin: boot/stage2.asm | build
	$(ASM) -f bin $< -o $@

build/entry.o: kernel/entry.asm | build
	$(ASM) -f elf32 $< -o $@

build/interrupts.o: kernel/interrupts.asm | build
	$(ASM) -f elf32 $< -o $@

build/%.o: kernel/%.c $(KERNEL_H) | build
	$(CC) $(CFLAGS) -c $< -o $@

# ---- user programs (ring 3 ELF binaries embedded into the kernel) ----
build/crt0.o: userland/crt0.asm | build
	$(ASM) -f elf32 $< -o $@

build/user_%.o: userland/%.c userland/syscall.h | build
	$(CC) $(USER_CFLAGS) -c $< -o $@

build/%.elf: build/crt0.o build/user_%.o userland/user.ld
	$(LD) -m elf_i386 -T userland/user.ld -o $@ build/crt0.o build/user_$*.o

build/%_blob.o: build/%.elf
	cd build && $(OBJCOPY) -I binary -O elf32-i386 -B i386 $*.elf $*_blob.o

build/kernel.elf: linker.ld $(KERNEL_OBJ)
	$(LD) $(LDFLAGS) -o $@ $(KERNEL_OBJ)

build/kernel.bin: build/kernel.elf
	$(OBJCOPY) -O binary $< $@
	@size=$$(stat -c%s $@); \
	if [ $$size -gt $(KERNEL_MAX) ]; then \
		echo "ERROR: kernel ($$size bytes) exceeds $(KERNEL_MAX); raise KERNEL_SECTORS in boot/stage2.asm"; \
		exit 1; \
	fi

$(IMG): build/stage1.bin build/stage2.bin build/kernel.bin
	cat build/stage1.bin build/stage2.bin build/kernel.bin > $@
	truncate -s $(IMG_SIZE) $@
	@echo "Built $@ ($$(stat -c%s $@) bytes)"

# Run in QEMU with a graphical window
QEMU_DEVS := -netdev user,id=n0 -device e1000,netdev=n0 \
             -audiodev none,id=snd0 -device AC97,audiodev=snd0

run: $(IMG)
	qemu-system-i386 -m 128 -drive format=raw,file=$(IMG) $(QEMU_DEVS)

# Headless text mode: press 4 at the boot menu; shell on stdio via COM1
run-serial: $(IMG)
	qemu-system-i386 -m 128 -drive format=raw,file=$(IMG) $(QEMU_DEVS) -display none -serial stdio

# Disk images for other hypervisors
vmdk: $(IMG)
	qemu-img convert -f raw -O vmdk $(IMG) build/glass67.vmdk
	@echo "Built build/glass67.vmdk (VMware / VirtualBox)"

vdi: $(IMG)
	qemu-img convert -f raw -O vdi $(IMG) build/glass67.vdi
	@echo "Built build/glass67.vdi (VirtualBox)"

vhd: $(IMG)
	qemu-img convert -f raw -O vpc $(IMG) build/glass67.vhd
	@echo "Built build/glass67.vhd (Hyper-V)"

font: tools/mkfont.py
	python3 tools/mkfont.py /usr/share/consolefonts/Lat15-Terminus16.psf.gz kernel/font.h

clean:
	rm -rf build

.PHONY: all run run-serial vmdk vdi vhd font clean
