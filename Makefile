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
KERNEL_OBJ := build/entry.o build/interrupts.o \
              $(patsubst kernel/%.c,build/%.o,$(KERNEL_C))

# 1 boot sector + 512 kernel sectors = 513 * 512 bytes
KERNEL_MAX := 262144
IMG_SIZE   := 262656
IMG        := build/valios.img

all: $(IMG)

build:
	mkdir -p build

build/boot.bin: boot/boot.asm | build
	$(ASM) -f bin $< -o $@

build/entry.o: kernel/entry.asm | build
	$(ASM) -f elf32 $< -o $@

build/interrupts.o: kernel/interrupts.asm | build
	$(ASM) -f elf32 $< -o $@

build/%.o: kernel/%.c $(KERNEL_H) | build
	$(CC) $(CFLAGS) -c $< -o $@

build/kernel.elf: linker.ld $(KERNEL_OBJ)
	$(LD) $(LDFLAGS) -o $@ $(KERNEL_OBJ)

build/kernel.bin: build/kernel.elf
	$(OBJCOPY) -O binary $< $@
	@size=$$(stat -c%s $@); \
	if [ $$size -gt $(KERNEL_MAX) ]; then \
		echo "ERROR: kernel ($$size bytes) exceeds $(KERNEL_MAX); raise KERNEL_SECTORS in boot/boot.asm"; \
		exit 1; \
	fi

$(IMG): build/boot.bin build/kernel.bin
	cat build/boot.bin build/kernel.bin > $@
	truncate -s $(IMG_SIZE) $@
	@echo "Built $@ ($$(stat -c%s $@) bytes)"

# Run in QEMU with a graphical window
run: $(IMG)
	qemu-system-i386 -m 128 -drive format=raw,file=$(IMG)

# Headless: VGA off, shell available on stdio via the COM1 serial console
run-serial: $(IMG)
	qemu-system-i386 -m 128 -drive format=raw,file=$(IMG) -display none -serial stdio

# Disk images for other hypervisors
vmdk: $(IMG)
	qemu-img convert -f raw -O vmdk $(IMG) build/valios.vmdk
	@echo "Built build/valios.vmdk (VMware / VirtualBox)"

vdi: $(IMG)
	qemu-img convert -f raw -O vdi $(IMG) build/valios.vdi
	@echo "Built build/valios.vdi (VirtualBox)"

vhd: $(IMG)
	qemu-img convert -f raw -O vpc $(IMG) build/valios.vhd
	@echo "Built build/valios.vhd (Hyper-V)"

clean:
	rm -rf build

.PHONY: all run run-serial vmdk vdi vhd clean
