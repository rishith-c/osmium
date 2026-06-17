#ifndef OSMIUM_NOTES_H
#define OSMIUM_NOTES_H

#include "window.h"

struct vnode;
window_t *notes_window_create(int x, int y);
window_t *notes_open_file(int x, int y, struct vnode *file);

#endif /* OSMIUM_NOTES_H */
