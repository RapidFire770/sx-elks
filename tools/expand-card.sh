#!/bin/sh
# expand-card.sh - give an SX-ELKS CF card a FAT32 data partition that
# fills the rest of the card. ELKS mounts it on /data at boot.
#
# Usage:  sudo ./expand-card.sh /dev/sdX      (the whole card, not sdX1)
#
# It only touches space after the 64 MB ELKS partition, and refuses to run
# unless the card has the SX-ELKS layout (one MINIX partition at sector 63,
# 130977 sectors long). If an earlier run already added partition 2 but did
# not format it, it formats it. If partition 2 already holds a FAT32 file
# system it stops without touching it.
set -e
dev="$1"
if [ -z "$dev" ]; then
    echo "usage: sudo $0 /dev/sdX   (or a disk image file)" >&2
    exit 1
fi
if [ -b "$dev" ]; then
    total=$(blockdev --getsz "$dev")
    # matches /dev/sdg itself and its partitions (/dev/sdg1, /dev/mmcblk0p1)
    if grep -q "^$dev" /proc/mounts; then
        echo "$dev is mounted, unmount it first (udisksctl unmount -b ${dev}1)" >&2
        exit 1
    fi
elif [ -f "$dev" ]; then
    total=$(( $(stat -c %s "$dev") / 512 ))
else
    echo "$dev is not a disk or an image file" >&2
    exit 1
fi

start=131040                    # end of the ELKS partition (cylinder 130)
size=$(( total - start ))
if [ "$size" -lt 131072 ]; then
    echo "card too small for a data partition ($total sectors)" >&2
    exit 1
fi

# Partition lines without the device name, which differs between sdX1,
# mmcblk0p1, loop0p1 and image files.
layout=$(sfdisk -d "$dev" | grep "start=" | sed 's/^[^:]*://; s/ //g')
elks="start=63,size=130977,type=80,bootable"
data="start=$start,size=$size,type=c"

if [ "$layout" = "$elks" ]; then
    echo "Adding FAT32 partition 2: sectors $start-$((total-1)), $((size/2048)) MB"
    echo "$data" | sfdisk --append --no-reread --no-tell-kernel "$dev"
elif [ "$layout" = "$(printf '%s\n%s' "$elks" "$data")" ]; then
    # Partition 2 is there (an earlier run stopped after sfdisk). Only
    # format it if it does not already hold a FAT32 file system.
    fstype=$(dd if="$dev" bs=512 skip=$start count=1 2>/dev/null |
             dd bs=1 skip=82 count=5 2>/dev/null)
    if [ "$fstype" = "FAT32" ]; then
        echo "$dev already has its FAT32 data partition, nothing to do."
        exit 0
    fi
    echo "Partition 2 already exists but is not formatted, formatting it."
else
    echo "$dev does not look like an SX-ELKS card. Partition table:" >&2
    sfdisk -d "$dev" >&2
    exit 1
fi

# mkfs.fat writes straight into the whole device at the partition's offset,
# so the same line works for image files and cards. -I is needed on a card:
# mkfs.fat refuses a whole disk that has partitions, which a card always has.
# 16 KB clusters keep the FAT small for ELKS, but FAT32 needs at least
# 65525 clusters, so smaller cards (under about 1 GB) get smaller clusters.
spc=32
while [ $spc -gt 1 ] && [ $(( size / spc )) -lt 66000 ]; do spc=$(( spc / 2 )); done
mkfs.fat -I -F 32 -s $spc -n SXDATA -h $start --offset $start "$dev" $((size / 2))
sync
[ -b "$dev" ] && blockdev --rereadpt "$dev" 2>/dev/null || true
echo "Done. On SX-ELKS the new space is /data (device /dev/cfa2)."
