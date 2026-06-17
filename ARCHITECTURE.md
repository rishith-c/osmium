# Osmium OS — Architecture

Osmium is a small but genuinely bootable x86-64 operating-system prototype with a
software-rendered graphical desktop, PS/2 keyboard + mouse drivers, a window
manager (drag, snap, Alt+Tab, 3 virtual desktops), a terminal that renders a
smooth spinning ASCII **donut**, plus 29 apps including a file manager and a
settings app.

It is designed so the **same GUI/terminal/app code** runs in two places:

| Target        | Bootloader / host | Graphics            | Input            | Purpose                          |
|---------------|-------------------|---------------------|------------------|----------------------------------|
| `baremetal`   | Limine (BIOS)     | Limine framebuffer  | PS/2 (IRQ1/IRQ12)| The real OS, booted in **QEMU**  |
| `hosted`      | macOS/Linux + SDL2| SDL texture         | SDL events       | Instant, verifiable demo         |

Roughly 90% of the source (everything in `gui/`, `terminal/`, `apps/`) is
platform-independent. The platform layer only has to (a) hand the core a
**framebuffer surface** and (b) feed it **input events**. This is what makes the
project both *runnable today* (SDL) and *a real kernel* (QEMU).

```
                +-------------------------------------------------+
                |                  shared core                    |
                |  gfx · font · window · compositor · desktop     |
                |  terminal · donut · vfs · filemanager · settings|
                +------------------▲-----------------▲------------+
                                   │ surface_t       │ input_event_t
            +----------------------┴-----+   +--------┴----------------------+
            |  platform/baremetal        |   |  platform/hosted              |
            |  Limine + IDT/PIC/PIT      |   |  SDL2 window + event loop     |
            |  PS/2 kbd + mouse          |   |  (macOS / Linux)              |
            |  framebuffer + kheap       |   |  libc malloc                  |
            +----------------------------+   +-------------------------------+
```

## Directory layout

```
osmium/
├── ARCHITECTURE.md          ← this file
├── README.md                ← dependencies, install, build, run
├── Makefile                 ← `make run` (QEMU) · `make hosted` (SDL)
├── linker.ld                ← higher-half x86-64 kernel link script
├── limine.conf              ← Limine boot entry
├── third_party/limine/      ← vendored Limine v8.7 (bootloader + limine.h)
└── src/
    ├── include/             ← shared headers (the portability contract)
    │   ├── types.h          ← fixed-width ints, common macros
    │   ├── mem.h            ← kmalloc/kfree/kmemcpy/kstr* (impl per platform)
    │   ├── surface.h        ← surface_t: a 32-bpp XRGB pixel buffer
    │   ├── input.h          ← input_event_t (keys + mouse)
    │   ├── gfx.h            ← drawing primitives
    │   └── desktop.h        ← the 4-call API the platform drives
    ├── gui/
    │   ├── font8x16.h       ← 8×16 bitmap font (ASCII 0x20–0x7E)
    │   ├── gfx.c            ← pixels, rects, lines, text, blit, alpha
    │   ├── window.c/.h      ← window_t + lifecycle
    │   ├── compositor.c/.h  ← z-order, focus, titlebars, dragging, close
    │   ├── cursor.h         ← mouse-cursor bitmap
    │   └── desktop.c/.h     ← wallpaper, taskbar, app launching, top loop
    ├── terminal/
    │   ├── terminal.c/.h    ← text grid (cols×rows), colored cells, prompt
    │   └── donut.c/.h       ← rotating-torus ASCII renderer
    ├── apps/
    │   ├── vfs.c/.h         ← writable in-memory file tree
    │   ├── filemanager.c/.h ← directory browser window
    │   ├── editor.c/.h      ← reusable multi-line text-editor widget
    │   ├── notes.c/.h       ← Notes (editor + save to VFS)
    │   ├── pylite.c/.h      ← from-scratch Python-subset interpreter
    │   ├── pyapp.c/.h       ← Python IDE (editor + Run + output pane)
    │   ├── calculator.c/.h  ← keypad calculator (evaluates via pylite)
    │   ├── browser.c/.h     ← web browser (URL bar, history, HTML→text)
    │   └── settings.c/.h    ← bg color, donut speed, clock toggle
    ├── net/
    │   └── netstack.c/.h    ← Ethernet/ARP/IPv4/UDP/DHCP/DNS/TCP/HTTP (bare metal)
    ├── kernel/
    │   ├── klib.c           ← freestanding mem/str + tiny printf-to-serial
    │   ├── kheap.c          ← first-fit heap over a Limine usable region
    │   ├── gdt.c            ← flat 64-bit GDT
    │   ├── idt.c            ← IDT + exception stubs
    │   ├── isr.c            ← ISR/IRQ dispatch
    │   ├── pic.c            ← 8259 PIC remap (0x20–0x2F)
    │   ├── pit.c            ← 8254 PIT, 1 kHz tick
    │   ├── pci.c            ← PCI config-space enumeration
    │   ├── vmm.c            ← maps device MMIO into the page tables
    │   └── *.h, io.h        ← inb/outb/inl/outl, port macros
    ├── drivers/
    │   ├── serial.c/.h      ← 16550 COM1 debug log
    │   ├── framebuffer.c/.h ← wraps Limine framebuffer → surface_t
    │   ├── keyboard.c/.h    ← PS/2 set-1 scancodes → input_event_t
    │   ├── mouse.c/.h       ← PS/2 mouse, 3-byte packets → input_event_t
    │   ├── rtc.c/.h         ← CMOS real-time clock (implements clock_now)
    │   └── e1000.c/.h       ← Intel 82540EM NIC (polled RX/TX rings)
    └── platform/
        ├── baremetal/boot.c ← Limine requests + kstart() + main loop
        └── hosted/main.c    ← SDL2 setup + event loop
```

