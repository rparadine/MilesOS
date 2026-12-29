#!/bin/sh
# File: build-toolchain.sh
# Description: Builds the x86_64-elf cross-compiler that MilesOS is compiled with.
#
# Settings (environment variables):
#   - PREFIX: Where to install (default: ~/opt/cross)
#   - CACHE: Downloads and builds (default: ~/.cache/milesos-toolchain)
#   - JOBS: Parallel compile jobs (default: chosen from CPU count and free RAM)
#
# Future features:
#   - Build a second compiler for programs that run on MilesOS
#   - Add C++ support
#   - Build a compiler that runs on MilesOS itself

set -eu

BINUTILS=binutils-2.47
BINUTILS_SHA256=154ab23b60070e8f27013c22977f1129425d67d1e8acd6e13010e617811e4cff
GCC=gcc-16.2.0
GCC_SHA256=e6738e29597f733270731aa90600f37ffdc045079dfc27ec7e8192cc81085c3e

TARGET=x86_64-elf
MIRROR=https://ftp.gnu.org/gnu
PREFIX=${PREFIX:-$HOME/opt/cross}
CACHE=${CACHE:-$HOME/.cache/milesos-toolchain}
ROOT=$(cd "$(dirname "$0")/.." && pwd)

# A short, fixed PATH keeps other toolchains out of the build. On WSL it also
# avoids slow searches through the Windows directories.
PATH=$PREFIX/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
export PATH
LC_ALL=C
export LC_ALL
unset CFLAGS CXXFLAGS CPPFLAGS LDFLAGS || :

say() { printf '\n==> %s\n' "$*"; }
die() { printf 'error: %s\n' "$*" >&2; exit 1; }

# Compiling GCC can use around 700 MB per job, so free RAM limits JOBS too.
if [ -z "${JOBS:-}" ]; then
    JOBS=$(nproc)
    by_ram=$(awk '/MemAvailable/ { print int($2 / 1024 / 700) }' /proc/meminfo)
    if [ "$by_ram" -lt "$JOBS" ]; then JOBS=$by_ram; fi
    if [ "$JOBS" -lt 1 ]; then JOBS=1; fi
fi

# Run a step quietly. Its output goes to a log, shown only if it fails.
logged() {
    log=$CACHE/logs/$1.log
    shift
    "$@" >"$log" 2>&1 || {
        tail -n 40 "$log" >&2
        die "step failed, full log: $log"
    }
}

fetch() { # url sha256
    file=$CACHE/downloads/${1##*/}
    if [ ! -f "$file" ]; then
        curl -fL --retry 3 -o "$file.part" "$1"
        mv "$file.part" "$file"
    fi
    echo "$2  $file" | sha256sum -c - || die "checksum mismatch: $file"
}

unpack() { # package
    if [ -f "$CACHE/src/$1/.milesos-ready" ]; then return; fi
    rm -rf "${CACHE:?}/src/$1"
    tar -xf "$CACHE/downloads/$1.tar.xz" -C "$CACHE/src"
    for p in "$ROOT/tools/patches/$1"-*.patch; do
        if [ -f "$p" ]; then patch -d "$CACHE/src/$1" -p1 <"$p"; fi
    done
    touch "$CACHE/src/$1/.milesos-ready"
}

mkdir -p "$CACHE/downloads" "$CACHE/src" "$CACHE/logs" "$PREFIX"

say "Downloading and checking sources"
fetch "$MIRROR/binutils/$BINUTILS.tar.xz" "$BINUTILS_SHA256"
fetch "$MIRROR/gcc/$GCC/$GCC.tar.xz" "$GCC_SHA256"

say "Unpacking and patching"
unpack "$BINUTILS" &
binutils_job=$!
unpack "$GCC"
wait "$binutils_job"

if [ ! -f "$PREFIX/.$BINUTILS" ]; then
    say "Building $BINUTILS with $JOBS jobs"
    rm -rf "${CACHE:?}/build/$BINUTILS"
    mkdir -p "$CACHE/build/$BINUTILS"
    cd "$CACHE/build/$BINUTILS"
    logged binutils-configure "$CACHE/src/$BINUTILS/configure" \
        --target="$TARGET" --prefix="$PREFIX" --with-sysroot \
        --disable-nls --disable-werror --disable-gprofng \
        CFLAGS=-O2 CXXFLAGS=-O2
    logged binutils-build make -j"$JOBS"
    logged binutils-install make install-strip
    touch "$PREFIX/.$BINUTILS"
fi

if [ ! -f "$PREFIX/.$GCC" ]; then
    say "Building $GCC with $JOBS jobs"
    rm -rf "${CACHE:?}/build/$GCC"
    mkdir -p "$CACHE/build/$GCC"
    cd "$CACHE/build/$GCC"
    logged gcc-configure "$CACHE/src/$GCC/configure" \
        --target="$TARGET" --prefix="$PREFIX" --without-headers \
        --enable-languages=c --disable-nls \
        CFLAGS=-O2 CXXFLAGS=-O2
    logged gcc-build make -j"$JOBS" all-gcc
    logged libgcc-build make -j"$JOBS" all-target-libgcc
    logged gcc-install make install-strip-gcc install-target-libgcc
    touch "$PREFIX/.$GCC"
fi

say "Testing the result"
CROSS="$PREFIX/bin/$TARGET-" sh "$ROOT/tests/toolchain.sh"

say "Done: $PREFIX/bin/$TARGET-gcc"
