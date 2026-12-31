#!/bin/sh
# File: cpu-state.sh
# Description: Boot the image in QEMU and check that the CPU is set up the way we meant.
# Usage: CROSS=/path/to/x86_64-elf- tests/cpu-state.sh milesos.iso kernel.elf
#
# Future features:
#   - Check that a non-maskable interrupt is caught
#   - Check every CPU core

# Exit if a command fails or this script references an unset variable.
set -eu

CROSS=${CROSS:-$HOME/opt/cross/bin/x86_64-elf-}
QEMU=${QEMU:-qemu-system-x86_64}
iso=$1
elf=$2
limit=90 # Seconds to wait before giving up.
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
failed=0

# Let the compiler work out where things are inside struct cpu, by making arrays
# of those sizes. Then nothing here has to change when the struct does.
"${CROSS}gcc" -std=gnu17 -ffreestanding -Ikernel/include -xc -c -o "$dir/offsets.o" - <<'END'
#include "cpu.h"
#include <stddef.h>
char offset_gdt[offsetof(struct cpu, gdt)];
char offset_task_state[offsetof(struct cpu, task_state)];
char offset_fault_stacks[offsetof(struct cpu, fault_stacks)];
char stack_size[FAULT_STACK_SIZE];
END
"${CROSS}nm" -S "$dir/offsets.o" >"$dir/sizes"
size_of() { awk -v name="$1" '$4 == name { print "0x" $2 }' "$dir/sizes"; }

# The top half of a kernel address is always the same, and sh cannot calculate
# with all of it.
cpu=$("${CROSS}nm" "$elf" | awk '$3 == "first_cpu" { print $1 }')
address() { printf 'ffffffff%08x' $((0x${cpu#ffffffff} + $1)); }
gdt=$(address "$(size_of offset_gdt)")
task_state=$(address "$(size_of offset_task_state)")
interrupts=$("${CROSS}nm" "$elf" | awk '$3 == "interrupt_table" { print $1 }')
# The end of each fault stack, where the CPU has to start using it.
stack_end() { address "$(size_of offset_fault_stacks) + $(size_of stack_size) * $1"; }

# Wait for the kernel to finish, then ask QEMU for the registers and the tables.
{
    waited=0
    while [ "$waited" -lt "$limit" ]; do
        if grep -q 'nothing left to do' "$dir/serial" 2>/dev/null; then break; fi
        sleep 1
        waited=$((waited + 1))
    done
    echo 'info registers'
    echo "x /1gx 0x$cpu"
    echo "x /7gx 0x$gdt"
    # The stacks start 0x24 bytes into the task state segment.
    echo "x /3gx 0x$task_state+0x24"
    echo "x /1hx 0x$task_state+0x66"
    # NMI, double fault, machine check, and one without its own stack: 16 bytes each.
    for vector in 2 8 18 14; do echo "x /1gx 0x$interrupts+$((vector * 16))"; done
    echo 'quit'
} | "$QEMU" -M q35 -m 512M -accel tcg -cpu max -display none -no-reboot -nic none \
    -cdrom "$iso" -serial "file:$dir/serial" -monitor stdio >"$dir/state" 2>&1 || :

expect() { # Description, pattern
    if grep -Eq -- "$2" "$dir/state"; then
        printf 'ok    %s\n' "$1"
    else
        printf 'FAIL  %s\n' "$1"
        failed=1
    fi
}

expect "GS points to this CPU's data" "^GS =0000 $cpu "
expect "this CPU's data starts with its own address" "^$cpu: 0x$cpu"
expect "CPU uses our segment table" "^GDT= *$gdt 00000037"
expect "kernel runs in the kernel code segment" '^CS =0008 .* DPL=0 CS64'
expect "stack is in the kernel data segment" '^SS =0010 .* DPL=0 DS'
expect "data is in the kernel data segment" '^DS =0010 .* DPL=0 DS'
# The rest cannot be seen in use until there are user programs.
expect "first entry is empty, then kernel code" ': 0x0000000000000000 0x00209b0000000000'
expect "kernel data, then user data" ': 0x0000930000000000 0x0000f30000000000'
expect "user code comes last" ': 0x0020fb0000000000'
expect "CPU uses the task state segment" "^TR =0028 $task_state 00000067 .* DPL=0 TSS64"
# The CPU sets this mark itself, by changing 0x89 into 0x8b.
expect "CPU marked the task state segment as in use" ': 0x0020fb0000000000 0x[0-9a-f]{2}008b'
expect "double fault and NMI have their own stacks" ": 0x$(stack_end 1) 0x$(stack_end 2)"
expect "machine check has its own stack" ": 0x$(stack_end 3)"
expect "user programs may not use any I/O port" ': 0x0068'
expect "CPU uses the interrupt table" "^IDT= *$interrupts 00000fff"
# Each entry has the stack to use right after 8e, which means that it is present.
gate() { printf '^ffffffff%08x: 0x[0-9a-f]{4}8e0%s0008' $((0x${interrupts#ffffffff} + $1 * 16)) "$2"; }
expect "NMI switches to its own stack" "$(gate 2 2)"
expect "double fault switches to its own stack" "$(gate 8 1)"
expect "machine check switches to its own stack" "$(gate 18 3)"
expect "page fault stays on the current stack" "$(gate 14 0)"

# QEMU's "max" CPU has every protection that MilesOS knows.
has_bit() { # Description, register, bit
    value=$(sed -n "s/.*\\b$2=\\([0-9a-f]*\\).*/\\1/p" "$dir/state")
    if [ $((0x${value:-0} >> $3 & 1)) -eq 1 ]; then
        printf 'ok    %s\n' "$1"
    else
        printf 'FAIL  %s\n' "$1"
        failed=1
    fi
}
has_bit "data cannot run as code (nx)" EFER 11
has_bit "the kernel cannot change read-only memory (wp)" CR0 16
has_bit "the kernel cannot run user code (smep)" CR4 20
has_bit "the kernel cannot use user memory by accident (smap)" CR4 21
has_bit "programs cannot look up kernel tables (umip)" CR4 11
has_bit "kernel pages can stay in the page cache (pge)" CR4 7

if [ "$failed" -ne 0 ]; then
    grep -E '^([CDGS]S |[GI]DT|TR |CR0|EFER)|^[0-9a-f]+: ' "$dir/state" || tail -n 5 "$dir/state"
fi
exit "$failed"
