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

# protected-mode test image: more programs at once. Process slots and
# Nano-X's per-program socket buffers share one ~49K kernel heap; 32 slots
# panic at boot, 24 leave only 4K for sockets once six programs are open.
if [ "${SX_VARIANT:-rm}" = pm ]; then
    sed -i 's/^#task=16 .*/task=20 # PM image: up to 20 processes/' "$root/bootopts"
    grep -q '^task=20' "$root/bootopts"
fi

# mount point for the FAT32 data partition (see /etc/mount.cfg)
mkdir -p "$root/data"

# the desktop autostart and the login hint are in /etc/profile
# (patches/elks/0004-boot-to-desktop-and-tmp-ramdisk.patch)