## The portability contract

```c
// surface.h — a 32-bit XRGB framebuffer (0x00RRGGBB)
typedef struct { uint32_t *pixels; int width, height, pitch; } surface_t;

// input.h — what the platform feeds the core
typedef struct {
    int type;            // EV_KEY_DOWN/UP, EV_MOUSE_MOVE, EV_MOUSE_BUTTON
    int key; char ch;    // keyboard
    int mx, my, button, pressed;   // mouse (absolute coords)
} input_event_t;

// desktop.h — the only four calls a platform makes
void desktop_init(int w, int h);
void desktop_handle_event(const input_event_t *ev);
void desktop_update(double dt);     // advance animations
void desktop_render(surface_t *fb); // composite the whole screen
```

Platform main loop (identical shape on both targets):

```
desktop_init(W, H)
loop forever:
    for each pending event:  desktop_handle_event(&ev)
    desktop_update(dt)
    desktop_render(backbuffer)
    present(backbuffer)        // SDL upload  |  memcpy → MMIO framebuffer
    pace to ~60 FPS
```

## Boot flow (bare metal)

1. BIOS loads Limine from the El-Torito ISO (`limine-bios-cd.bin`).
2. Limine reads `limine.conf`, loads `osmium.elf`, enters **64-bit long mode**
   with paging + a higher-half mapping + a linear **framebuffer** already set up,
   and jumps to `kstart()`.
3. `kstart()`: enable SSE → serial log → GDT → IDT → remap PIC → PIT 1 kHz →
   init heap from the Limine memory map → init keyboard + mouse → wrap the
   framebuffer in a `surface_t` → `desktop_init()` → run the main loop with
   interrupts enabled.
4. IRQ handlers push keyboard/mouse bytes into ring buffers; the main loop
   converts them to `input_event_t`s.

No custom paging, VM, or task scheduler — a single cooperative loop keeps the
prototype small and the donut smooth. These are the obvious next milestones
(see "Roadmap").

## The donut

Standard rotating-torus renderer (Andy Sloane's method): two angles `θ` (around
the tube) and `φ` (around the ring) sweep a torus; each point is rotated by the
running animation angles `A`,`B`, perspective-projected to the terminal's
character grid, z-buffered, and shaded by its surface normal's dot product with
the light direction into the ramp `.,-~:;=!*#$@`. `sin`/`cos` come from a small
Taylor approximation (`terminal/donut.c`) since the kernel is freestanding (no
libm). It renders into the terminal's text grid, so it is a *true* ASCII donut
in a *real* terminal widget.

## Window management

`compositor.c` owns a z-ordered list of `window_t`. It draws each window's
titlebar (title + close box), 1-px border, and blits its content surface.
Mouse-down on a titlebar raises+focuses the window and begins a drag; on the
close box it destroys the window; inside the content it is translated to
window-local coordinates and dispatched to that window's `on_event`. Dragging a
window to a screen edge **snaps** it (top = maximize, side = half, corner =
quarter tile); the maximize box toggles fullscreen and restores the pre-drag
rect. **Alt+Tab** (`comp_cycle_focus`) round-robins focus. Each window carries a
`workspace` field, so the compositor implements **3 virtual desktops**: it only
draws/dispatches windows on the current workspace, `comp_set_workspace` switches,
and `comp_send_to_workspace` moves a window between them. The desktop draws a
wallpaper, clickable icons, and a bottom taskbar with the workspace switcher and
one button per app.

## Build & toolchain

- **Compiler:** Apple/LLVM `clang` with `--target=x86_64-elf -ffreestanding`
  (no cross-GCC needed). **Linker:** `ld.lld`.
- **Image:** `xorriso` builds an El-Torito ISO; the `limine` host tool installs
  the BIOS stage. **Run:** `qemu-system-x86_64`.
- **Hosted:** plain `clang` + `pkg-config sdl2`.

See `README.md` for exact commands.

## Roadmap (intentional cut lines for a "prototype")

Implemented: boot, framebuffer GUI, kbd+mouse (arrows/Ctrl/Alt/F-keys), a
compositor/WM with move/minimize/maximize, **full edge + corner snapping**,
**Alt+Tab**, and **3 virtual desktops** (with send-to-workspace) + a searchable
Start menu + 4 themes + desktop icons + context menu + clock popup + screensaver
+ toasts, a shell terminal (donut + VFS commands + Python), 29 apps, the pylite
interpreter, a from-scratch TCP/IP stack (e1000 + ARP/IP/UDP/DHCP/DNS/TCP/HTTP)
+ web browser with a host-rendered image mode, a real-time clock, PC-speaker
sound, and an ATA disk driver with persistent files + settings (including
**drag-and-drop** file move and new/delete in Files), and the heap. The platform
boundary is a handful of small headers — `mem.h`, `net.h`, `clock.h`,
`storage.h` (block I/O), `sound.h` — each implemented by the host on the hosted
target and by the kernel on bare metal. With virtual desktops, full snapping,
Alt+Tab, and DnD now done, the remaining frontier is **preemptive multitasking**
(a scheduler + userland processes) and a **structured on-disk filesystem**
(persistence is still a flat serialized blob) — along with native TLS/HTTPS,
paging-backed `mmap`, ELF program loading, and a syscall ABI.
