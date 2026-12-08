#!/usr/bin/env bash
# Build the SX-ELKS card image for the Book386.
#
#   ./build.sh            fetch upstream, build toolchain if needed, build image
#   ./build.sh toolchain  fetch upstream and build the cross compiler only
#   ./build.sh image      rebuild only the image (after editing overlay/ or src/)
#
# Output: out/sx-elks-hd64.img  (64 MB, one MINIX partition, CHS 130/16/63)
#
# The ELKS cross toolchain (ia16-elf-gcc) takes a while to build the first
# time; it is kept in work/elks/cross and reused (CI caches it).
set -euo pipefail

top=$(cd "$(dirname "$0")" && pwd)
. "$top/versions.env"
work="$top/work"
elks="$work/elks"
out="$top/out"
mkdir -p "$work" "$out"

fetch() {  # fetch <repo> <commit> <dir>
    if [ ! -d "$3/.git" ]; then
        git init -q "$3"
        git -C "$3" remote add origin "$1"
    fi
    git -C "$3" fetch -q --depth 1 origin "$2"
    git -C "$3" checkout -q --force FETCH_HEAD
}

if [ "${1:-}" != image ]; then
    fetch "$ELKS_REPO" "$ELKS_COMMIT" "$elks"
    # buildext.sh expects Nano-X in extapps/microwindows
    mkdir -p "$elks/extapps"
    fetch "$MWIN_REPO" "$MWIN_COMMIT" "$elks/extapps/microwindows"

    # our patches, applied in name order
    for p in "$top"/patches/elks/*.patch; do
        [ -e "$p" ] && git -C "$elks" apply "$p"
    done
    for p in "$top"/patches/microwindows/*.patch; do
        [ -e "$p" ] && git -C "$elks/extapps/microwindows" apply "$p"
    done

    if [ ! -x "$elks/cross/bin/ia16-elf-gcc" ]; then
        mkdir -p "$elks/cross"
        (cd "$elks" && tools/build.sh)
    fi
    [ "${1:-}" = toolchain ] && exit 0
fi

cd "$elks"
. ./env.sh
make defconfig
cp ibmpc-1440-nc.config .config
make all

# Nano-X server, client library and demo apps (nxdsktop, nxterm, ...).
# buildext.sh's microwindows step does a 'git pull'; build directly instead
# so the pinned commit is what gets built.
make -C extapps/microwindows/src -f Makefile.elks
make

# our own programs
for d in "$top"/src/*/; do
    [ -f "$d/Makefile" ] && make -C "$d" ELKS="$elks" install
done

# overlay/ and the shutdown wrapper go in after the stock programs
export SX_POST_INSTALL="$top/tools/post-install.sh"
make -C image hd64mbr-minix
cp image/hd64mbr-minix.img "$out/sx-elks-hd64.img"
sha256sum "$out/sx-elks-hd64.img"
