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

# protected-mode (main) image: more programs at once. Process slots, the L1
# disk cache and Nano-X's per-program sockets (2 x 170 bytes) share one ~49K
# kernel heap; 32 slots panic at boot. cache=6 (default 8) frees 2K of it for
# the extra sockets (patches/elks/0007); the XMS disk cache is unchanged.
if [ "${SX_VARIANT:-pm}" = pm ]; then
    sed -i 's/^#task=16 .*/task=20 cache=6 # PM: 20 processes, heap for sockets/' "$root/bootopts"
    grep -q '^task=20 cache=6' "$root/bootopts"
fi

# mount point for the FAT32 data partition (see /etc/mount.cfg)
mkdir -p "$root/data"

# the desktop autostart and the login hint are in /etc/profile
# (patches/elks/0004-boot-to-desktop-and-tmp-ramdisk.patch)
