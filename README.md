# Osmium OS

A small but **genuinely bootable** x86-64 operating-system prototype: it boots
under QEMU via the Limine bootloader into 64-bit long mode, brings up a
software-rendered graphical **desktop** with a window manager, **PS/2 keyboard
and mouse** drivers, and a **terminal that runs a smooth spinning ASCII donut** —
plus a file manager and a settings app.

The same GUI/terminal/app code also builds as a native **SDL2 app** on
macOS/Linux, so you can see and hack on the desktop instantly without an
emulator. (That hosted path is also how the renderer is verified — see
`make shot`.)

![Osmium booted in QEMU — the spinning ASCII donut](screenshots/qemu-donut.png)

> Above: Osmium running on bare metal in QEMU (1280×800 framebuffer). The
> Terminal window hosts the rotating, z-buffered, light-shaded ASCII torus.

| Desktop + apps (hosted) | Keyboard working (`help` typed in QEMU) |
|---|---|
| ![desktop](screenshots/desktop.png) | ![keyboard](screenshots/keyboard.png) |

## Features

- **Boot:** Limine (BIOS El-Torito ISO) → 64-bit long mode, paging + linear
  framebuffer set up by the bootloader.
- **Kernel:** flat GDT, full IDT with exception + IRQ dispatch, 8259 PIC remap,
  8254 PIT (1 kHz tick), first-fit heap over the Limine memory map, SSE enabled.
- **Drivers:** 16550 serial debug log, Limine framebuffer, **PS/2 keyboard**
  (scancode set 1, shift/caps), **PS/2 mouse** (IRQ12, 3-byte packets).
- **GUI:** 32-bpp software compositor — z-ordered windows, focus, titlebars,
  drag-to-move, close box, drop shadows, an 8×16 bitmap font, hardware-free
  mouse cursor, wallpaper, and a taskbar with a clock.
- **Terminal + donut:** a text grid hosting Andy-Sloane-style rotating-torus
  ASCII art with a working command line (`help`, `spin`, `stop`, `faster`,
  `slower`, `clear`, `ver`).
- **Apps:** a **file manager** over an in-memory VFS (browse dirs, preview text
  files) and a **settings** app (wallpaper, donut speed, taskbar clock).
- **Two build targets** from one codebase: `baremetal` (the real OS) and
  `hosted` (SDL2 demo).

See [ARCHITECTURE.md](ARCHITECTURE.md) for the full design and source-tree map.

## Dependencies

`clang` (cross-compiles to `x86_64-elf` with no cross-GCC needed), `ld.lld`,
`xorriso`, `qemu`, and `sdl2` for the hosted demo. **Limine is vendored** in
`third_party/limine/` (its host tool is built automatically), so no network is
needed at build time.

### macOS (Homebrew)

```sh
xcode-select --install        # provides clang
brew install lld xorriso qemu sdl2
```

### Linux (Debian/Ubuntu)

```sh
sudo apt install clang lld xorriso qemu-system-x86 build-essential libsdl2-dev
```

## Build & run

```sh
# The real OS: build the bootable ISO and launch it in QEMU
make run

# The hosted desktop demo (native SDL2 window, no emulator)
make run-hosted

# Headless render to build/osmium.bmp (used for verification/CI; no display)
make shot

# Individual artifacts
make kernel     # build/osmium.elf
make iso        # osmium.iso
make hosted     # build/osmium-hosted
make clean
```

`make run` opens a QEMU window. To watch the kernel's boot log, it is wired to
the serial console (`-serial stdio`), so you'll see:

```
=== Osmium OS booting ===
framebuffer: 1280x800 bpp=32
heap: base=0x... size=509 MB
gdt ok / idt ok / pic ok / pit ok / keyboard ok / mouse ok
desktop up - entering main loop
```

## Using it

- **Taskbar** (bottom): click **Terminal**, **Files**, or **Settings** to open
  (or focus) an app. The Terminal opens automatically on boot.
- **Windows:** drag a titlebar to move; click the red **✕** to close. Clicking a
  window raises and focuses it.
- **Terminal:** type a command and press Enter. Try `help`, then `faster`,
  `slower`, `stop`, `spin`.
- **Files:** click `[..]` to go up, a `[D]` folder to enter it, an `[F]` file to
  preview its contents.
- **Settings:** click a background swatch, nudge the donut speed with `−`/`+`,
  toggle the taskbar clock.

## How it fits together

The platform-independent core (`src/gui`, `src/terminal`, `src/apps`) draws onto
a `surface_t` (a 32-bpp pixel buffer) and consumes `input_event_t`s. Each
platform only has to provide a framebuffer surface and an event source, then
drive four calls — `desktop_init / handle_event / update / render` — in a loop.
On bare metal those come from the Limine framebuffer and PS/2 IRQ handlers; on
the hosted target they come from SDL. That boundary is what lets the project be
both a real kernel and an instantly-runnable demo. Details in
[ARCHITECTURE.md](ARCHITECTURE.md).

## Troubleshooting

- **`ld.lld: command not found`** — `brew install lld` (it installs `ld.lld` on
  your `PATH`). The Makefile uses `ld.lld` explicitly.
- **QEMU shows a black screen** — give it a second; the donut renders at ~60 FPS
  once `desktop up` appears on the serial log. Ensure you ran `make run` (not a
  bare `qemu` without the Limine ISO).
- **No window on `make run-hosted`** — that target needs a graphical session;
  use `make shot` to render headlessly to a BMP instead.
- **Rebuild from scratch** — `make clean && make run`.

## Status / roadmap

Implemented: boot, framebuffer GUI, keyboard + mouse, compositor/WM, terminal +
donut, file manager, settings, kernel heap. Intentionally **not** implemented
(natural next steps for a prototype): a preemptive scheduler and userland
processes, a real on-disk filesystem (the VFS is in-memory), paging-backed
allocation, ELF program loading, and a syscall ABI.

## License

Project code is provided as-is for educational use. The bundled bootloader in
`third_party/limine/` is licensed separately (see its `LICENSE`).
