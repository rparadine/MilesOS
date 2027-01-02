# MilesOS build 
#
# Run `make help` for a summary.
#
# The required build uses only make, POSIX sh, C, GCC, binutils and NASM,
# because each of those has to run on MilesOS itself one day (I hope).

CONFIG  ?= debug
CROSS   ?= $(HOME)/opt/cross/bin/x86_64-elf-
NASM    ?= nasm
XORRISO ?= xorriso
QEMU    ?= qemu-system-x86_64
GDB     ?= gdb
HOSTCC  ?= cc
MEM     ?= 2G
CPUS    ?= 4
BOOT    ?= cd
QEMU_EXTRA ?=

ifeq ($(filter $(CONFIG),debug release),)
$(error CONFIG must be debug or release, not "$(CONFIG)")
endif

ifeq ($(filter $(BOOT),cd usb),)
$(error BOOT must be cd or usb, not "$(BOOT)")
endif

OUT    := build/$(CONFIG)
KERNEL := $(OUT)/kernel.elf
ISO    := $(OUT)/milesos.iso
LIMINE := third_party/limine
TERMINUS := third_party/terminus


# Kernel flags

# The C dialect. Set explicitly, because recent GCC defaults to C23.
KCFLAGS := -std=gnu17
# No C library underneath us.
KCFLAGS += -ffreestanding
# The kernel is linked at a fixed address in the top 2 GiB.
KCFLAGS += -fno-pic -fno-pie -mcmodel=kernel
# Interrupts would overwrite data kept below the stack pointer.
KCFLAGS += -mno-red-zone
# SSE and x87 registers belong to user programs, so never touch them.
KCFLAGS += -mgeneral-regs-only
# Keep frame pointers so panics can print a backtrace.
KCFLAGS += -fno-omit-frame-pointer
# Needs a per-thread canary first. Remove this flag once that exists.
KCFLAGS += -fno-stack-protector
KCFLAGS += -Wall -Wextra -Wshadow -Wvla -Wundef -Wstrict-prototypes
KCFLAGS += -O2 -g
KCFLAGS += -Ikernel/include -isystem $(LIMINE)

# Debug builds turn on asserts, memory poisoning and lock checks.
ifeq ($(CONFIG),debug)
KCFLAGS += -DCONFIG_DEBUG=1
else
KCFLAGS += -DCONFIG_DEBUG=0
endif

KASFLAGS := -f elf64 -g -F dwarf -w+all

# -mno-red-zone also selects the matching copy of libgcc.
LDSCRIPT := kernel/arch/x86_64/kernel.ld
KLDFLAGS := -nostdlib -static -mno-red-zone -T $(LDSCRIPT)
KLDFLAGS += -Wl,-z,max-page-size=0x1000 -Wl,--build-id=none -Wl,--fatal-warnings
# This compiler does not mark object files as needing no executable stack.
KLDFLAGS += -Wl,-z,noexecstack

KSRC := $(sort $(shell find kernel -name '*.c' -o -name '*.asm'))
KOBJ := $(KSRC:%=$(OUT)/obj/%.o)


# Build

.PHONY: all iso run run-uefi debug debug-uefi gdb test test-toolchain test-kernel test-library test-boot test-cpu test-fault addr2line clean help
.DELETE_ON_ERROR:

all: $(KERNEL)

iso: $(ISO)

$(OUT)/obj/%.c.o: %.c Makefile
	@mkdir -p $(@D)
	$(CROSS)gcc $(KCFLAGS) -MMD -MP -c $< -o $@

$(OUT)/obj/%.asm.o: %.asm Makefile
	@mkdir -p $(@D)
	$(NASM) $(KASFLAGS) -MD $(@:.o=.d) -MP -o $@ $<

# Keep GCC from turning strlen into a call to itself.
$(OUT)/obj/kernel/core/string.c.o: KCFLAGS += -fno-tree-loop-distribute-patterns

# The kernel contains a list of its own functions, to name them in error reports.
# That takes two links: one to find out where they end up, and one to add the
# list. It goes after the code, so adding it does not move any function. The
# last step makes sure of that.
SYMBOLS_TOOL := build/tools/symbols
SYMBOLS := $(OUT)/symbols.c
NO_SYMBOLS := $(OUT)/no-symbols.c
SYMBOLS_OBJ := $(SYMBOLS:%=$(OUT)/obj/%.o)
NO_SYMBOLS_OBJ := $(NO_SYMBOLS:%=$(OUT)/obj/%.o)
FIRST_LINK := $(OUT)/kernel-no-symbols.elf

$(SYMBOLS_TOOL): tools/symbols.c
	@mkdir -p $(@D)
	$(HOSTCC) -std=c99 -Wall -Wextra -O2 $< -o $@

$(NO_SYMBOLS): $(SYMBOLS_TOOL)
	@mkdir -p $(@D)
	$(SYMBOLS_TOOL) >$@

