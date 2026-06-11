#include "exec.h"
#include "fs.h"
#include "elf.h"
#include "paging.h"
#include "pmm.h"
#include "task.h"
#include "string.h"

int exec_file(const char *path)
{
    fs_node_t *f = fs_resolve(path);
    if (!f || f->type != FS_FILE)
        return -2;

    u32 phys = pmm_alloc_contig(USER_SIZE / FRAME_SIZE);
    if (!phys)
        return -3;
    memset((void *)phys, 0, USER_SIZE);
    paging_map_user(phys);

    u32 entry = elf_load((const u8 *)f->data, f->size, phys);
    if (!entry) {
        paging_unmap_user();
        pmm_free(phys, USER_SIZE / FRAME_SIZE);
        return -4;
    }

    const char *name = path;
    for (const char *p = path; *p; p++)
        if (*p == '/')
            name = p + 1;

    task_t *t = task_create_user(name, entry, USER_VIRT + USER_SIZE - 16);
    if (!t) {
        paging_unmap_user();
        pmm_free(phys, USER_SIZE / FRAME_SIZE);
        return -3;
    }
    int id = t->id;

    while (task_alive(id))
        task_yield();

    int code = task_exit_code(id);
    paging_unmap_user();
    pmm_free(phys, USER_SIZE / FRAME_SIZE);
    return code;
}
