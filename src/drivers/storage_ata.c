#include "storage.h"
#include "ata.h"
#include "mem.h"

/* Blob layout on disk from LBA 0: "OSMF" magic, u32 len, then `len` data bytes,
 * padded to a 512-byte sector boundary. */
int storage_write_blob(const uint8_t *data, int len) {
    if (!ata_present() || len < 0) return -1;
    int total = 8 + len;
    int sectors = (total + 511) / 512;
    uint8_t *buf = (uint8_t *)kmalloc((size_t)sectors * 512);
    if (!buf) return -1;
    kmemset(buf, 0, (size_t)sectors * 512);
    buf[0]='O'; buf[1]='S'; buf[2]='M'; buf[3]='F';
    buf[4]=len&0xFF; buf[5]=(len>>8)&0xFF; buf[6]=(len>>16)&0xFF; buf[7]=(len>>24)&0xFF;
    kmemcpy(buf + 8, data, len);

    uint32_t lba = 0; int rem = sectors; uint8_t *p = buf;
    while (rem > 0) {
        int c = rem > 255 ? 255 : rem;
        if (ata_write(lba, (uint8_t)c, p) != 0) { kfree(buf); return -1; }
        lba += c; p += (size_t)c * 512; rem -= c;
    }
    kfree(buf);
    return 0;
}

int storage_read_blob(uint8_t *out, int cap) {
    if (!ata_present()) return -1;
    uint8_t *sec0 = (uint8_t *)kmalloc(512);
    if (!sec0) return -1;
    if (ata_read(0, 1, sec0) != 0) { kfree(sec0); return -1; }
    if (!(sec0[0]=='O'&&sec0[1]=='S'&&sec0[2]=='M'&&sec0[3]=='F')) { kfree(sec0); return -1; }
    int len = sec0[4] | (sec0[5]<<8) | (sec0[6]<<16) | ((int)sec0[7]<<24);
    kfree(sec0);
    if (len <= 0 || len > cap) return -1;

    int total = 8 + len;
    int sectors = (total + 511) / 512;
    uint8_t *buf = (uint8_t *)kmalloc((size_t)sectors * 512);
    if (!buf) return -1;
    uint32_t lba = 0; int rem = sectors; uint8_t *p = buf;
    while (rem > 0) {
        int c = rem > 255 ? 255 : rem;
        if (ata_read(lba, (uint8_t)c, p) != 0) { kfree(buf); return -1; }
        lba += c; p += (size_t)c * 512; rem -= c;
    }
    kmemcpy(out, buf + 8, len);
    kfree(buf);
    return len;
}
