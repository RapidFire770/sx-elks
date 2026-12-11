#!/bin/sh
# Download the newest SX-ELKS build into the 86Box test VM.
#
#   tools/fetch-image.sh [vm-folder]                 real-mode kernel image
#   SX_VARIANT=pm tools/fetch-image.sh [vm-folder]   main image (PM kernel)
#
# The VM's disk sits behind an XTIDE card, which the PM kernel's direct
# ATA driver likely can't reach, so the VM gets the real-mode image.
#
# vm-folder defaults to ~/Documents/Programming/Book386/vm/book386-generic.
# The previous disk is kept as hda.img.prev, so one bad build costs nothing.
# Writing a CF card for the laptop stays a manual step (see the Book386 README).
set -eu

case ${SX_VARIANT:-rm} in
    pm) name=sx-elks-hd64.img ;;
    *)  name=sx-elks-rm-hd64.img ;;
esac
url=https://github.com/RapidFire770/sx-elks/releases/download/nightly/$name
vm=${1:-$HOME/Documents/Programming/Book386/vm/book386-generic}

[ -d "$vm" ] || { echo "no VM folder: $vm" >&2; exit 1; }
tmp="$vm/hda.img.download"
curl -fL --progress-bar -o "$tmp" "$url"
[ -f "$vm/hda.img" ] && mv "$vm/hda.img" "$vm/hda.img.prev"
mv "$tmp" "$vm/hda.img"
sha256sum "$vm/hda.img"
echo "Ready: ./run.sh $(basename "$vm")"
