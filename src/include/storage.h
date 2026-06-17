#ifndef OSMIUM_STORAGE_H
#define OSMIUM_STORAGE_H

#include "types.h"

/* Persist the writable VFS so files survive a reboot.
 * save/load (persist.c) are platform-independent; they call the block layer
 * below, which is implemented per target (ATA disk on bare metal, a host file
 * on the hosted target). */
void storage_save_vfs(void);
void storage_load_vfs(void);

/* Block layer: store/retrieve one opaque blob. */
int storage_write_blob(const uint8_t *data, int len);  /* 0 ok, -1 fail */
int storage_read_blob(uint8_t *buf, int cap);           /* bytes read, or -1 */

#endif /* OSMIUM_STORAGE_H */
