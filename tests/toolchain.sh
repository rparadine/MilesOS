#!/bin/sh
# File: toolchain.sh
# Description: Check that the cross-compiler is safe to build a kernel with.
# Usage: CROSS=/path/to/x86_64-elf- tests/toolchain.sh
#
# Future features:
#   - Check the compiler that builds programs for MilesOS
#   - Check a compiler that runs on MilesOS itself

set -eu

CROSS=${CROSS:-$HOME/opt/cross/bin/x86_64-elf-}
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
failed=0

pass() { printf 'ok    %s\n' "$1"; }
fail() { printf 'FAIL  %s\n' "$1"; failed=1; }
check() { # description command...
    what=$1
    shift
    if "$@"; then pass "$what"; else fail "$what"; fi
}

# Data stored below rsp is in the red zone, which an interrupt would overwrite.
# Only reliable for code built with -fomit-frame-pointer.
uses_red_zone() { "${CROSS}objdump" -d "$1" | grep -Eq -- '-0x[0-9a-f]+\(%rsp'; }
no_red_zone() { ! uses_red_zone "$1"; }

# GCC records its flags in the debug info of everything it compiles.
built_without_red_zone() {
    "${CROSS}readelf" --debug-dump=info "$1" 2>/dev/null | awk '
        /DW_AT_producer.*GNU C/ { n++; if (!/-mno-red-zone/) bad++ }
        END { exit !(n > 0 && bad == 0) }'
}

[ -x "${CROSS}gcc" ] || {
    echo "error: ${CROSS}gcc not found. Run tools/build-toolchain.sh first." >&2
    exit 1
}

check "targets x86_64-elf" [ "$("${CROSS}gcc" -dumpmachine)" = x86_64-elf ]

cat >"$dir/leaf.c" <<'C'
int leaf(int a, int b) { volatile int x[4]; x[0] = a; x[3] = b; return x[0] + x[3]; }
C
cat >"$dir/div.c" <<'C'
typedef unsigned __int128 u128;
u128 divide(u128 a, u128 b) { return a / b; }
void _start(void) { for (;;) __asm__("hlt"); }
C

kernel_flags='-std=gnu17 -ffreestanding -fno-pic -fno-pie -mcmodel=kernel
              -mno-red-zone -mgeneral-regs-only -O2'

# First prove the detector works, using a build that should have a red zone.
"${CROSS}gcc" -ffreestanding -O2 -fomit-frame-pointer -c "$dir/leaf.c" -o "$dir/leaf-default.o"
check "detector sees the red zone in default code" uses_red_zone "$dir/leaf-default.o"

# shellcheck disable=SC2086  # kernel_flags is a list on purpose
"${CROSS}gcc" $kernel_flags -fomit-frame-pointer -c "$dir/leaf.c" -o "$dir/leaf-kernel.o"
check "kernel flags remove the red zone" no_red_zone "$dir/leaf-kernel.o"

default_lib=$("${CROSS}gcc" -print-libgcc-file-name)
kernel_lib=$("${CROSS}gcc" -mno-red-zone -print-libgcc-file-name)
check "-mno-red-zone selects its own libgcc" [ "$default_lib" != "$kernel_lib" ]
check "that libgcc exists" [ -f "$kernel_lib" ]
check "all of that libgcc was built without the red zone" built_without_red_zone "$kernel_lib"

# 128-bit division is a libgcc call, so this proves libgcc links at the
# kernel's address and does not touch SSE registers.
# shellcheck disable=SC2086
"${CROSS}gcc" $kernel_flags -nostdlib -static -Wl,-Ttext=0xFFFFFFFF80000000 \
    "$dir/div.c" -lgcc -o "$dir/div.elf"
"${CROSS}objdump" -d "$dir/div.elf" >"$dir/div.txt"
check "libgcc links at the kernel address" grep -q '^ffffffff80.*<__udivti3>:' "$dir/div.txt"
if grep -q '%xmm' "$dir/div.txt"; then fail "libgcc division avoids SSE"; else pass "libgcc division avoids SSE"; fi

exit "$failed"
