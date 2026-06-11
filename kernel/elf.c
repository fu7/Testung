#include "elf.h"
#include "paging.h"
#include "string.h"

typedef struct {
    u8  ident[16];
    u16 type, machine;
    u32 version, entry, phoff, shoff, flags;
    u16 ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
} __attribute__((packed)) elf32_ehdr;

typedef struct {
    u32 type, offset, vaddr, paddr, filesz, memsz, flags, align;
} __attribute__((packed)) elf32_phdr;

#define PT_LOAD 1

u32 elf_load(const u8 *data, u32 size, u32 phys_base)
{
    if (size < sizeof(elf32_ehdr))
        return 0;
    const elf32_ehdr *eh = (const elf32_ehdr *)data;
    if (eh->ident[0] != 0x7F || eh->ident[1] != 'E' ||
        eh->ident[2] != 'L' || eh->ident[3] != 'F')
        return 0;
    if (eh->type != 2 || eh->machine != 3)        /* EXEC, i386 */
        return 0;
    if (eh->phoff + eh->phnum * sizeof(elf32_phdr) > size)
        return 0;

    const elf32_phdr *ph = (const elf32_phdr *)(data + eh->phoff);
    for (int i = 0; i < eh->phnum; i++) {
        if (ph[i].type != PT_LOAD)
            continue;
        u32 v = ph[i].vaddr;
        if (v < USER_VIRT || v + ph[i].memsz > USER_VIRT + USER_SIZE)
            return 0;
        if (ph[i].offset + ph[i].filesz > size)
            return 0;
        u8 *dst = (u8 *)(phys_base + (v - USER_VIRT));   /* identity mapped */
        memcpy(dst, data + ph[i].offset, ph[i].filesz);
        memset(dst + ph[i].filesz, 0, ph[i].memsz - ph[i].filesz);
    }
    if (eh->entry < USER_VIRT || eh->entry >= USER_VIRT + USER_SIZE)
        return 0;
    return eh->entry;
}
