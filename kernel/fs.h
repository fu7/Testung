#pragma once
#include "common.h"

#define FS_NAME_MAX 32

typedef enum { FS_FILE, FS_DIR } fs_type_t;

typedef struct fs_node {
    char name[FS_NAME_MAX];
    fs_type_t type;
    struct fs_node *parent;
    struct fs_node *child;     /* first child (directories) */
    struct fs_node *next;      /* next sibling */
    char *data;                /* file contents */
    u32 size;
    u32 cap;
} fs_node_t;

extern u32 fs_generation;     /* bumped on every mutation (for disk sync) */

void       fs_init(void);
fs_node_t *fs_root(void);
fs_node_t *fs_cwd(void);
void       fs_set_cwd(fs_node_t *dir);

fs_node_t *fs_resolve(const char *path);                 /* NULL if not found */
fs_node_t *fs_create(const char *path, fs_type_t type);  /* NULL on error */
fs_node_t *fs_add_child(fs_node_t *parent, const char *name, fs_type_t type);
int        fs_remove(const char *path);                  /* 0 ok */
int        fs_write(fs_node_t *f, const char *data, u32 len, bool append);
void       fs_full_path(fs_node_t *n, char *out, u32 cap);
