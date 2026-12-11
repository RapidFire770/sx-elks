#!/usr/bin/env bash
# flash-card.sh - write SX-ELKS to a CF card for the Book386, on Linux.
#
#   tools/flash-card.sh                  newest nightly image, pick the card
#   tools/flash-card.sh my.img           a local image (.img or .img.gz)
#   SX_VARIANT=rm tools/flash-card.sh    the real-mode image instead
#
# Options:
#   --device /dev/sdX   use this card instead of asking
#   --no-expand         don't add the FAT32 data partition afterwards
#   --yes               don't ask before writing (with --device only)
#
# It lists only removable or USB disks, never the disk your system runs
# from, shows the card's size and model, and asks you to type its name
# before anything is written. After writing it reads the card back to
# check it, adds a FAT32 data partition on the rest of the card (mounted
# on /data in SX-ELKS, see expand-card.sh) and ejects the card.
#
# Needs: lsblk, dd, cmp, curl (for downloads), sfdisk and mkfs.fat
# (packages util-linux and dosfstools) for the data partition. It asks
# for sudo when it needs to write.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
image=""
device=""
expand=1
assume_yes=0

die() { echo "flash-card: $*" >&2; exit 1; }

while [ $# -gt 0 ]; do
    case $1 in
        --device) device=${2:-}; shift 2 ;;
        --device=*) device=${1#*=}; shift ;;
        --no-expand) expand=0; shift ;;
        --yes|-y) assume_yes=1; shift ;;
        -h|--help) sed -n '2,23p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        -*) die "unknown option $1 (see --help)" ;;
        *) image=$1; shift ;;
    esac
done
[ $assume_yes = 1 ] && [ -z "$device" ] && die "--yes needs --device"

# run a command as root, through sudo when we aren't root already
as_root() {
    if [ "$(id -u)" = 0 ]; then "$@"; else sudo "$@"; fi
}

# ---------- the image ----------

work=$(mktemp -d "${TMPDIR:-/tmp}/sx-flash.XXXXXX")
trap 'rm -rf "$work"' EXIT

if [ -z "$image" ]; then
    case ${SX_VARIANT:-pm} in
        rm) name=sx-elks-rm-hd64.img ;;
        *)  name=sx-elks-hd64.img ;;
    esac
    url=https://github.com/RapidFire770/sx-elks/releases/download/nightly/$name
    echo "Downloading the newest $name ..."
    curl -fL --progress-bar -o "$work/$name" "$url" ||
        die "download failed ($url)"
    image=$work/$name
else
    [ -f "$image" ] || die "no such image: $image"
    case $image in
        *.gz)
            echo "Unpacking $(basename "$image") ..."
            gunzip -c "$image" > "$work/card.img" || die "can't unpack $image"
            image=$work/card.img ;;
    esac
fi
img_bytes=$(stat -c %s "$image")
[ "$img_bytes" -ge 1048576 ] || die "$image is too small to be an SX-ELKS image"
# an SX-ELKS image starts with an MBR (55 AA) whose first partition is MINIX
sig=$(dd if="$image" bs=1 skip=510 count=2 2>/dev/null | od -An -tx1 | tr -d ' \n')
ptype=$(dd if="$image" bs=1 skip=450 count=1 2>/dev/null | od -An -tx1 | tr -d ' \n')
[ "$sig" = 55aa ] && [ "$ptype" = 80 ] ||
    die "$image doesn't look like an SX-ELKS card image (no MINIX partition)"
echo "Image: $(basename "$image"), $((img_bytes / 1048576)) MB"

# ---------- the card ----------

# disks that hold a mounted system path, which we never offer
system_disks() {
    lsblk -lnpo NAME,PKNAME,MOUNTPOINTS 2>/dev/null |
    awk '$3 ~ /^(\/|\/boot.*|\/home|\/usr|\/var|\[SWAP\])$/ { print ($2 != "" ? $2 : $1) }' |
    sort -u
}

disk_line() {   # "size  model  (transport)" for a disk
    lsblk -dnpo SIZE,MODEL,TRAN "$1" 2>/dev/null | sed 's/  */ /g; s/^ //'
}

