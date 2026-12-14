#!/usr/bin/env bash
# Build the SX-ELKS card image for the Book386.
#
#   ./build.sh            fetch upstream, build toolchain if needed, build image
#   ./build.sh toolchain  fetch upstream and build the cross compiler only
#   ./build.sh image      rebuild only the image (after editing overlay/ or src/)
#
# Output: out/sx-elks-hd64.img  (64 MB, one MINIX partition, CHS 130/16/63)
# It uses the ELKS protected-mode kernel (CONFIG_286_PMODE), which loads
# programs into extended memory, so all 16 MB can be used for running
# programs. It has no BIOS disk driver; the root is reached through the
# direct ATA/CF driver (/dev/cfa1).
#
# SX_VARIANT=rm ./build.sh builds the real-mode image instead,
# out/sx-elks-rm-hd64.img: same programs on the 8086 real-mode kernel and
# BIOS disk driver (first 640 KB for programs). Use it where the PM kernel
# can't reach the disk, e.g. the 86Box VM's XTIDE card.
#
# The ELKS cross toolchain (ia16-elf-gcc) takes a while to build the first
# time; it is kept in work/elks/cross and reused (CI caches it).
set -euo pipefail

variant=${SX_VARIANT:-pm}
case $variant in
    pm) image_name=sx-elks-hd64.img ;;
    rm) image_name=sx-elks-rm-hd64.img ;;
    *)  echo "SX_VARIANT must be rm or pm" >&2; exit 1 ;;
esac
export SX_VARIANT=$variant

# set_config <file> <NAME> <y|n|value>
set_config() {
    sed -i -e "/^CONFIG_$2=/d" -e "/^# CONFIG_$2 is not set/d" "$1"
    if [ "$3" = n ]; then
        echo "# CONFIG_$2 is not set" >> "$1"
    else
        echo "CONFIG_$2=$3" >> "$1"
    fi
}

# Protected-mode kernel: the PM kernel can't call the BIOS, so the BIOS
# floppy/hard disk drivers go and the direct drivers (ATA/CF, floppy) stay.
# Drivers upstream's ibmpc-pmode.config leaves out are left out here too.
pm_config() {
    set_config "$1" 286_PMODE y
    for opt in BLK_DEV_BFD BLK_DEV_BHD IDE_PROBE BLK_DEV_RAM BLK_DEV_CHAR \
               AUDIO ETH_WD ETH_EL3; do
        set_config "$1" "$opt" n
    done
    sed -i -e '/^CONFIG_RAMDISK_/d' "$1"
    set_config "$1" BLK_DEV_ATA_CF y
    set_config "$1" BLK_DEV_FD y
    set_config "$1" BLK_DEV_CH375 y     # USB stick (patches/elks/0020)
}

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

    # our patches, applied in name order. checkout --force restores the
    # files a patch changed, but files a patch adds stay from the last
    # run (e.g. "build.sh toolchain" before the build), so remove those.
    apply_patches() {  # apply_patches <tree> <patch>...
        t=$1; shift
        for p in "$@"; do
            [ -e "$p" ] || continue
            git -C "$t" apply --summary "$p" | sed -n 's/^ create mode [0-7]* //p' |
                while read -r f; do rm -f "$t/$f"; done
            git -C "$t" apply "$p"
        done
    }
    apply_patches "$elks" "$top"/patches/elks/*.patch
    apply_patches "$elks/extapps/microwindows" "$top"/patches/microwindows/*.patch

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
if [ "$variant" = pm ]; then
    pm_config .config
fi
# a kernel built for the other variant must not be reused
if [ "$(cat .sx-variant 2>/dev/null || echo "$variant")" != "$variant" ]; then
    make clean
fi
echo "$variant" > .sx-variant
# our programs from an earlier run sit in rootfs_template (they are
# installed there below); without them 'make all' fits its 1440K floppy
# image, so a rebuild in the same tree works too
git clean -fdq elkscmd/rootfs_template
make all

# Nano-X server, client library and demo apps (nxdsktop, nxterm, ...).
# buildext.sh's microwindows step does a 'git pull'; build directly instead
# so the pinned commit is what gets built.
# The server's heap is 8K upstream. With many programs open it runs out and
# events get dropped (blank menus, windows that don't draw). The PM image
# has memory to spare, so give it 24K; the data segment stays under 64K.
nanox_heap=0x2000
[ "$variant" = pm ] && nanox_heap=0x6000
rm -f extapps/microwindows/src/bin/nano-x   # relink if the variant changed
make -C extapps/microwindows/src -f Makefile.elks NANOX_HEAP=$nanox_heap
make

# our own programs; those only in Store packages go to SX_PKGBIN
export SX_PKGBIN="$top/work/pkgbin"
rm -rf "$SX_PKGBIN"
for d in "$top"/src/*/; do
    [ -f "$d/Makefile" ] && make -C "$d" ELKS="$elks" install
done

# overlay/ and the shutdown wrapper go in after the stock programs
export SX_POST_INSTALL="$top/tools/post-install.sh"
export SX_KERNEL="$elks/elks/arch/i86/boot/Image"     # for the System Update
# sample packages for the software store, packed as sx-elks-store.tar.gz
rm -rf "$out/store" "$out/sx-elks-store.tar.gz"
export SX_STORE_OUT="$out/store"
make -C image hd64mbr-minix
cp image/hd64mbr-minix.img "$out/$image_name"
sha256sum "$out/$image_name"
if [ -d "$out/store" ]; then
    tar -C "$out" -czf "$out/sx-elks-store.tar.gz" store
    ls -l "$out/store"
fi
