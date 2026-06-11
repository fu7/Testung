#include "fs.h"
#include "heap.h"
#include "string.h"

static fs_node_t root;
static fs_node_t *cwd;
u32 fs_generation;

void fs_init(void)
{
    memset(&root, 0, sizeof(root));
    strcpy(root.name, "/");
    root.type = FS_DIR;
    root.parent = &root;
    cwd = &root;
}

fs_node_t *fs_root(void) { return &root; }
fs_node_t *fs_cwd(void)  { return cwd; }
void fs_set_cwd(fs_node_t *dir) { cwd = dir; }

static fs_node_t *find_child(fs_node_t *dir, const char *name)
{
    for (fs_node_t *c = dir->child; c; c = c->next)
        if (strcmp(c->name, name) == 0)
            return c;
    return NULL;
}

/* Walk PATH from cwd (or root if absolute). If parent_out is non-NULL,
   resolve up to the last component and return it via name_out/parent_out. */
static fs_node_t *walk(const char *path, fs_node_t **parent_out, char *name_out)
{
    fs_node_t *cur = (path[0] == '/') ? &root : cwd;
    char comp[FS_NAME_MAX];
    const char *p = path;

    if (parent_out) {
        *parent_out = NULL;
        name_out[0] = 0;
    }

    while (*p) {
        while (*p == '/') p++;
        if (!*p)
            break;

        u32 n = 0;
        while (*p && *p != '/' && n < FS_NAME_MAX - 1)
            comp[n++] = *p++;
        comp[n] = 0;
        while (*p && *p != '/') p++;          /* skip over-long tails */

        bool last = true;
        for (const char *q = p; *q; q++)
            if (*q != '/') { last = false; break; }

        if (strcmp(comp, ".") == 0)
            continue;
        if (strcmp(comp, "..") == 0) {
            cur = cur->parent;
            continue;
        }

        fs_node_t *next = find_child(cur, comp);
        if (last) {
            if (parent_out) {
                *parent_out = cur;
                strcpy(name_out, comp);
            }
            return next;                      /* may be NULL: not yet created */
        }
        if (!next || next->type != FS_DIR)
            return NULL;
        cur = next;
    }
    if (parent_out && !*parent_out) {
        /* path was "/", "." or similar: it resolves to cur itself */
        *parent_out = cur->parent;
        strcpy(name_out, cur->name);
    }
    return cur;
}

fs_node_t *fs_resolve(const char *path)
{
    return walk(path, NULL, NULL);
}

fs_node_t *fs_add_child(fs_node_t *parent, const char *name, fs_type_t type)
{
    if (!parent || parent->type != FS_DIR || !name[0])
        return NULL;

    fs_node_t *n = kmalloc(sizeof(fs_node_t));
    if (!n)
        return NULL;
    memset(n, 0, sizeof(*n));
    strncpy(n->name, name, FS_NAME_MAX - 1);
    n->type = type;
    n->parent = parent;
    n->next = parent->child;
    parent->child = n;
    fs_generation++;
    return n;
}

fs_node_t *fs_create(const char *path, fs_type_t type)
{
    fs_node_t *parent;
    char name[FS_NAME_MAX];
    fs_node_t *existing = walk(path, &parent, name);

    if (existing || !parent || !name[0])
        return NULL;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
        return NULL;

    return fs_add_child(parent, name, type);
}

static void free_tree(fs_node_t *n)
{
    fs_node_t *c = n->child;
    while (c) {
        fs_node_t *next = c->next;
        free_tree(c);
        c = next;
    }
    kfree(n->data);
    kfree(n);
}

int fs_remove(const char *path)
{
    fs_node_t *n = fs_resolve(path);
    if (!n || n == &root)
        return -1;

    /* refuse to remove the cwd or an ancestor of it */
    for (fs_node_t *d = cwd; ; d = d->parent) {
        if (d == n)
            return -2;
        if (d == &root)
            break;
    }

    fs_node_t *parent = n->parent;
    if (parent->child == n) {
        parent->child = n->next;
    } else {
        for (fs_node_t *c = parent->child; c; c = c->next)
            if (c->next == n) { c->next = n->next; break; }
    }
    free_tree(n);
    fs_generation++;
    return 0;
}

int fs_write(fs_node_t *f, const char *data, u32 len, bool append)
{
    if (f->type != FS_FILE)
        return -1;
    u32 base = append ? f->size : 0;
    u32 need = base + len;
    if (need > f->cap) {
        u32 cap = f->cap ? f->cap : 64;
        while (cap < need)
            cap *= 2;
        char *p = krealloc(f->data, cap);
        if (!p)
            return -2;
        f->data = p;
        f->cap = cap;
    }
    memcpy(f->data + base, data, len);
    f->size = need;
    fs_generation++;
    return 0;
}

void fs_full_path(fs_node_t *n, char *out, u32 cap)
{
    if (n == &root) {
        strncpy(out, "/", cap);
        return;
    }
    char tmp[256];
    tmp[0] = 0;
    while (n != &root) {
        char piece[FS_NAME_MAX + 1];
        piece[0] = '/';
        strcpy(piece + 1, n->name);
        if (strlen(piece) + strlen(tmp) + 1 > sizeof(tmp))
            break;
        memmove(tmp + strlen(piece), tmp, strlen(tmp) + 1);
        memcpy(tmp, piece, strlen(piece));
        n = n->parent;
    }
    strncpy(out, tmp, cap);
    out[cap - 1] = 0;
}
