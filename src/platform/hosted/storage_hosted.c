/* Hosted block layer: persist the VFS blob to a file next to the binary. */
#include "storage.h"
#include <stdio.h>

#define FS_FILE ".osmium-fs.bin"

int storage_write_blob(const uint8_t *data, int len) {
    FILE *f = fopen(FS_FILE, "wb");
    if (!f) return -1;
    uint8_t hdr[4] = { (uint8_t)(len & 0xFF), (uint8_t)((len>>8)&0xFF),
                       (uint8_t)((len>>16)&0xFF), (uint8_t)((len>>24)&0xFF) };
    fwrite(hdr, 1, 4, f);
    fwrite(data, 1, (size_t)len, f);
    fclose(f);
    return 0;
}

int storage_read_blob(uint8_t *out, int cap) {
    FILE *f = fopen(FS_FILE, "rb");
    if (!f) return -1;
    uint8_t hdr[4];
    if (fread(hdr, 1, 4, f) != 4) { fclose(f); return -1; }
    int len = hdr[0] | (hdr[1]<<8) | (hdr[2]<<16) | ((int)hdr[3]<<24);
    if (len <= 0 || len > cap) { fclose(f); return -1; }
    int n = (int)fread(out, 1, (size_t)len, f);
    fclose(f);
    return n == len ? len : -1;
}
