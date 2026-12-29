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

gdt=$("${CROSS}nm" "$elf" | awk '$3 == "gdt" { print $1 }')

# Wait for the kernel to finish, then ask QEMU for the registers and the table.
{
    waited=0
    while [ "$waited" -lt "$limit" ]; do
        if grep -q 'nothing left to do' "$dir/serial" 2>/dev/null; then break; fi
        sleep 1
        waited=$((waited + 1))
    done
    echo 'info registers'
    echo "x /5gx 0x$gdt"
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

expect "CPU uses our segment table" "^GDT= *$gdt 00000027"
expect "kernel runs in the kernel code segment" '^CS =0008 .* DPL=0 CS64'
expect "stack is in the kernel data segment" '^SS =0010 .* DPL=0 DS'
expect "data is in the kernel data segment" '^DS =0010 .* DPL=0 DS'
# The rest cannot be seen in use until there are user programs.
expect "first entry is empty, then kernel code" ': 0x0000000000000000 0x00209b0000000000'
expect "kernel data, then user data" ': 0x0000930000000000 0x0000f30000000000'
expect "user code comes last" ': 0x0020fb0000000000'

if [ "$failed" -ne 0 ]; then
    grep -E '^([CDS]S |GDT)|^[0-9a-f]+: ' "$dir/state" || tail -n 5 "$dir/state"
fi
exit "$failed"
