#!/bin/sh
# Runs inside the ELKS image build, after the stock programs are installed
# into the root tree and before the filesystem image is made.
#   post-install.sh <root tree>
set -eu
top=$(cd "$(dirname "$0")/.." && pwd)
root=$1

# shutdown/reboot/poweroff wrapper: closes Nano-X first (text mode back,
# no stale /tmp/nxsock). The original program moves to /lib/shutdown.bin.
if [ -f "$root/bin/shutdown" ] && ! head -c 2 "$root/bin/shutdown" | grep -q '#!'; then
    mkdir -p "$root/lib"
    mv "$root/bin/shutdown" "$root/lib/shutdown.bin"
fi

# our files on top of the stock tree (bootopts, bin/shutdown, bin/setmouse, ...)
cp -R "$top/overlay/." "$root/"
chmod 755 "$root"/bin/shutdown "$root"/bin/setmouse "$root"/bin/netsetup
for name in reboot poweroff; do
    rm -f "$root/bin/$name"
    ln "$root/bin/shutdown" "$root/bin/$name"
done

# mount point for the FAT32 data partition (see /etc/mount.cfg)
mkdir -p "$root/data"

# say at every login how to leave the desktop from the keyboard
grep -q 'Ctrl+A' "$root/etc/profile" ||
    echo 'echo "Desktop: nxdsktop (or nxstart). Ctrl+A closes the desktop."' >> "$root/etc/profile"