$(FIRST_LINK): $(KOBJ) $(NO_SYMBOLS_OBJ) $(LDSCRIPT)
	$(CROSS)gcc $(KLDFLAGS) $(KOBJ) $(NO_SYMBOLS_OBJ) -lgcc -o $@

$(SYMBOLS): $(FIRST_LINK) $(SYMBOLS_TOOL)
	$(SYMBOLS_TOOL) $< >$@

$(KERNEL): $(KOBJ) $(SYMBOLS_OBJ) $(LDSCRIPT)
	$(CROSS)gcc $(KLDFLAGS) -Wl,-Map=$(OUT)/kernel.map $(KOBJ) $(SYMBOLS_OBJ) -lgcc -o $@
	$(SYMBOLS_TOOL) $@ | cmp - $(SYMBOLS)

# Limine's own tool, which makes the image bootable from USB on BIOS machines.
LIMINE_TOOL := build/tools/limine

$(LIMINE_TOOL): $(LIMINE)/limine.c $(LIMINE)/limine-bios-hdd.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c99 -O2 $< -o $@

# One image for BIOS and UEFI, from a CD or copied as it is onto a USB stick.
$(ISO): $(KERNEL) boot/limine.conf $(wildcard $(LIMINE)/*) $(LIMINE_TOOL) LICENSE $(TERMINUS)/LICENSE Makefile
	@rm -rf $(OUT)/iso
	@mkdir -p $(OUT)/iso/boot/limine $(OUT)/iso/EFI/BOOT $(OUT)/iso/licenses
	cp $(KERNEL) $(OUT)/iso/boot/kernel.elf
	cp boot/limine.conf $(LIMINE)/limine-bios.sys $(LIMINE)/limine-bios-cd.bin \
	   $(LIMINE)/limine-uefi-cd.bin $(OUT)/iso/boot/limine/
	cp $(LIMINE)/BOOTX64.EFI $(OUT)/iso/EFI/BOOT/
	cp LICENSE $(OUT)/iso/licenses/milesos.txt
	cp $(LIMINE)/LICENSE $(OUT)/iso/licenses/limine.txt
	cp $(LIMINE)/3RDPARTY.md $(OUT)/iso/licenses/limine-3rdparty.md
	cp $(TERMINUS)/LICENSE $(OUT)/iso/licenses/terminus-font.txt
	$(XORRISO) -as mkisofs -quiet -R -r -J -V MILESOS \
	    -b boot/limine/limine-bios-cd.bin -no-emul-boot -boot-load-size 4 -boot-info-table \
	    --efi-boot boot/limine/limine-uefi-cd.bin -efi-boot-part --efi-boot-image \
	    --protective-msdos-label $(OUT)/iso -o $@
	$(LIMINE_TOOL) bios-install $@

-include $(KOBJ:.o=.d) $(SYMBOLS_OBJ:.o=.d) $(NO_SYMBOLS_OBJ:.o=.d)


# Run and debug

# Use KVM when this account may open it. Otherwise emulate, which is slower.
ifeq ($(shell test -w /dev/kvm && echo yes),yes)
ACCEL ?= -accel kvm -cpu host
else
ACCEL ?= -accel tcg -cpu max
endif

# How the machine sees the image. It is never written to.
ifeq ($(BOOT),usb)
BOOT_FLAGS := -drive if=none,id=stick,format=raw,readonly=on,file=$(ISO) \
              -device qemu-xhci -device usb-storage,drive=stick
else
BOOT_FLAGS := -cdrom $(ISO)
endif

# No network card until there is a driver for one, or the firmware tries to boot from it.
QEMU_FLAGS := -M q35 -m $(MEM) -smp $(CPUS) $(BOOT_FLAGS) -serial mon:stdio -no-reboot -nic none

OVMF_CODE ?= /usr/share/OVMF/OVMF_CODE_4M.fd
OVMF_VARS ?= /usr/share/OVMF/OVMF_VARS_4M.fd
UEFI_VARS := build/ovmf-vars.fd
UEFI_FLAGS := -drive if=pflash,format=raw,readonly=on,file=$(OVMF_CODE) \
              -drive if=pflash,format=raw,file=$(UEFI_VARS)

# Start paused, wait for GDB on this machine only, and log every interrupt.
# Interrupt logging needs emulation, so KVM is not used here.
DEBUG_FLAGS := -accel tcg -cpu max -S -gdb tcp:127.0.0.1:1234 -no-shutdown \
               -d int,cpu_reset -D build/qemu.log

# UEFI firmware writes its settings here, so give it a fresh copy for every run.
# It remembers old boot devices, and can end up starting its own shell instead.
.PHONY: $(UEFI_VARS)
$(UEFI_VARS):
	@mkdir -p $(@D)
	cp $(OVMF_VARS) $@

run: $(ISO)
	@echo 'QEMU: press Ctrl+A then X to quit, Ctrl+A then C for the monitor.'
	$(QEMU) $(QEMU_FLAGS) $(ACCEL) $(QEMU_EXTRA)

run-uefi: $(ISO) $(UEFI_VARS)
	@echo 'QEMU: press Ctrl+A then X to quit, Ctrl+A then C for the monitor.'
	$(QEMU) $(QEMU_FLAGS) $(ACCEL) $(UEFI_FLAGS) $(QEMU_EXTRA)

debug: $(ISO)
	@echo 'QEMU is paused. Run "make gdb" in another terminal.'
	$(QEMU) $(QEMU_FLAGS) $(DEBUG_FLAGS) $(QEMU_EXTRA)

debug-uefi: $(ISO) $(UEFI_VARS)
	@echo 'QEMU is paused. Run "make gdb" in another terminal.'
	$(QEMU) $(QEMU_FLAGS) $(DEBUG_FLAGS) $(UEFI_FLAGS) $(QEMU_EXTRA)

gdb: $(KERNEL)
	$(GDB) -x tools/debug.gdb $(KERNEL)

# Does not build the kernel, because the addresses only fit the one that failed.
addr2line:
	@if [ -f $(KERNEL) ] && ! $(MAKE) -q $(KERNEL) CONFIG=$(CONFIG) >/dev/null 2>&1; then \
	    echo 'Warning: the source has changed since this kernel was built, so lines may be off.' >&2; \
	fi
	@CROSS=$(CROSS) sh tools/addr2line.sh $(KERNEL) $(ADDR)


# Test and clean

test: test-toolchain test-kernel test-library test-boot test-cpu test-fault

test-toolchain:
	@CROSS=$(CROSS) sh tests/toolchain.sh

test-kernel: $(KERNEL)
	@CROSS=$(CROSS) sh tests/kernel-elf.sh $(KERNEL)

# Runs the kernel's own compiled code inside a normal Linux program. The k_
# prefix keeps its functions apart from the C library's.
LIBRARY_OBJ := $(addprefix $(OUT)/obj/kernel/,core/string.c.o core/format.c.o core/log.c.o \
                 core/panic.c.o core/backtrace.c.o core/symbols.c.o \
                 core/console.c.o drivers/video/framebuffer.c.o drivers/video/font.asm.o \
                 arch/x86_64/interrupt.c.o arch/x86_64/interrupt.asm.o arch/x86_64/memory.asm.o \
                 arch/x86_64/cpu_features.c.o drivers/acpi/acpi.c.o \
                 drivers/acpi/madt.c.o)
LIBRARY_TESTS := $(sort $(wildcard tests/host/*.c))

$(OUT)/tests/library: $(LIBRARY_TESTS) tests/host/test.h $(wildcard kernel/include/*.h) $(LIBRARY_OBJ)
	@mkdir -p $(@D)
	$(CROSS)ld -r $(LIBRARY_OBJ) -o $(OUT)/tests/kernel.o
	$(CROSS)objcopy --prefix-symbols=k_ $(OUT)/tests/kernel.o
	$(HOSTCC) -std=gnu17 -Wall -Wextra -O2 -g -DCONFIG_DEBUG=$(if $(filter debug,$(CONFIG)),1,0) -no-pie -z noexecstack \
	    $(LIBRARY_TESTS) $(OUT)/tests/kernel.o -o $@

test-library: $(OUT)/tests/library
	@$<

# Starts the image in QEMU in every way it is meant to boot.
test-boot: $(ISO)
	@QEMU=$(QEMU) OVMF_CODE=$(OVMF_CODE) OVMF_VARS=$(OVMF_VARS) sh tests/boot.sh $(ISO)

# Asks QEMU what the CPU looks like once the kernel has started.
test-cpu: $(ISO) $(KERNEL)
	@CROSS=$(CROSS) QEMU=$(QEMU) sh tests/cpu-state.sh $(ISO) $(KERNEL)

# Makes the kernel fail on purpose.
test-fault: $(ISO)
	@CROSS=$(CROSS) QEMU=$(QEMU) XORRISO=$(XORRISO) sh tests/fault.sh $(OUT)/iso

clean:
	rm -rf build

help:
	@echo 'make              build the kernel'
	@echo 'make iso          build the disk image'
	@echo 'make run          boot it in QEMU with BIOS firmware'
	@echo 'make run-uefi     boot it in QEMU with UEFI firmware'
	@echo 'make debug        boot paused, waiting for a debugger (also debug-uefi)'
	@echo 'make gdb          connect GDB to a paused QEMU'
	@echo 'make addr2line    find the source line for ADDR=0x... from an error screen'
	@echo 'make test         run the automated checks'
	@echo 'make clean        delete everything that was built'
	@echo
	@echo 'Settings: CONFIG=debug|release  BOOT=cd|usb  MEM=2G  CPUS=4  QEMU_EXTRA="..."'
