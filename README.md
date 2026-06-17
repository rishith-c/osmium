# Osmium OS

A small but **genuinely bootable** x86-64 operating-system prototype: it boots
under QEMU via the Limine bootloader into 64-bit long mode, brings up a
software-rendered graphical **desktop** with a window manager, **PS/2 keyboard
and mouse** drivers, and a **terminal that runs a smooth spinning ASCII donut** —
plus a file manager, a **Notes** editor, a **Python** interpreter (written from
scratch), a **Calculator**, a **web Browser** backed by a **from-scratch TCP/IP
network stack** (with `https://` via a host TLS proxy — real sites like Google
load), a real-time clock, and a settings app.

The same GUI/terminal/app code also builds as a native **SDL2 app** on
macOS/Linux, so you can see and hack on the desktop instantly without an
emulator. (That hosted path is also how the renderer is verified — see
`make shot`.)

![Osmium booted in QEMU — the spinning ASCII donut](screenshots/qemu-donut.png)

> Above: Osmium running on bare metal in QEMU (1280×800 framebuffer). The
> Terminal window hosts the rotating, z-buffered, light-shaded ASCII torus.

![Browser fetching example.com on bare metal in QEMU](screenshots/browser-baremetal.png)

> Above: the **Browser** running on bare metal in QEMU, showing `HTTP 200` and
> the live text of `http://example.com` — fetched through Osmium's own
> e1000 → ARP → IP → UDP → DHCP → DNS → TCP → HTTP stack. The taskbar shows the
> real wall-clock time from the hardware RTC.

![Python running on bare metal in QEMU](screenshots/python-baremetal.png)

> Above: the from-scratch **Python interpreter** running on bare metal — the
> editor (top) ran with Ctrl+R and printed a Fibonacci sequence, a list
> comprehension, and `sum(range(101))` in the output pane. Notes and Calculator
> are open behind it.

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
- **GUI / window manager:** 32-bpp software compositor — z-ordered windows,
  focus, titlebars with **minimize / maximize / close**, **drag-to-move**,
  **snapping** (drag to the top = maximize, to a side = half screen, to a corner
  = quarter tile), **Alt+Tab** window switching, **3 virtual desktops** (taskbar
  [1][2][3] switcher) with **send-to-workspace** (Alt+1/2/3), drop shadows, an
  8×16 bitmap font, a mouse cursor, wallpaper, **4 switchable themes**, a
  **Start menu** (2-column app grid, type to search) and a taskbar showing open
  windows + a live clock.
- **Desktop / shell:** clickable **desktop icons** on the wallpaper, a
  **right-click context menu** (quick-launch apps + start the screensaver), a
  **taskbar clock popup** (big time, weekday, date, and a mini month calendar
  with today highlighted), transient **toast notifications** (top-right, e.g. on
  save / file ops / boot), and an idle **starfield screensaver** after 15 s
  (any input wakes it).
- **Terminal:** opens with the Andy-Sloane-style spinning ASCII donut, and is a
  real **shell** over the filesystem — `ls`, `cd`, `pwd`, `cat`, `echo`,
  `mkdir`, `touch`, `rm`, `clear`, `run <file.py>` and `py <expr>` (both execute
  through the Python interpreter), plus `donut` / `ver`.
- **29 apps**, including:
  - **Files** (writable VFS browser + preview; **click a file to open it in the
    matching app** — text → Notes, `.py` → Python, loaded with that file — plus
    **drag-and-drop move**, and **+D** new folder / **+F** new file / **Del**
    delete, all persisted to disk), **Notes** (editor that saves to disk),
    **Python** (pylite code editor + run), **Calculator**, **Browser** (text +
    real rendered pages — see below), **Paint**, **Clock**, **Analog** (analog
    clock with RTC hands), **System Monitor**, **Task Manager**, **Stopwatch**,
    **Calendar**, **Converter** (Length / Temp / Weight units), **Mandelbrot**
    (zoomable fractal explorer), **Piano** (PC-speaker sound), **Settings**.
  - **13 games:** Minesweeper, 2048, Snake, Tetris, Game of Life, Pong, Reversi,
    Connect Four, Breakout, Memory, Sudoku, Tic-Tac-Toe (and the donut).
- **pylite** — a from-scratch Python-subset interpreter (lexer/parser/evaluator)
  used by the Python app, the shell (`run`/`py`), and the calculator.
- **Persistence:** an **ATA (IDE) disk driver**; the writable VFS *and* your
  settings (theme/wallpaper) are serialized to disk and **survive reboot**.
