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
    -cdrom "$dir/test.iso" -serial "file:$dir/serial" \
    -d int -D "$dir/interrupts" >"$dir/qemu" 2>&1 &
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

failed=0
check() { # Description, whether it worked (0 means yes)
    if [ "$2" -eq 0 ]; then printf 'ok    %s\n' "$1"; else printf 'FAIL  %s\n' "$1"; failed=1; fi
}

result=0
grep -q '\[panic\].* page fault (CPU exception 14), error code 0x2' "$dir/serial" || result=1
check "a bad pointer is reported by name" "$result"
result=0
grep -q '\[panic\].* the kernel tried to write to 0xbad000, but it is not mapped' "$dir/serial" || result=1
check "the page fault is explained" "$result"

# QEMU logged the registers too. Turn both lists into lines like "rax 0123".
tr -d '\r' <"$dir/serial" | grep -Eo '\br[a-z0-9]{1,2} +[0-9a-f]{16}\b' |
    tr -s ' ' | sort >"$dir/reported"
awk '/ v=0e /{ block = "" } { block = block "\n" $0 } END { print block }' "$dir/interrupts" |
    grep -Eo '\bR[A-Z0-9]{1,2} *=[0-9a-f]{16}\b' | grep -v '^RIP' |
    tr -d ' ' | tr '=' ' ' | sed 's/^R\([A-Z]*\)/r\L\1/' | sort >"$dir/actual"
result=0
[ "$(wc -l <"$dir/actual")" -eq 16 ] && cmp -s "$dir/reported" "$dir/actual" || result=1
check "all 16 registers are reported correctly" "$result"

if [ "$failed" -ne 0 ]; then
    tail -n 14 "$dir/qemu" "$dir/serial" "$dir/actual" 2>/dev/null || :
fi
exit "$failed"
