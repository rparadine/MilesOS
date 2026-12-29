#!/bin/sh
# File: kernel-elf.sh
# Description: Check the linked kernel for mistakes that are painful to debug at runtime.
# Usage: CROSS=/path/to/x86_64-elf- tests/kernel-elf.sh kernel.elf
#
# Future features:
#   - Check that the kernel can be loaded at a random address
#   - Check that stack overflow protection is turned on

# Exit if a command fails or this script references an unset variable.
set -eu

CROSS=${CROSS:-$HOME/opt/cross/bin/x86_64-elf-}
elf=$1
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
failed=0

# Disassemble a copy without debug info, since objdump warns about NASM's.
"${CROSS}objcopy" --strip-debug "$elf" "$dir/plain.elf"
"${CROSS}objdump" -d "$dir/plain.elf" >"$dir/code"
"${CROSS}readelf" -hW "$elf" >"$dir/header"
"${CROSS}readelf" -lW "$elf" >"$dir/segments"
# GCC records the flags used for each C file in the debug info.
"${CROSS}readelf" --debug-dump=info "$elf" 2>/dev/null |
    grep 'DW_AT_producer.*GNU C' >"$dir/flags" || :
grep -v -- '-mno-red-zone' "$dir/flags" >"$dir/red-zone" || :

expect() { # Description file pattern
    if grep -Eq -- "$3" "$2"; then printf 'ok    %s\n' "$1"; else printf 'FAIL  %s\n' "$1"; failed=1; fi
}
reject() { # Description file pattern
    if grep -E -- "$3" "$2" >"$dir/hits"; then
        printf 'FAIL  %s\n' "$1"
        head -n 5 "$dir/hits"
        failed=1
    else
        printf 'ok    %s\n' "$1"
    fi
}

# Run the checks. "expect" passes if the pattern is found in the file, and "reject"
# passes if it is not. Any failure makes the script exit with an error at the end.
expect "kernel is a 64-bit x86 executable" "$dir/header" 'Machine:.*X86-64'
expect "entry point is in the top 2 GiB" "$dir/header" 'Entry point address: +0xffffffff[89a-f]'
reject "no segment is both writable and executable" "$dir/segments" 'LOAD.* RWE '
expect "C files record their compiler flags" "$dir/flags" 'GNU C'
reject "every C file was built without the red zone" "$dir/red-zone" .
reject "assembly keeps nothing below the stack pointer" "$dir/code" '-0x[0-9a-f]+\(%rsp'
reject "no SSE, AVX or x87 registers" "$dir/code" '%([xyz]mm[0-9]|st\b)'

exit "$failed"