if [ -z "$device" ]; then
    mapfile -t sys < <(system_disks)
    cands=()
    while read -r dname rm tran type size; do
        [ "$type" = disk ] || continue
        [ "$rm" = 1 ] || [ "$tran" = usb ] || [[ $dname == /dev/mmcblk* ]] || continue
        [ "$size" -gt 0 ] || continue                       # empty reader slot
        [ "$size" -le $((512 * 1024 * 1024 * 1024)) ] || continue  # > 512 GB: not a CF card
        skip=0
        for s in "${sys[@]}"; do [ "$s" = "$dname" ] && skip=1; done
        [ $skip = 0 ] && cands+=("$dname")
    done < <(lsblk -dnbpo NAME,RM,TRAN,TYPE,SIZE | awk '{ if (NF == 4) print $1, $2, "-", $3, $4; else print }')

    [ ${#cands[@]} -gt 0 ] ||
        die "no card found. Put the CF card in the reader, wait a moment, and try again."
    echo
    echo "Cards found:"
    i=1
    for d in "${cands[@]}"; do
        printf '  %d) %-14s %s\n' $i "$d" "$(disk_line "$d")"
        i=$((i + 1))
    done
    if [ ${#cands[@]} = 1 ]; then
        device=${cands[0]}
    else
        read -rp "Which card? (1-${#cands[@]}) " n
        [[ $n =~ ^[0-9]+$ ]] && [ "$n" -ge 1 ] && [ "$n" -le ${#cands[@]} ] ||
            die "no card picked, nothing written"
        device=${cands[$((n - 1))]}
    fi
fi

testing=0
if [ -b "$device" ]; then
    for s in $(system_disks); do
        [ "$s" = "$device" ] && die "$device holds your running system, refusing"
    done
    card_bytes=$(lsblk -dnbo SIZE "$device")
elif [ -f "$device" ]; then
    testing=1                   # a plain file stands in for a card (tests)
    card_bytes=$(stat -c %s "$device")
else
    die "$device is not a disk"
fi
[ "$card_bytes" -ge "$img_bytes" ] ||
    die "$device is smaller ($((card_bytes / 1048576)) MB) than the image"

echo
echo "About to write $(basename "$image") to:"
echo "    $device  $( [ $testing = 1 ] && echo "(file)" || disk_line "$device")"
echo "Everything on it will be erased."
if [ $assume_yes = 0 ]; then
    read -rp "Type the card's name ($(basename "$device")) to go on: " ans
    [ "$ans" = "$(basename "$device")" ] || [ "$ans" = "$device" ] ||
        die "not confirmed, nothing written"
fi

# ---------- write ----------

if [ $testing = 0 ]; then
    # unmount anything the desktop mounted from the card
    for p in $(lsblk -lnpo NAME,MOUNTPOINTS "$device" | awk 'NF > 1 { print $1 }'); do
        echo "Unmounting $p"
        as_root umount "$p" || die "can't unmount $p; close any window showing it"
    done
fi

echo "Writing ..."
if [ $testing = 1 ]; then
    dd if="$image" of="$device" bs=1M conv=notrunc,fsync status=progress
else
    as_root dd if="$image" of="$device" bs=1M conv=fsync oflag=direct status=progress
fi
sync

echo "Checking what was written ..."
if [ $testing = 0 ]; then
    as_root blockdev --flushbufs "$device" 2>/dev/null || true
    as_root cmp -n "$img_bytes" "$image" "$device" ||
        die "the card doesn't read back the same as the image; try another card or reader"
else
    cmp -n "$img_bytes" "$image" "$device" || die "read-back check failed"
fi
echo "Card verified."

if [ $testing = 0 ]; then
    as_root blockdev --rereadpt "$device" 2>/dev/null || true
    sleep 1
fi

# ---------- data partition ----------

if [ $expand = 1 ]; then
    if ! command -v sfdisk >/dev/null || ! command -v mkfs.fat >/dev/null; then
        echo "Skipping the data partition: install util-linux and dosfstools," \
             "then run tools/expand-card.sh $device"
    elif [ $((card_bytes / 512 - 131040)) -lt 131072 ]; then
        echo "The card is too small for a data partition, skipping it."
    else
        echo "Adding the FAT32 data partition (/data) on the rest of the card ..."
        if [ $testing = 1 ]; then
            sh "$here/expand-card.sh" "$device"
        else
            # the desktop may have auto-mounted the new partition 1 again
            for p in $(lsblk -lnpo NAME,MOUNTPOINTS "$device" | awk 'NF > 1 { print $1 }'); do
                as_root umount "$p" || true
            done
            as_root sh "$here/expand-card.sh" "$device"
        fi
    fi
fi

# ---------- done ----------

sync
if [ $testing = 0 ]; then
    if command -v udisksctl >/dev/null; then
        udisksctl power-off -b "$device" >/dev/null 2>&1 || as_root eject "$device" 2>/dev/null || true
    else
        as_root eject "$device" 2>/dev/null || true
    fi
    echo "Done. You can take the card out and put it in the Book386."
else
    echo "Done."
fi
