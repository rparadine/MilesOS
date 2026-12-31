#!/bin/sh
# File: addr2line.sh
# Description: Shows which line of source code an address from an error screen belongs to.
# Usage: CROSS=/path/to/x86_64-elf- tools/addr2line.sh kernel.elf address...
#
# Future features:
#   - Read a whole error report instead of single addresses

# Exit if a command fails or this script references an unset variable.
set -eu

CROSS=${CROSS:-$HOME/opt/cross/bin/x86_64-elf-}

if [ $# -lt 2 ]; then
    echo 'Usage: make addr2line ADDR=0xffffffff80001234 (or ADDR="several of them")' >&2
    exit 1
fi
elf=$1
shift
if [ ! -f "$elf" ]; then
    echo "$elf does not exist. Build it first, from the same source as the kernel that failed." >&2
    exit 1
fi

for address in "$@"; do
    case ${address#0[xX]} in
    '' | *[!0-9a-fA-F]*)
        echo "\"$address\" is not an address. Leave out the function name." >&2
        exit 1
        ;;
    esac
    # Functions that the compiler merged into their caller get a line each.
    # Assembly files have their folder twice, so keep only the last "kernel/".
    lines=$("${CROSS}addr2line" -e "$elf" -ifp "$address" |
        sed -e 's| at .*/kernel/| at kernel/|' -e 's| (discriminator [0-9]*)$||')
    case $lines in
    '??'*) lines='not in this kernel' ;;
    esac
    printf '%s: %s\n' "$address" "$lines"
done
