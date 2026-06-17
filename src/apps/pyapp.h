#ifndef OSMIUM_PYAPP_H
#define OSMIUM_PYAPP_H

#include "window.h"

struct vnode;
window_t *pyapp_window_create(int x, int y);
window_t *pyapp_open_file(int x, int y, struct vnode *file);

#endif /* OSMIUM_PYAPP_H */
