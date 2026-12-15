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
# and for a USB stick (Files mounts it there; see src/sxdesk/sxusb.h)
mkdir -p "$root/usb"

# programs installed on the data partition by sxpkg go in /data/bin
sed -i 's|^export PATH=/bin:/usr/bin$|export PATH=/bin:/usr/bin:/data/bin|' "$root/etc/profile"
grep -q '^export PATH=/bin:/usr/bin:/data/bin$' "$root/etc/profile"

# a small sample package to try sxpkg with (right-click it in Files, or
# sxpkg install /root/pong.tar): the text-mode Pong game as "pong"
if [ -f "$root/bin/ttypong" ]; then
    pkg=$(mktemp -d)
    mkdir "$pkg/bin" "$pkg/lib"
    cp "$root/bin/ttypong" "$pkg/bin/pong"
    cp "$top/tools/pkg-icons/pong32.txt" "$pkg/lib/icon32.txt"
    printf 'id=pong\nname=Pong\nversion=1.1\nrun=pong\nterm=yes\ncategory=games\nabout=Sample package: ttypong, the text-mode Pong game\n' > "$pkg/app.txt"
    "$top/tools/mkpkg.sh" "$pkg" "$root/root/pong.tar"
    rm -rf "$pkg"
fi

# sample packages for the software store (tools/store-server.py serves
# them): build.sh sets SX_STORE_OUT, and CI publishes the folder as
# sx-elks-store.tar.gz. Text-mode programs from the image, so the Store has
# something to install. Each has its Start menu category and, where
# tools/pkg-icons has one, its own icon.
storepkg() {    # storepkg PROGRAM ID NAME CATEGORY ABOUT
    [ -f "$root/bin/$1" ] || return 0
    pkg=$(mktemp -d)
    mkdir "$pkg/bin"
    cp "$root/bin/$1" "$pkg/bin/$2"
    if [ -f "$top/tools/pkg-icons/${2}32.txt" ]; then
        mkdir "$pkg/lib"
        cp "$top/tools/pkg-icons/${2}32.txt" "$pkg/lib/icon32.txt"
    fi
    printf 'id=%s\nname=%s\nversion=1.1\nrun=%s\nterm=yes\ncategory=%s\nabout=%s\n' \
        "$2" "$3" "$2" "$4" "$5" > "$pkg/app.txt"
    "$top/tools/mkpkg.sh" "$pkg" "$SX_STORE_OUT/$2.tar"
    rm -rf "$pkg"
}
if [ -n "${SX_STORE_OUT:-}" ]; then
    mkdir -p "$SX_STORE_OUT"
    storepkg ttypong pong "Pong" games "The text-mode Pong game"
    storepkg sl sl "Steam Locomotive" games "A train runs across the screen"
    storepkg matrix matrix "Matrix" accessories "Green letters falling down the screen"
    storepkg invaders invaders "Invaders" games "Shoot the invaders before they land"
    storepkg ttyclock ttyclock "Big Clock" accessories "A big digital clock for the Terminal"
    storepkg tetris tetris "Text Tetris" games "Tetris in a Terminal"
fi

# the Music Player (src/sxmusic) is only in the Store: build.sh puts it in
# SX_PKGBIN. Its sample songs go to /data/lib/music, where it looks.
if [ -n "${SX_STORE_OUT:-}" ] && [ -f "${SX_PKGBIN:-}/sxmusic" ]; then
    pkg=$(mktemp -d)
    mkdir "$pkg/bin" "$pkg/lib"
    cp "$SX_PKGBIN/sxmusic" "$pkg/bin/sxmusic"
    cp "$top"/src/sxmusic/songs/*.mid "$pkg/lib/"
    cp "$top/tools/pkg-icons/music32.txt" "$pkg/lib/icon32.txt"
    cp "$top/tools/pkg-icons/music16.txt" "$pkg/lib/icon16.txt"
    printf 'id=music\nname=Music Player\nversion=1.2\nrun=sxmusic\nterm=no\ncategory=sound\nabout=Plays MIDI songs (.mid) on the sound chip\n' > "$pkg/app.txt"
    "$top/tools/mkpkg.sh" "$pkg" "$SX_STORE_OUT/music.tar"
    rm -rf "$pkg"
fi

# System Update (sxpkg's system=yes package): the kernel, the desktop
# programs and apps of this build and the stock programs we patch (ktcp,
# shutdown), so a card can be brought up to date from the Store instead of
# being written again. Not the settings in /etc or /bootopts, and not the
# user's files. The kernel goes in as lib/linux.new; sxpkg puts it in place
# of /linux last, and only on a card that runs the protected-mode kernel
# (build.sh sets SX_KERNEL to it). The version is the commit time (UTC);
# the card keeps its own in /etc/sxsys.ver.
sysver=$(TZ=UTC git -C "$top" log -1 --format=%cd --date=format-local:%y%m%d.%H%M 2>/dev/null ||
         date -u +%y%m%d.%H%M)
echo "$sysver" > "$root/etc/sxsys.ver"
if [ -n "${SX_STORE_OUT:-}" ]; then
    pkg=$(mktemp -d)
    mkdir -p "$pkg/sys/bin" "$pkg/sys/lib/sxdesk"
    for f in sxdesk sxfiles sxstore sxset sxfract sxbackup sxprint sxpkg nettime usbinfo sxsound nano-x nxterm nxedit \
             nxcalc nxclock nxjpeg nxworld nxmine nxtetris nxselect nxmsg \
             setmouse netsetup ktcp; do
        [ -f "$root/bin/$f" ] && cp -p "$root/bin/$f" "$pkg/sys/bin/"
    done
    cp -p "$root"/lib/sxdesk/* "$pkg/sys/lib/sxdesk/" 2>/dev/null || true
    cp -p "$root/lib/shutdown.bin" "$pkg/sys/lib/"
    if [ "${SX_VARIANT:-pm}" = pm ]; then
        cp "$SX_KERNEL" "$pkg/sys/lib/linux.new"
    fi
    printf 'id=system\nname=System Update\nversion=%s\nsystem=yes\nabout=%s\n' \
        "$sysver" "Kernel, desktop and programs from GitHub; restart afterwards" \
        > "$pkg/app.txt"
    tar --format=ustar --owner=0 --group=0 -C "$pkg" -cf "$SX_STORE_OUT/sxsys.tar" app.txt sys
    echo "System Update $sysver: $(tar -tf "$SX_STORE_OUT/sxsys.tar" | grep -c -v /\$) files"
    rm -rf "$pkg"
fi

# the desktop autostart and the login hint are in /etc/profile
# (patches/elks/0004-boot-to-desktop-and-tmp-ramdisk.patch)
