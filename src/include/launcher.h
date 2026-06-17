#ifndef OSMIUM_LAUNCHER_H
#define OSMIUM_LAUNCHER_H

struct vnode;

/* Open a VFS file in the appropriate app (.py -> Python, else Notes),
 * loaded with that file. Implemented by the desktop. */
void open_file(struct vnode *f);

#endif /* OSMIUM_LAUNCHER_H */
