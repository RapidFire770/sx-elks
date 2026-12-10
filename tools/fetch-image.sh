#!/bin/sh
# Download the newest SX-ELKS build into the 86Box test VM.
#
#   tools/fetch-image.sh [vm-folder]
#   SX_VARIANT=pm tools/fetch-image.sh [vm-folder]   protected-mode test image
#
# vm-folder defaults to ~/Documents/Programming/Book386/vm/book386-generic.
# The previous disk is kept as hda.img.prev, so one bad build costs nothing.
# Writing a CF card for the laptop stays a manual step (see the Book386 README).
set -eu

case ${SX_VARIANT:-rm} in
    pm) name=sx-elks-pm-hd64.img ;;
    *)  name=sx-elks-hd64.img ;;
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
