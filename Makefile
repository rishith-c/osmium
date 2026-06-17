# Osmium OS build system.
#   make run         build the bootable ISO and launch QEMU (the real OS)
#   make iso         build osmium.iso only
#   make kernel      build the kernel ELF only
#   make hosted      build the SDL2 desktop demo (macOS/Linux)
#   make run-hosted  build + run the SDL2 demo
#   make shot        render a headless screenshot (build/osmium.bmp)
#   make clean

BUILD       := build
ISO         := osmium.iso
KERNEL      := $(BUILD)/osmium.elf
LIMINE_DIR  := third_party/limine

CC          := clang
LD          := ld.lld

INCLUDES := -Isrc/include -Isrc/gui -Isrc/terminal -Isrc/apps -Isrc/drivers \
            -Isrc/kernel -Isrc/net -I$(LIMINE_DIR)

# Platform-independent core (shared by both targets).
CORE_SRC := src/gui/gfx.c src/gui/window.c src/gui/compositor.c src/gui/desktop.c \
            src/gui/theme.c \
            src/terminal/terminal.c src/terminal/donut.c \
            src/apps/vfs.c src/apps/filemanager.c src/apps/settings.c \
            src/apps/editor.c src/apps/pylite.c src/apps/notes.c \
            src/apps/pyapp.c src/apps/calculator.c src/apps/browser.c \
            src/apps/clockapp.c src/apps/sysmon.c src/apps/paint.c \
            src/apps/minesweeper.c src/apps/calendar.c src/apps/game2048.c \
            src/apps/snake.c src/apps/tetris.c src/apps/life.c src/apps/clipboard.c \
            src/apps/pong.c src/apps/taskman.c src/apps/stopwatch.c src/apps/reversi.c \
            src/apps/connect4.c src/apps/persist.c src/apps/piano.c src/apps/breakout.c src/apps/memory.c src/apps/sudoku.c src/apps/tictactoe.c src/apps/mandelbrot.c src/apps/analogclock.c src/apps/converter.c

# Kernel-only sources.
KSRC := src/platform/baremetal/boot.c src/kernel/klib.c src/kernel/kheap.c \
        src/kernel/gdt.c src/kernel/idt.c src/kernel/pic.c src/kernel/pit.c \
        src/kernel/pci.c src/kernel/vmm.c src/drivers/serial.c \
        src/drivers/keyboard.c src/drivers/mouse.c src/drivers/rtc.c \
        src/drivers/e1000.c src/drivers/ata.c src/drivers/storage_ata.c src/drivers/pcspeaker.c \
        src/net/netstack.c
KASM := src/kernel/isr_stubs.S

KOBJ := $(addprefix $(BUILD)/, $(CORE_SRC:.c=.o) $(KSRC:.c=.o) $(KASM:.S=.o))

KCFLAGS := --target=x86_64-elf -ffreestanding -fno-stack-protector -fno-stack-check \
           -fno-pic -mno-red-zone -mcmodel=kernel -m64 -march=x86-64 \
           -std=c11 -Wall -Wextra -O2 $(INCLUDES)

# Files that run in IRQ context: forbid SSE/MMX so handlers never clobber XMM
# (the asm stubs only save general-purpose registers).
$(BUILD)/src/kernel/idt.o $(BUILD)/src/kernel/pit.o \
$(BUILD)/src/drivers/keyboard.o $(BUILD)/src/drivers/mouse.o: KCFLAGS += -mgeneral-regs-only

# ---- hosted (SDL2) ----
HOSTED  := $(BUILD)/osmium-hosted
SHOT    := $(BUILD)/osmium-shot
HCFLAGS := -std=c11 -Wall -Wextra -O2 -Isrc/include -Isrc/gui -Isrc/terminal -Isrc/apps

.PHONY: all kernel iso run hosted run-hosted shot clean

all: $(ISO)

# ---------------- kernel ----------------
kernel: $(KERNEL)

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(KCFLAGS) -c $< -o $@

