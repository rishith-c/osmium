#include "e1000.h"
#include "pci.h"
#include "vmm.h"
#include "mem.h"
#include "serial.h"

/* registers */
#define REG_CTRL   0x0000
#define REG_STATUS 0x0008
#define REG_EERD   0x0014
#define REG_ICR    0x00C0
#define REG_IMS    0x00D0
#define REG_IMC    0x00D8
#define REG_RCTL   0x0100
#define REG_TCTL   0x0400
#define REG_TIPG   0x0410
#define REG_RDBAL  0x2800
#define REG_RDBAH  0x2804
#define REG_RDLEN  0x2808
#define REG_RDH    0x2810
#define REG_RDT    0x2818
#define REG_TDBAL  0x3800
#define REG_TDBAH  0x3804
#define REG_TDLEN  0x3808
#define REG_TDH    0x3810
#define REG_TDT    0x3818
#define REG_RAL0   0x5400
#define REG_RAH0   0x5404
#define REG_MTA    0x5200

#define CTRL_RST   (1u << 26)
#define CTRL_SLU   (1u << 6)
#define CTRL_ASDE  (1u << 5)

#define RCTL_EN    (1u << 1)
#define RCTL_UPE   (1u << 3)
#define RCTL_MPE   (1u << 4)
#define RCTL_BAM   (1u << 15)
#define RCTL_SECRC (1u << 26)

#define TCTL_EN    (1u << 1)
#define TCTL_PSP   (1u << 3)

#define TXD_EOP    (1u << 0)
#define TXD_IFCS   (1u << 1)
#define TXD_RS     (1u << 3)
#define STAT_DD    (1u << 0)

#define NUM_RX 32
#define NUM_TX 8
#define BUF_SZ 2048

struct rx_desc { uint64_t addr; uint16_t len; uint16_t csum; uint8_t status; uint8_t err; uint16_t special; } __attribute__((packed));
struct tx_desc { uint64_t addr; uint16_t len; uint8_t cso; uint8_t cmd; uint8_t status; uint8_t css; uint16_t special; } __attribute__((packed));

static volatile uint8_t *g_mmio;
static uint64_t  g_hhdm;
static uint8_t   g_mac[6];

static volatile struct rx_desc *g_rx;   /* volatile: DMA writes DD/len back */
static volatile struct tx_desc *g_tx;
static uint8_t *g_rxbuf[NUM_RX];
static uint8_t *g_txbuf[NUM_TX];
static uint32_t g_rx_cur, g_tx_cur;

static inline uint32_t rd(uint32_t r) { return *(volatile uint32_t *)(g_mmio + r); }
static inline void wr(uint32_t r, uint32_t v) { *(volatile uint32_t *)(g_mmio + r) = v; }
static inline uint64_t phys(volatile void *p) { return (uint64_t)p - g_hhdm; }
static void delay(void) { for (volatile int i = 0; i < 1000000; i++) {} }

/* descriptor rings must be 16-byte aligned; the heap only guarantees 8 */
static void *alloc_aligned(size_t n, size_t align) {
    uint8_t *raw = (uint8_t *)kmalloc(n + align);
    uint64_t a = ((uint64_t)raw + (align - 1)) & ~(uint64_t)(align - 1);
    return (void *)a;
}

void e1000_get_mac(uint8_t mac[6]) { for (int i = 0; i < 6; i++) mac[i] = g_mac[i]; }

