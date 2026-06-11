#include "disk.h"
#include "ata.h"
#include "fs.h"
#include "heap.h"
#include "string.h"
#include "console.h"

#define DISK_LBA     2048
#define DISK_SECTORS 32768               /* 16 MiB */
#define DISK_BYTES   (DISK_SECTORS * 512)
#define BLOB_MAX     (DISK_BYTES - 512)  /* first sector is the superblock */

#define OP_END  0
#define OP_DIR  1                        /* push directory */
#define OP_FILE 2
#define OP_POP  3                        /* leave directory */

static const char magic[8] = "G67FSv01";

static bool ok;
static u32 synced_generation;

bool disk_present(void)  { return ok; }
u32  disk_capacity(void) { return DISK_BYTES; }

/* ---------- serialize ---------- */

static u32 ser_size(fs_node_t *dir)
{
    u32 n = 0;
    for (fs_node_t *c = dir->child; c; c = c->next) {
        n += 2 + strlen(c->name);
        if (c->type == FS_DIR)
            n += ser_size(c) + 1;        /* children + OP_POP */
        else
            n += 4 + c->size;
    }
    return n;
}

static u8 *ser_fill(fs_node_t *dir, u8 *p)
{
    for (fs_node_t *c = dir->child; c; c = c->next) {
        u8 nl = (u8)strlen(c->name);
        *p++ = c->type == FS_DIR ? OP_DIR : OP_FILE;
        *p++ = nl;
        memcpy(p, c->name, nl);
        p += nl;
        if (c->type == FS_DIR) {
            p = ser_fill(c, p);
            *p++ = OP_POP;
        } else {
            memcpy(p, &c->size, 4);
            p += 4;
            memcpy(p, c->data, c->size);
            p += c->size;
        }
    }
    return p;
}

/* ---------- deserialize ---------- */

static const u8 *deser(fs_node_t *dir, const u8 *p, const u8 *end)
{
    while (p < end) {
        u8 op = *p++;
        if (op == OP_END || op == OP_POP)
            return p - (op == OP_END ? 1 : 0);
        if (p >= end)
            break;
        u8 nl = *p++;
        if (p + nl > end || nl == 0 || nl >= FS_NAME_MAX)
            break;
        char name[FS_NAME_MAX];
        memcpy(name, p, nl);
        name[nl] = 0;
        p += nl;

        if (op == OP_DIR) {
            fs_node_t *d = fs_add_child(dir, name, FS_DIR);
            if (!d)
                break;
            p = deser(d, p, end);        /* consumes the matching OP_POP */
        } else if (op == OP_FILE) {
            if (p + 4 > end)
                break;
            u32 size;
            memcpy(&size, p, 4);
            p += 4;
            if (p + size > end)
                break;
            fs_node_t *f = fs_add_child(dir, name, FS_FILE);
            if (!f)
                break;
            fs_write(f, (const char *)p, size, false);
            p += size;
        } else {
            break;
        }
    }
    return p;
}

/* ---------- public ---------- */

void disk_init(void)
{
    if (!ata_init())
        return;
    if ((u64)ata_sectors() * 512 < (u64)(DISK_LBA + 64) * 512)
        return;                          /* disk too small, no data area */
    ok = true;

    fs_node_t *root = fs_resolve("/disk");
    if (!root)
        root = fs_create("/disk", FS_DIR);
    if (!root)
        return;

    u8 super[512];
    if (ata_read(DISK_LBA, 1, super) != 0)
        return;
    if (memcmp(super, magic, 8) != 0) {
        synced_generation = fs_generation;
        return;                          /* fresh disk: empty /disk */
    }
    u32 size;
    memcpy(&size, super + 8, 4);
    if (size == 0 || size > BLOB_MAX)
        return;

    u32 sectors = (size + 511) / 512;
    u8 *blob = kmalloc(sectors * 512);
    if (!blob)
        return;
    if (ata_read(DISK_LBA + 1, sectors, blob) == 0)
        deser(root, blob, blob + size);
    kfree(blob);
    synced_generation = fs_generation;
}

void disk_sync(void)
{
    if (!ok || fs_generation == synced_generation)
        return;
    fs_node_t *root = fs_resolve("/disk");
    if (!root || root->type != FS_DIR)
        return;

    u32 size = ser_size(root) + 1;       /* + OP_END */
    if (size > BLOB_MAX) {
        kprint("disk_sync: /disk too large to persist\n");
        return;
    }
    u32 sectors = (size + 511) / 512;
    u8 *blob = kmalloc(sectors * 512);
    if (!blob)
        return;
    memset(blob, 0, sectors * 512);
    u8 *end = ser_fill(root, blob);
    *end = OP_END;

    u8 super[512];
    memset(super, 0, sizeof(super));
    memcpy(super, magic, 8);
    memcpy(super + 8, &size, 4);

    if (ata_write(DISK_LBA + 1, sectors, blob) == 0)
        ata_write(DISK_LBA, 1, super);
    kfree(blob);
    synced_generation = fs_generation;
}
