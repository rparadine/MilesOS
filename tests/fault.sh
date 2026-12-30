#!/bin/sh
# File: fault.sh
# Description: Make the kernel use a bad pointer, and check that it reports this instead of restarting.
# Usage: tests/fault.sh folder-with-image-files
#
# Future features:
#   - Try more kinds of mistakes, such as dividing by zero

# Exit if a command fails or this script references an unset variable.
set -eu

QEMU=${QEMU:-qemu-system-x86_64}
XORRISO=${XORRISO:-xorriso}
files=$1
limit=90 # Seconds to wait before giving up.
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT

# The same files, except that the menu starts the test by itself.
cp -R "$files" "$dir/files"
cat >"$dir/files/boot/limine/limine.conf" <<'END'
timeout: 0

/Test a CPU exception
    protocol: limine
    path: boot():/boot/kernel.elf
    cmdline: verbose test-exception
END
"$XORRISO" -as mkisofs -quiet -R -b boot/limine/limine-bios-cd.bin -no-emul-boot \
    -boot-load-size 4 -boot-info-table "$dir/files" -o "$dir/test.iso" 2>"$dir/xorriso" || {
    cat "$dir/xorriso"
    exit 1
}

"$QEMU" -M q35 -m 512M -accel tcg -cpu max -display none -monitor none -no-reboot -nic none \
    -cdrom "$dir/test.iso" -serial "file:$dir/serial" >"$dir/qemu" 2>&1 &
pid=$!
waited=0
while [ "$waited" -lt "$limit" ]; do
    if grep -q 'MilesOS has stopped' "$dir/serial" 2>/dev/null; then break; fi
    # QEMU quits by itself if the machine restarts, because of -no-reboot.
    kill -0 "$pid" 2>/dev/null || break
    sleep 1
    waited=$((waited + 1))
done
kill "$pid" 2>/dev/null || :
wait "$pid" 2>/dev/null || :

# 14 is a page fault, and 2 means that the kernel tried to write.
if grep -q '\[panic\].* CPU exception 14, error code 0x2, ' "$dir/serial"; then
    echo "ok    a bad pointer is reported"
else
    echo "FAIL  a bad pointer is reported"
    tail -n 5 "$dir/qemu" "$dir/serial" 2>/dev/null || :
    exit 1
fi