int e1000_init(uint64_t hhdm) {
    g_hhdm = hhdm;
    pci_dev_t dev = pci_find(0x8086, 0x100E);   /* 82540EM */
    if (!dev.found) { serial_puts("e1000: no NIC found\n"); return 0; }
    pci_enable_bus_master(&dev);
    g_mmio = (volatile uint8_t *)mmio_map(hhdm, dev.bar0, 0x20000);
    serial_puts("e1000: bar0="); serial_puthex(dev.bar0); serial_puts("\n");

    wr(REG_IMC, 0xFFFFFFFF);                     /* mask interrupts */
    wr(REG_CTRL, rd(REG_CTRL) | CTRL_RST);       /* reset */
    delay();
    wr(REG_IMC, 0xFFFFFFFF);
    wr(REG_CTRL, rd(REG_CTRL) | CTRL_SLU | CTRL_ASDE);

    for (int i = 0; i < 128; i++) wr(REG_MTA + i * 4, 0);

    /* MAC from receive-address registers (QEMU populates these) */
    uint32_t ral = rd(REG_RAL0), rah = rd(REG_RAH0);
    g_mac[0] = ral; g_mac[1] = ral >> 8; g_mac[2] = ral >> 16; g_mac[3] = ral >> 24;
    g_mac[4] = rah; g_mac[5] = rah >> 8;

    /* RX ring */
    g_rx = (volatile struct rx_desc *)alloc_aligned(sizeof(struct rx_desc) * NUM_RX, 256);
    kmemset((void *)g_rx, 0, sizeof(struct rx_desc) * NUM_RX);
    for (int i = 0; i < NUM_RX; i++) {
        g_rxbuf[i] = (uint8_t *)kmalloc(BUF_SZ);
        g_rx[i].addr = phys(g_rxbuf[i]);
        g_rx[i].status = 0;
    }
    wr(REG_RDBAL, (uint32_t)(phys(g_rx) & 0xFFFFFFFF));
    wr(REG_RDBAH, (uint32_t)(phys(g_rx) >> 32));
    wr(REG_RDLEN, NUM_RX * sizeof(struct rx_desc));
    wr(REG_RDH, 0);
    wr(REG_RDT, NUM_RX - 1);
    g_rx_cur = 0;
    wr(REG_RCTL, RCTL_EN | RCTL_BAM | RCTL_UPE | RCTL_MPE | RCTL_SECRC);

    /* TX ring */
    g_tx = (volatile struct tx_desc *)alloc_aligned(sizeof(struct tx_desc) * NUM_TX, 256);
    kmemset((void *)g_tx, 0, sizeof(struct tx_desc) * NUM_TX);
    for (int i = 0; i < NUM_TX; i++) {
        g_txbuf[i] = (uint8_t *)kmalloc(BUF_SZ);
        g_tx[i].status = STAT_DD;
    }
    wr(REG_TDBAL, (uint32_t)(phys(g_tx) & 0xFFFFFFFF));
    wr(REG_TDBAH, (uint32_t)(phys(g_tx) >> 32));
    wr(REG_TDLEN, NUM_TX * sizeof(struct tx_desc));
    wr(REG_TDH, 0);
    wr(REG_TDT, 0);
    g_tx_cur = 0;
    wr(REG_TIPG, 0x0060200A);
    wr(REG_TCTL, TCTL_EN | TCTL_PSP | (0x0F << 4) | (0x40 << 12));

    serial_puts("e1000: up mac=");
    for (int i = 0; i < 6; i++) { serial_puthex(g_mac[i]); serial_puts(i < 5 ? ":" : " "); }
    serial_puts("status="); serial_puthex(rd(REG_STATUS)); serial_puts("\n");
    return 1;
}

int e1000_send(const void *data, uint16_t len) {
    if (len > BUF_SZ) len = BUF_SZ;
    uint32_t t = g_tx_cur;
    kmemcpy(g_txbuf[t], data, len);
    g_tx[t].addr = phys(g_txbuf[t]);
    g_tx[t].len = len;
    g_tx[t].cso = 0;
    g_tx[t].cmd = TXD_EOP | TXD_IFCS | TXD_RS;
    g_tx[t].status = 0;
    g_tx_cur = (t + 1) % NUM_TX;
    wr(REG_TDT, g_tx_cur);
    for (volatile int spin = 0; spin < 4000000; spin++)
        if (g_tx[t].status & 0x0F) return 1;
    return 1;
}

int e1000_poll(void *buf, uint16_t *len) {
    uint32_t i = g_rx_cur;
    if (!(g_rx[i].status & STAT_DD)) return 0;
    uint16_t l = g_rx[i].len;
    if (l > BUF_SZ) l = BUF_SZ;
    kmemcpy(buf, g_rxbuf[i], l);
    *len = l;
    g_rx[i].status = 0;
    wr(REG_RDT, i);
    g_rx_cur = (i + 1) % NUM_RX;
    return 1;
}