- **Sound:** a PC-speaker driver (PIT channel 2); the Piano plays through it.
- **Networking (bare metal):** PCI enumeration → Intel **e1000** NIC driver →
  **ARP / IPv4 / UDP / DHCP / DNS / TCP / HTTP**, all from scratch. The OS gets
  a DHCP lease, resolves names, and fetches pages through QEMU's user-mode NAT.
  **HTTPS** works via a host-side TLS proxy (the kernel has no crypto stack); the
  hosted build uses libcurl. So real sites like `google.com` load.
- **Real-time clock** from the CMOS RTC, shown live in the taskbar.
- **App shortcuts:** F1–F7 launch/focus Terminal, Files, Browser, Notes,
  Python, Calculator, Settings.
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
  preview it; click an already-previewed file again to **open** it in the
  matching app (text → Notes, `.py` → Python). **Drag** a file onto a folder or
  `[..]` to move it. **+D** makes a new folder, **+F** a new file, **Del**
  deletes the selection — all saved to disk.
- **Notes:** type freely (arrows, Home/End, Backspace/Delete all work). Press
  **Ctrl+S** to save to `/home/user/notes/scratch.txt`.
- **Python:** edit code in the top pane, press **Ctrl+R** to run it (output
  appears below), **Ctrl+S** to save to `/home/user/scripts/main.py`.
- **Calculator:** click the keypad; `=` evaluates the expression.
- **Browser:** type an `http://` URL and press Enter (it starts on
  `http://example.com`); `<` goes back, `R` reloads, Up/Down scroll.
- **Settings:** click a background swatch, nudge the donut speed with `−`/`+`,
  toggle the taskbar clock.
- **Shortcuts:** **F1**=Terminal, **F2**=Files, **F3**=Browser, **F4**=Notes,
  **F5**=Python, **F6**=Calculator, **F7**=Settings.

## Networking

Real internet access, built from the wire up. On **bare metal** the stack is:

```
PCI scan → Intel 82540EM (e1000) MMIO driver (polled RX/TX rings)
        → Ethernet → ARP → IPv4 → UDP → DHCP (lease) + DNS (resolve)
        → minimal TCP (handshake/ACK/FIN) → HTTP/1.0 GET
```

`make run` wires QEMU's user-mode networking (`-netdev user -device e1000`),
which NATs the guest to your host's real internet. At boot the OS gets a DHCP
lease (`10.0.2.15`), and the serial log shows a connectivity self-test:

```
net: ip 10.0.2.15   gw 10.0.2.2   dns 10.0.2.3
net: ready
net: GET http://example.com -> HTTP 200, 559 bytes
```

**HTTPS** works too, but the TLS is terminated *outside* the kernel (the kernel
has no crypto stack):
- **Hosted** build: `net.h` is implemented with **libcurl**, so the Browser does
  real HTTP + HTTPS + redirects directly.
- **Bare-metal** build: `https://` requests are sent as absolute-URL HTTP to a
  tiny **host proxy** (`tools/osmium-proxy.py`) reachable at `10.0.2.2:8080` via
  QEMU's NAT; the proxy does the real TLS fetch and returns the page. `make run`
  starts and stops this proxy automatically.

So `https://www.google.com`, `https://en.wikipedia.org`, etc. all load. A bare
hostname defaults to `https://`. Native in-kernel TLS is a (large) future
project — see the roadmap.

### Browser image mode (real rendering, incl. youtube.com)

Text mode only shows readable HTML, which is useless for JavaScript apps like
YouTube. So the browser has an **image mode** (toolbar `[Txt]`/`[Img]` button, or
press **Tab**): it asks the host proxy to render the URL with a **real headless
Chromium** (Playwright), then streams the resulting picture back as raw RGB,
which the OS blits. So `youtube.com` actually shows up — you see the real
rendered page. The kernel still can't run Chromium; it *displays what the host
renders* (a cloud/remote-browser model). Up/Down scroll the image.

Image mode needs the Python venv with Playwright (`make run` uses it
automatically if `.venv` exists; otherwise: `python3 -m venv .venv && .venv/bin/pip
install playwright pillow && .venv/bin/playwright install chromium`). A page image
is ~2 MB, so over the toy TCP stack it takes ~15–20 s to transfer in QEMU.

## The Python interpreter (pylite)

`src/apps/pylite.c` is a small, self-contained, tree-walking interpreter — a
real lexer (with significant-indentation `INDENT`/`DEDENT`), recursive-descent
parser, and evaluator. It runs freestanding using only the kernel allocator (a
4 MB per-run arena).