$(BUILD)/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) --target=x86_64-elf -c $< -o $@

$(KERNEL): $(KOBJ) linker.ld
	$(LD) -nostdlib -static -z max-page-size=0x1000 -T linker.ld -o $@ $(KOBJ)

# ---------------- ISO -------------------
$(LIMINE_DIR)/limine:
	$(MAKE) -C $(LIMINE_DIR)

iso: $(ISO)

$(ISO): $(KERNEL) limine.conf $(LIMINE_DIR)/limine
	rm -rf $(BUILD)/iso_root
	mkdir -p $(BUILD)/iso_root/boot/limine $(BUILD)/iso_root/EFI/BOOT
	cp $(KERNEL) $(BUILD)/iso_root/boot/osmium.elf
	cp limine.conf $(BUILD)/iso_root/boot/limine/limine.conf
	cp $(LIMINE_DIR)/limine-bios.sys $(LIMINE_DIR)/limine-bios-cd.bin \
	   $(LIMINE_DIR)/limine-uefi-cd.bin $(BUILD)/iso_root/boot/limine/
	cp $(LIMINE_DIR)/BOOTX64.EFI   $(BUILD)/iso_root/EFI/BOOT/
	cp $(LIMINE_DIR)/BOOTIA32.EFI  $(BUILD)/iso_root/EFI/BOOT/
	xorriso -as mkisofs -R -r -J \
	  -b boot/limine/limine-bios-cd.bin \
	  -no-emul-boot -boot-load-size 4 -boot-info-table \
	  --efi-boot boot/limine/limine-uefi-cd.bin \
	  -efi-boot-part --efi-boot-image --protective-msdos-label \
	  $(BUILD)/iso_root -o $(ISO)
	$(LIMINE_DIR)/limine bios-install $(ISO)

DISK := osmium-disk.img
QEMU_FLAGS := -machine pc,pcspk-audiodev=snd -m 512M -cdrom $(ISO) -boot d -serial stdio \
              -rtc base=localtime -audiodev coreaudio,id=snd \
              -netdev user,id=n0 -device e1000,netdev=n0 \
              -drive file=$(DISK),format=raw,if=ide,index=0

$(DISK):
	qemu-img create -f raw $(DISK) 16M

PROXY_PY := $(shell [ -x .venv/bin/python ] && echo .venv/bin/python || echo python3)

run: $(ISO) $(DISK)
	@echo "starting browser proxy ($(PROXY_PY): https text + Chromium image render)..."
	@$(PROXY_PY) tools/osmium-proxy.py & echo $$! > /tmp/osmium-proxy.pid; sleep 0.3
	-qemu-system-x86_64 $(QEMU_FLAGS)
	@kill `cat /tmp/osmium-proxy.pid` 2>/dev/null; rm -f /tmp/osmium-proxy.pid; echo "proxy stopped"

# ---------------- hosted ----------------
hosted: $(HOSTED)

$(HOSTED): $(CORE_SRC) src/platform/hosted/main.c src/platform/hosted/net_hosted.c src/platform/hosted/storage_hosted.c src/platform/hosted/sound_hosted.c
	@mkdir -p $(BUILD)
	$(CC) $(HCFLAGS) `pkg-config --cflags sdl2` $^ `pkg-config --libs sdl2` -lcurl -o $@

run-hosted: hosted
	./$(HOSTED)

shot: $(SHOT)
	./$(SHOT) $(BUILD)/osmium.bmp

$(SHOT): $(CORE_SRC) src/platform/hosted/shot.c src/platform/hosted/net_hosted.c src/platform/hosted/storage_hosted.c src/platform/hosted/sound_hosted.c
	@mkdir -p $(BUILD)
	$(CC) $(HCFLAGS) $^ -lcurl -o $@

clean:
	rm -rf $(BUILD) $(ISO)
	-$(MAKE) -C $(LIMINE_DIR) clean
