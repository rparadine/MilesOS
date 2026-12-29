# Loaded by `make gdb`. Connects to a QEMU started with `make debug`.
set architecture i386:x86-64
set disassembly-flavor intel
set pagination off
target remote 127.0.0.1:1234

# A hardware breakpoint, because the kernel is not in memory yet.
hbreak kmain
hbreak panic_at
echo \nPaused before the firmware starts. Type "continue" to run to kmain. Panics stop here too.\n
