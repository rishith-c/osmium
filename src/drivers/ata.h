#ifndef OSMIUM_ATA_H
#define OSMIUM_ATA_H

#include "types.h"

/* Primary ATA (IDE) master, LBA28 PIO. Sector size = 512 bytes. */
#define ATA_SECTOR 512

int ata_init(void);                                             /* 1 if a disk is present */
int ata_present(void);
int ata_read(uint32_t lba, uint8_t count, void *buf);           /* 0 on success */
int ata_write(uint32_t lba, uint8_t count, const void *buf);    /* 0 on success */

#endif /* OSMIUM_ATA_H */
