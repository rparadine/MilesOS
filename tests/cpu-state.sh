#!/bin/sh
# File: cpu-state.sh
# Description: Boot the image in QEMU and check that the CPU is set up the way we meant.
# Usage: CROSS=/path/to/x86_64-elf- tests/cpu-state.sh milesos.iso kernel.elf
#
# Future features:
#   - Check the interrupt table
#   - Check that memory protection features are turned on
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

"${CROSS}nm" -S "$elf" >"$dir/symbols"
address() { awk -v name="$1" '$4 == name { print $1 }' "$dir/symbols"; }
gdt=$(address gdt)
task_state=$(address task_state)

# The end of each fault stack, where the CPU has to start using it. The top half
# of a kernel address is always the same, and sh cannot calculate with all of it.
stacks=$(address fault_stacks)
stacks_size=$(awk '$4 == "fault_stacks" { print $2 }' "$dir/symbols")
stack_end() { printf '0xffffffff%08x' $((0x${stacks#ffffffff} + 0x$stacks_size / 3 * $1)); }

# Wait for the kernel to finish, then ask QEMU for the registers and the table.
{
    waited=0
    while [ "$waited" -lt "$limit" ]; do
        if grep -q 'nothing left to do' "$dir/serial" 2>/dev/null; then break; fi
        sleep 1
        waited=$((waited + 1))
    done
    echo 'info registers'
    echo "x /7gx 0x$gdt"
    # The stacks start 0x24 bytes into the task state segment.
    echo "x /3gx 0x$task_state+0x24"
    echo "x /1hx 0x$task_state+0x66"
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
expect "double fault and NMI have their own stacks" ": $(stack_end 1) $(stack_end 2)"
expect "machine check has its own stack" ": $(stack_end 3)"
expect "user programs may not use any I/O port" ': 0x0068'

if [ "$failed" -ne 0 ]; then
    grep -E '^([CDS]S |GDT|TR )|^[0-9a-f]+: ' "$dir/state" || tail -n 5 "$dir/state"
fi
exit "$failed"
