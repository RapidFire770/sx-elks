#!/usr/bin/env bash
# cloud-toolchain.sh - build the ia16-elf cross compiler in a container
# whose proxy blocks what ELKS's own tools/build.sh downloads (ftp.gnu.org
# and GitHub archive tarballs). It takes the same binutils-ia16 and
# gcc-ia16 commits as ELKS's tools/Makefile, but with git, and uses the
# system's GMP, MPFR and MPC instead of building them. It installs into
# work/elks/cross, where build.sh finds it. About 10 minutes on 4 cores.
#
#   sudo apt-get install libgmp-dev libmpfr-dev libmpc-dev flex bison xxd \
#       texinfo libncurses-dev libelf-dev ncompress nasm
#   tools/cloud-toolchain.sh && ./build.sh
#
# CI doesn't need this: there tools/build.sh can download its sources.
set -euo pipefail

top=$(cd "$(dirname "$0")/.." && pwd)
. "$top/versions.env"
elks=$top/work/elks
src=$top/work/cross-src
cross=$elks/cross
jobs=$(nproc)

fetch() {  # fetch <repo> <commit> <dir>: one commit, shallow
    if [ ! -d "$3/.git" ]; then
        git init -q "$3"
        git -C "$3" remote add origin "$1"
    fi
    git -C "$3" fetch -q --depth 1 origin "$2"
    git -C "$3" checkout -q --force FETCH_HEAD
}

# the ELKS tree says which compiler commits it wants
fetch "$ELKS_REPO" "$ELKS_COMMIT" "$elks"
ver() { sed -n "s/^$1=//p" "$elks/tools/Makefile"; }
fetch https://github.com/tkchia/binutils-ia16.git "$(ver BINUTILS_VER)" "$src/binutils-ia16"
fetch https://github.com/tkchia/gcc-ia16.git "$(ver GCC_VER)" "$src/gcc-ia16"

# the same source fixes tools/Makefile makes
sed -i 's/development=.*/development=false/' "$src/binutils-ia16/bfd/development.sh"
sed -i 's/heapb->min->compare (heapa->min)/heapb->m_min->compare (heapa->m_min)/' \
    "$src/gcc-ia16/gcc/fibonacci_heap.h"

rm -rf "$src/build-binutils" "$src/build-gcc"
mkdir -p "$cross" "$src/build-binutils" "$src/build-gcc"
cd "$src/build-binutils"
"$src/binutils-ia16/configure" --target=ia16-elf --prefix="$cross" \
    --enable-ld=default --enable-gold=yes --enable-targets=ia16-elf \
    --enable-x86-hpa-segelf=yes --disable-gdb --disable-libdecnumber \
    --disable-readline --disable-sim --disable-nls --disable-werror
make -j"$jobs" MAKEINFO=true
make install MAKEINFO=true

# gcc 6 with a newer host g++: gnu++98 and -fpermissive keep it quiet
export PATH=$cross/bin:$PATH LC_ALL=C
cd "$src/build-gcc"
CXXFLAGS="-O2 -std=gnu++98 -fpermissive" CFLAGS=-O2 \
"$src/gcc-ia16/configure" --target=ia16-elf --prefix="$cross" \
    --without-headers --enable-languages=c --disable-libssp --without-isl \
    --disable-nls --disable-werror
make -j"$jobs" MAKEINFO=true
make install MAKEINFO=true
"$cross/bin/ia16-elf-gcc" --version | head -1
