#ifndef OSMIUM_VFS_H
#define OSMIUM_VFS_H

#include "types.h"

#define VFS_MAX_CHILDREN 32
#define VFS_NAME_MAX     32

typedef struct vnode {
    char  name[VFS_NAME_MAX];
    bool  is_dir;
    char *content;                  /* mutable, NUL-terminated; NULL for dirs */
    int   size;                     /* content length in bytes (files)        */
    struct vnode *parent;
    struct vnode *children[VFS_MAX_CHILDREN];
    int   child_count;
} vnode_t;

void     vfs_init(void);
vnode_t *vfs_root(void);
int      vfs_file_size(const vnode_t *n);

/* mutation */
vnode_t *vfs_mkdir(vnode_t *parent, const char *name);
vnode_t *vfs_create(vnode_t *parent, const char *name);   /* empty file */
vnode_t *vfs_find(vnode_t *parent, const char *name);
void     vfs_set_content(vnode_t *file, const char *text);
void     vfs_remove(vnode_t *node);                       /* unlink + free */
bool     vfs_move(vnode_t *node, vnode_t *newdir);        /* re-parent into newdir */
bool     vfs_rename(vnode_t *node, const char *name);     /* rename (in-place) */

#endif /* OSMIUM_VFS_H */