**Supported:** `int` / `float` / `str` / `bool` / `None`, lists, list
comprehensions (`[x*x for x in range(8)]`), variables, `+ - * / % **`,
comparisons, `and`/`or`/`not`, indexing (incl. negative), `if`/`elif`/`else`,
`while`, `for ... in`, `break`/`continue`, `def`/`return` (recursion), and the
builtins `print len range str int float abs sum bool min max`.

**Not supported** (it is *not* CPython): modules/`import`, classes, exceptions,
closures, dicts, tuples, slices, keyword args, generators, or the standard
library. Real CPython can't run here because the kernel has no libc or POSIX
filesystem to host it; pylite gives the "write and run Python in the OS"
experience without that dependency.

```python
def fib(n):
    if n < 2:
        return n
    return fib(n - 1) + fib(n - 2)

print([fib(i) for i in range(10)])   # [0, 1, 1, 2, 3, 5, 8, 13, 21, 34]
print("sum 1..100 =", sum(range(101)))
```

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

## Screenshot gallery

A tour of the features added since the screenshots above.

![Virtual desktops](screenshots/workspaces.png)

> Three virtual desktops, each with its own windows; the taskbar `[1][2][3]`
> switches between them.

![Send window to workspace](screenshots/send-to-workspace.png)

> **Alt+1/2/3** sends the focused window to that desktop (and follows it there).

![Corner-snap quarter tiling](screenshots/corner-snap.png)

> Dragging a window into a corner tiles it to that quarter of the screen.

![Alt+Tab window switching](screenshots/alt-tab.png)

> Holding **Alt** and pressing **Tab** cycles focus through the open windows.

![Taskbar clock popup](screenshots/clock-popup.png)

> Clicking the taskbar clock opens a popup with the big time, weekday, date, and
> a mini month calendar with today highlighted.

![Idle starfield screensaver](screenshots/screensaver.png)

> After 15 s of no input, a starfield screensaver takes over; any key or click
> wakes it.

![Right-click desktop context menu](screenshots/context-menu.png)

> Right-clicking the wallpaper opens a context menu of quick-launch apps plus
> "Start screensaver".

![Start-menu search](screenshots/start-search.png)

> Typing in the Start menu filters the app list; **Enter** launches the top
> match, **Esc** closes.

![Clickable desktop icons](screenshots/desktop-icons.png)

> Clickable icons on the wallpaper launch Terminal, Files, Browser, Notes,
> Python, Calculator, Paint, and Settings.

![Mandelbrot viewer with a toast notification](screenshots/mandelbrot-toast.png)

> The zoomable **Mandelbrot** explorer, with a transient toast notification in
> the top-right corner.

![Analog clock](screenshots/analog-clock.png)

> The **Analog** clock app draws hour/minute/second hands from the hardware RTC.

![Unit converter](screenshots/converter.png)

> The **Converter** app converts Length, Temperature, and Weight units.

![Drag-and-drop file move](screenshots/drag-drop.png)

> Dragging a file onto a folder (or `[..]`) in **Files** moves it; the change
> persists to disk.

![File operations in Files](screenshots/file-ops.png)

> **+D** new folder, **+F** new file, **Del** delete selected — auto-named and
> persisted.

![Opening a file from Files](screenshots/file-open.png)

> Clicking a file in **Files** opens it in the matching app, loaded with that
> file.

## Status / roadmap

Implemented: boot, framebuffer GUI, keyboard + mouse, a compositor/WM with
move/minimize/maximize, full edge + corner snapping, Alt+Tab, and 3 virtual
desktops (send-to-workspace) + a searchable Start menu + themes + desktop
icons + context menu + clock popup + screensaver + toasts, a shell terminal,
29 apps, a Python-subset interpreter, a real TCP/IP stack + web browser (text +
host-rendered image mode), a real-time clock, PC-speaker sound, an ATA disk
driver with **persistent** files + settings, and a kernel heap.
Intentionally **not** implemented (natural next steps): a preemptive scheduler
and userland processes, a structured **on-disk filesystem** (persistence is
currently a flat serialized blob), **native in-kernel TLS** (HTTPS relies on a
host proxy / libcurl), paging-backed allocation, ELF loading, and a syscall ABI.

## License

Project code is provided as-is for educational use. The bundled bootloader in
`third_party/limine/` is licensed separately (see its `LICENSE`).
