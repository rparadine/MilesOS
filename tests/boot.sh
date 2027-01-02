#!/bin/sh
# File: boot.sh
# Description: Boot the image in QEMU from CD and USB, with BIOS and UEFI firmware.
# Usage: tests/boot.sh milesos.iso
#
# Future features:
#   - Run the kernel's own tests inside QEMU
#   - Boot with different amounts of memory and numbers of CPU cores

# Exit if a command fails or this script references an unset variable.
set -eu

QEMU=${QEMU:-qemu-system-x86_64}
OVMF_CODE=${OVMF_CODE:-/usr/share/OVMF/OVMF_CODE_4M.fd}
OVMF_VARS=${OVMF_VARS:-/usr/share/OVMF/OVMF_VARS_4M.fd}
iso=$1
limit=90 # Seconds to wait before giving up.
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT

boot() { # Name, then extra QEMU options
    name=$1
    shift
    "$QEMU" -M q35 -m 512M -smp 2,maxcpus=4 -accel tcg -cpu max -display none -monitor none -no-reboot \
        -nic none -serial "file:$dir/$name.serial" "$@" >"$dir/$name.qemu" 2>&1 &
    pid=$!
    waited=0
    result=FAIL
    while [ "$waited" -lt "$limit" ]; do
        if grep -q 'nothing left to do' "$dir/$name.serial" 2>/dev/null; then
            result='ok  '
            break
        fi
        # QEMU quits by itself if the machine crashes, because of -no-reboot.
        kill -0 "$pid" 2>/dev/null || break
        sleep 1
        waited=$((waited + 1))
    done
    kill "$pid" 2>/dev/null || :
    wait "$pid" 2>/dev/null || :

    printf '%s  boots from %s\n' "$result" "$name"
    # BIOS and UEFI have different ACPI tables, in different places.
    if [ "$result" != FAIL ]; then
        if ! grep -q 'found [1-9][0-9]* ACPI tables' "$dir/$name.serial" ||
            grep '\[warn\].*ACPI' "$dir/$name.serial"; then
            result=FAIL
        fi
        printf '%s  finds the ACPI tables from %s\n' "$result" "$name"
        # This PC has two cores, and room for two more that are not there.
        grep -q 'ACPI lists 2 CPU cores and 1 I/O APICs' "$dir/$name.serial" || result=FAIL
        printf '%s  finds the CPU cores and interrupt controller from %s\n' "$result" "$name"
    fi
    if [ "$result" = FAIL ]; then
        tail -n 5 "$dir/$name.qemu" "$dir/$name.serial" 2>/dev/null || :
        touch "$dir/failed"
    fi
}

cd="-cdrom $iso"
usb="-drive if=none,id=stick,format=raw,readonly=on,file=$iso
     -device qemu-xhci -device usb-storage,drive=stick"
uefi="-drive if=pflash,format=raw,readonly=on,file=$OVMF_CODE -drive if=pflash,format=raw,file=$dir"
cp "$OVMF_VARS" "$dir/cd.vars"
cp "$OVMF_VARS" "$dir/usb.vars"

# The options are split into words on purpose. All four run at the same time.
# shellcheck disable=SC2086
{
    boot cd-bios $cd &
    boot usb-bios $usb &
    boot cd-uefi $cd $uefi/cd.vars &
    boot usb-uefi $usb $uefi/usb.vars &
}
wait

[ ! -e "$dir/failed" ]
