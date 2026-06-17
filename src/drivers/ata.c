#include "ata.h"
#include "io.h"
#include "serial.h"

#define ATA_DATA     0x1F0
#define ATA_SECCOUNT 0x1F2
#define ATA_LBA_LO   0x1F3
#define ATA_LBA_MID  0x1F4
#define ATA_LBA_HI   0x1F5
#define ATA_DRIVE    0x1F6
#define ATA_CMD      0x1F7   /* write: command */
#define ATA_STATUS   0x1F7   /* read: status   */
#define ATA_CTRL     0x3F6

#define ST_ERR 0x01
#define ST_DRQ 0x08
#define ST_DF  0x20
#define ST_RDY 0x40
#define ST_BSY 0x80

#define CMD_READ  0x20
#define CMD_WRITE 0x30
#define CMD_FLUSH 0xE7
#define CMD_IDENTIFY 0xEC

static int g_present;

static void io_delay_400ns(void) { for (int i = 0; i < 4; i++) (void)inb(ATA_CTRL); }

static int wait_bsy_clear(void) {
    for (int i = 0; i < 1000000; i++)
        if (!(inb(ATA_STATUS) & ST_BSY)) return 0;
    return -1;
}

static int wait_drq(void) {
    for (int i = 0; i < 1000000; i++) {
        uint8_t s = inb(ATA_STATUS);
        if (s & (ST_ERR | ST_DF)) return -1;
        if (!(s & ST_BSY) && (s & ST_DRQ)) return 0;
    }
    return -1;
}

static void select_lba(uint32_t lba, uint8_t count) {
    outb(ATA_DRIVE, 0xE0 | ((lba >> 24) & 0x0F));   /* master, LBA mode */
    io_delay_400ns();
    outb(ATA_SECCOUNT, count);
    outb(ATA_LBA_LO, (uint8_t)(lba & 0xFF));
    outb(ATA_LBA_MID, (uint8_t)((lba >> 8) & 0xFF));
    outb(ATA_LBA_HI, (uint8_t)((lba >> 16) & 0xFF));
}

int ata_init(void) {
    /* select master, see if the bus floats (0xFF = no device) */
    outb(ATA_DRIVE, 0xE0);
    io_delay_400ns();
    uint8_t st = inb(ATA_STATUS);
    if (st == 0xFF) { g_present = 0; serial_puts("ata: no disk (floating bus)\n"); return 0; }

    /* IDENTIFY to confirm a device responds */
    select_lba(0, 0);
    outb(ATA_CMD, CMD_IDENTIFY);
    io_delay_400ns();
    st = inb(ATA_STATUS);
    if (st == 0) { g_present = 0; serial_puts("ata: no disk\n"); return 0; }
    if (wait_drq() == 0) {
        for (int i = 0; i < 256; i++) (void)inw(ATA_DATA);  /* consume IDENTIFY data */
    }
    g_present = 1;
    serial_puts("ata: disk present (LBA28 PIO)\n");
    return 1;
}

int ata_present(void) { return g_present; }

int ata_read(uint32_t lba, uint8_t count, void *buf) {
    if (!g_present) return -1;
    if (wait_bsy_clear() < 0) return -1;
    select_lba(lba, count);
    outb(ATA_CMD, CMD_READ);
    uint16_t *w = (uint16_t *)buf;
    int n = count ? count : 256;
    for (int s = 0; s < n; s++) {
        if (wait_drq() < 0) return -1;
        for (int i = 0; i < 256; i++) w[s * 256 + i] = inw(ATA_DATA);
    }
    return 0;
}

int ata_write(uint32_t lba, uint8_t count, const void *buf) {
    if (!g_present) return -1;
    if (wait_bsy_clear() < 0) return -1;
    select_lba(lba, count);
    outb(ATA_CMD, CMD_WRITE);
    const uint16_t *w = (const uint16_t *)buf;
    int n = count ? count : 256;
    for (int s = 0; s < n; s++) {
        if (wait_drq() < 0) return -1;
        for (int i = 0; i < 256; i++) outw(ATA_DATA, w[s * 256 + i]);
    }
    outb(ATA_CMD, CMD_FLUSH);
    wait_bsy_clear();
    return 0;
}
