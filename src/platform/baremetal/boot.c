/*
 * Bare-metal platform backend. Limine boots us into 64-bit long mode with a
 * framebuffer ready; we bring up GDT/IDT/PIC/PIT + PS/2 input, wrap the
 * framebuffer in a surface, and run the same desktop main loop as the hosted
 * target. Renders to a RAM back buffer then blits to the MMIO framebuffer to
 * avoid slow read-modify-write over the bus and to prevent tearing.
 */
#include "limine.h"
#include "types.h"
#include "surface.h"
#include "input.h"
#include "desktop.h"
#include "mem.h"

#include "serial.h"
#include "gdt.h"
#include "idt.h"
#include "pic.h"
#include "pit.h"
#include "kheap.h"
#include "keyboard.h"
#include "mouse.h"
#include "rtc.h"
#include "clock.h"
#include "netstack.h"
#include "ata.h"
#include "io.h"

__attribute__((used, section(".limine_requests")))
static volatile LIMINE_BASE_REVISION(3);

__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request fb_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST, .revision = 0
};
__attribute__((used, section(".limine_requests")))
static volatile struct limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST, .revision = 0
};
__attribute__((used, section(".limine_requests")))
static volatile struct limine_memmap_request memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST, .revision = 0
};

__attribute__((used, section(".limine_requests_start")))
static volatile LIMINE_REQUESTS_START_MARKER;
__attribute__((used, section(".limine_requests_end")))
static volatile LIMINE_REQUESTS_END_MARKER;

static void hang(void) { for (;;) { cli(); hlt(); } }

static void enable_sse(void) {
    uint64_t cr0, cr4;
    __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
    cr0 &= ~(1UL << 2);   /* clear EM (no FPU emulation) */
    cr0 |=  (1UL << 1);   /* set MP */
    __asm__ volatile("mov %0, %%cr0" : : "r"(cr0));
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    cr4 |= (1UL << 9) | (1UL << 10);  /* OSFXSR | OSXMMEXCPT */
    __asm__ volatile("mov %0, %%cr4" : : "r"(cr4));
}

static void init_heap(void) {
    uint64_t hhdm = hhdm_request.response->offset;
    struct limine_memmap_response *mm = memmap_request.response;
    uint64_t best_base = 0, best_len = 0;
    for (uint64_t i = 0; i < mm->entry_count; i++) {
        struct limine_memmap_entry *e = mm->entries[i];
        if (e->type == LIMINE_MEMMAP_USABLE && e->length > best_len) {
            best_len = e->length;
            best_base = e->base;
        }
    }
    serial_puts("heap: base="); serial_puthex(best_base + hhdm);
    serial_puts(" size="); serial_putdec(best_len / 1024 / 1024); serial_puts(" MB\n");
    kheap_init((void *)(best_base + hhdm), best_len);
}

void kmain(void) {
    enable_sse();
    serial_init();
    serial_puts("\n=== Osmium OS booting ===\n");

    if (!LIMINE_BASE_REVISION_SUPPORTED) { serial_puts("limine base rev unsupported\n"); hang(); }
    if (!fb_request.response || fb_request.response->framebuffer_count < 1) {
        serial_puts("no framebuffer\n"); hang();
    }
    struct limine_framebuffer *fb = fb_request.response->framebuffers[0];
    serial_puts("framebuffer: "); serial_putdec(fb->width); serial_puts("x");
    serial_putdec(fb->height); serial_puts(" bpp="); serial_putdec(fb->bpp); serial_puts("\n");

    init_heap();

    gdt_init();      serial_puts("gdt ok\n");
    idt_init();      serial_puts("idt ok\n");
    pic_remap();     serial_puts("pic ok\n");
    pit_init(1000);  serial_puts("pit ok\n");
    rtc_init();
    { clock_time_t now; clock_now(&now);
      serial_puts("rtc: "); serial_putdec(now.year); serial_puts("-");
      serial_putdec(now.month); serial_puts("-"); serial_putdec(now.day);
      serial_puts(" "); serial_putdec(now.hour); serial_puts(":");
      serial_putdec(now.min); serial_puts(":"); serial_putdec(now.sec); serial_puts("\n"); }
    keyboard_init(); serial_puts("keyboard ok\n");
    mouse_set_bounds((int)fb->width, (int)fb->height);
    mouse_init();    serial_puts("mouse ok\n");

    sti();

    net_baremetal_init(hhdm_request.response->offset);

    if (ata_init()) {
        static uint8_t wb[512], rb[512];
        for (int i = 0; i < 512; i++) wb[i] = (uint8_t)(i ^ 0xA5);
        ata_write(4096, 1, wb);
        kmemset(rb, 0, 512);
        ata_read(4096, 1, rb);
        int ok = 1;
        for (int i = 0; i < 512; i++) if (rb[i] != wb[i]) { ok = 0; break; }
        serial_puts(ok ? "ata: sector read/write self-test PASS\n"
                       : "ata: sector read/write self-test FAIL\n");
    }

    int W = (int)fb->width, H = (int)fb->height;
    surface_t backbuf;
    backbuf.width = W;
    backbuf.height = H;
    backbuf.pitch = W;
    backbuf.pixels = (uint32_t *)kmalloc((size_t)W * H * 4);
    if (!backbuf.pixels) { serial_puts("no backbuffer mem\n"); hang(); }

    uint32_t *fb_base = (uint32_t *)fb->address;
    int fb_pitch_px = (int)(fb->pitch / 4);

    desktop_init(W, H);
    serial_puts("desktop up - entering main loop\n");

    uint64_t last = pit_ticks_ms();
    for (;;) {
        input_event_t ev;
        while (keyboard_poll(&ev)) desktop_handle_event(&ev);
        while (mouse_poll(&ev)) desktop_handle_event(&ev);

        uint64_t now = pit_ticks_ms();
        if (now - last >= 16) {                 /* ~60 FPS */
            double dt = (double)(now - last) / 1000.0;
            last = now;
            desktop_update(dt);
            desktop_render(&backbuf);
            for (int y = 0; y < H; y++)
                kmemcpy(fb_base + (size_t)y * fb_pitch_px,
                        backbuf.pixels + (size_t)y * W, (size_t)W * 4);
        }
        hlt();   /* sleep until the next interrupt */
    }
}
