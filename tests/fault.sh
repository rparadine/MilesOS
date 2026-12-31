#!/bin/sh
# File: fault.sh
# Description: Make the kernel fail on purpose, and check that it reports this instead of restarting.
# Usage: tests/fault.sh folder-with-image-files
#
# Future features:
#   - Try more kinds of mistakes, such as dividing by zero

# Exit if a command fails or this script references an unset variable.
set -eu

CROSS=${CROSS:-$HOME/opt/cross/bin/x86_64-elf-}
QEMU=${QEMU:-qemu-system-x86_64}
XORRISO=${XORRISO:-xorriso}
files=$1
limit=90 # Seconds to wait before giving up.
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT

boot() { # Name of the folder for the results, word for the command line, CPU
    mkdir "$dir/$1"
    # The same files, except that the menu starts the test by itself.
    cp -R "$files" "$dir/$1/files"
    cat >"$dir/$1/files/boot/limine/limine.conf" <<END
timeout: 0

/Test
    protocol: limine
    path: boot():/boot/kernel.elf
    cmdline: verbose $2
END
    "$XORRISO" -as mkisofs -quiet -R -b boot/limine/limine-bios-cd.bin -no-emul-boot \
        -boot-load-size 4 -boot-info-table "$dir/$1/files" -o "$dir/$1/test.iso" \
        2>"$dir/$1/xorriso" || {
        cat "$dir/$1/xorriso"
        return
    }

    "$QEMU" -M q35 -m 512M -accel tcg -cpu "$3" -display none -monitor none -no-reboot -nic none \
        -cdrom "$dir/$1/test.iso" -serial "file:$dir/$1/serial" \
        -d int -D "$dir/$1/interrupts" >"$dir/$1/qemu" 2>&1 &
    pid=$!
    waited=0
    while [ "$waited" -lt "$limit" ]; do
        if grep -q 'MilesOS has stopped' "$dir/$1/serial" 2>/dev/null; then break; fi
        # QEMU quits by itself if the machine restarts, because of -no-reboot.
        kill -0 "$pid" 2>/dev/null || break
        sleep 1
        waited=$((waited + 1))
    done
    kill "$pid" 2>/dev/null || :
    wait "$pid" 2>/dev/null || :
}

boot exception test-exception max &
boot panic test-panic "max,smap=off,model-id=CPU without smap" &
boot unsuitable "" max,nx=off,pge=off &
wait

failed=0
check() { # Description, whether it worked (0 means yes)
    if [ "$2" -eq 0 ]; then printf 'ok    %s\n' "$1"; else printf 'FAIL  %s\n' "$1"; failed=1; fi
}

result=0
grep -q '\[panic\].* page fault (CPU exception 14), error code 0x2' "$dir/exception/serial" || result=1
check "a bad pointer is reported by name" "$result"
result=0
grep -q '\[panic\].* the kernel tried to write to 0xbad000, but it is not mapped' "$dir/exception/serial" || result=1
check "the page fault is explained" "$result"

result=0
grep -q '\[panic\].* in the code at 0x[0-9a-f]*, interrupt_test+0x' "$dir/exception/serial" || result=1
check "the function with the bad pointer is named" "$result"

# One of the CPUs lacks a feature.
result=0
grep -Eq 'CPU has:.* smap( |.?$)' "$dir/exception/serial" || result=1
grep -Eq 'CPU lacks:.* smap( |.?$)' "$dir/panic/serial" || result=1
check "CPU features are detected" "$result"
result=0
grep -q 'CPU: CPU without smap' "$dir/panic/serial" || result=1
check "the CPU's name is shown" "$result"

# This one lacks features that MilesOS cannot do without.
result=0
for feature in nx pge; do
    grep -q "\[error\] this CPU lacks $feature, which MilesOS needs" "$dir/unsuitable/serial" || result=1
done
if grep -q 'nothing left to do' "$dir/unsuitable/serial"; then result=1; fi
check "an unsuitable CPU is refused" "$result"

# QEMU logged the registers too. Turn both lists into lines like "rax 0123".
tr -d '\r' <"$dir/exception/serial" | grep -Eo '\br[a-z0-9]{1,2} +[0-9a-f]{16}\b' |
    tr -s ' ' | sort >"$dir/reported"
awk '/ v=0e /{ block = "" } { block = block "\n" $0 } END { print block }' "$dir/exception/interrupts" |
    grep -Eo '\bR[A-Z0-9]{1,2} *=[0-9a-f]{16}\b' | grep -v '^RIP' |
    tr -d ' ' | tr '=' ' ' | sed 's/^R\([A-Z]*\)/r\L\1/' | sort >"$dir/actual"
result=0
[ "$(wc -l <"$dir/actual")" -eq 16 ] && cmp -s "$dir/reported" "$dir/actual" || result=1
check "all 16 registers are reported correctly" "$result"

# Both problems start in a function that kmain calls, and nothing calls kmain. So
# the list has one address, and that is inside kmain. The top half is left out,
# because sh cannot calculate with all of it.
"${CROSS}nm" -S "$files/boot/kernel.elf" | awk '$4 == "kmain" { print $1, $2 }' >"$dir/kmain"
read -r start size <"$dir/kmain"
for name in exception panic; do
    calls=$(tr -d '\r' <"$dir/$name/serial" | sed -n 's/^\[panic\]   0xffffffff\([0-9a-f]*\)  kmain+0x[0-9a-f]*$/\1/p')
    result=0
    case $calls in
    ????????) offset=$((0x$calls - 0x${start#ffffffff})) ;;
    *) offset=-1 ;;
    esac
    [ "$offset" -gt 0 ] && [ "$offset" -lt $((0x$size)) ] || result=1
    check "the calls that led to the $name are listed" "$result"
done

# Take addresses from the reports, and check that they lead to the right source code.
leads_to() { # Description, address, text in that line
    result=1
    place=$(sh tools/addr2line.sh "$files/boot/kernel.elf" "${2:-0}" | sed -n '1s/.* at //p')
    case $place in
    kernel/*:[0-9]*) sed -n "${place##*:}p" "${place%:*}" | grep -Fq -- "$3" && result=0 ;;
    esac
    check "$1" "$result"
}
address() { # Name of the folder, text before the address
    tr -d '\r' <"$dir/$1/serial" | sed -n "s/^\[panic\] $2\(0x[0-9a-f]*\).*/\1/p" | head -n 1
}
leads_to "the exception leads to its source line" "$(address exception 'in the code at ')" 0xBAD000
leads_to "its call leads to its source line" "$(address exception '  ')" 'interrupt_test();'
leads_to "the panic leads to its source line" "$(address panic '  ')" 'panic("this is only a test");'

if [ "$failed" -ne 0 ]; then
    tail -n 16 "$dir"/*/qemu "$dir"/*/serial "$dir/actual" 2>/dev/null || :
fi
exit "$failed"
