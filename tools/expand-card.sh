#!/bin/sh
# expand-card.sh - give an SX-ELKS CF card a FAT32 data partition that
# fills the rest of the card. ELKS mounts it on /data at boot.
#
# Usage:  sudo ./expand-card.sh /dev/sdX      (the whole card, not sdX1)
#
# It only touches space after the 64 MB ELKS partition, and refuses to run
# unless the card has exactly the SX-ELKS layout (one MINIX partition at
# sector 63, 130977 sectors long) and nothing else.
set -e
dev="$1"
if [ -z "$dev" ]; then
    echo "usage: sudo $0 /dev/sdX   (or a disk image file)" >&2
    exit 1
fi
if [ -b "$dev" ]; then
    total=$(blockdev --getsz "$dev")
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

layout=$(sfdisk -d "$dev" | grep "start=" | sed 's/ //g')
want="${dev}1:start=63,size=130977,type=80,bootable"
if [ "$layout" != "$want" ]; then
    echo "$dev does not look like a fresh SX-ELKS card. Partition table:" >&2
    sfdisk -d "$dev" >&2
    exit 1
fi

start=131040                    # end of the ELKS partition (cylinder 130)
size=$(( total - start ))
if [ "$size" -lt 131072 ]; then
    echo "card too small for a data partition ($total sectors)" >&2
    exit 1
fi
echo "Adding FAT32 partition 2: sectors $start-$((total-1)), $((size/2048)) MB"
echo "start=$start, size=$size, type=c" | sfdisk --append --no-reread --no-tell-kernel "$dev"
mkfs.fat -F 32 -s 32 -n SXDATA -h $start --offset $start "$dev" $((size / 2))
sync
[ -b "$dev" ] && blockdev --rereadpt "$dev" 2>/dev/null || true
echo "Done. On SX-ELKS the new space is /data (device /dev/cfa2)."
