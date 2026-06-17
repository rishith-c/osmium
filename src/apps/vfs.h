#ifndef OSMIUM_VFS_H
#define OSMIUM_VFS_H

#include "types.h"

#define VFS_MAX_CHILDREN 12
#define VFS_NAME_MAX     32

typedef struct vnode {
    char  name[VFS_NAME_MAX];
    bool  is_dir;
    const char *content;            /* file text, NULL for dirs */
    struct vnode *parent;
    struct vnode *children[VFS_MAX_CHILDREN];
    int   child_count;
} vnode_t;

void     vfs_init(void);
vnode_t *vfs_root(void);
int      vfs_file_size(const vnode_t *n);   /* bytes (content length) */

#endif /* OSMIUM_VFS_H */
