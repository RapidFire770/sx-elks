# SX-ELKS

ELKS with a Nano-X desktop, made for the Book386, a pocket laptop with a
386SX/40, 16 MB of RAM, a Cirrus GD542x VGA chip, OPL3 sound, an NE2000
network chip and a serial touchpad on COM2. It should run on any 386 PC
with VGA and a serial mouse.

SX-ELKS is a set of patches, configuration and programs on top of
[ELKS](https://github.com/ghaerr/elks) and
[Microwindows/Nano-X](https://github.com/ghaerr/microwindows), pinned to
known commits in `versions.env`.

Status: phase 0, setting up the build. Nothing here has been built yet.

## Getting an image

Every push to `main` builds `sx-elks-hd64.img` (64 MB) and attaches it to the
[nightly release](https://github.com/RapidFire770/sx-elks/releases/tag/nightly).

To try it in the Book386 86Box test VM:

```sh
tools/fetch-image.sh                       # keeps the old disk as hda.img.prev
cd ~/Documents/Programming/Book386 && ./run.sh book386-generic
```

Log in as `root` and run `nxdsktop`.

## Building

On Linux (Ubuntu 22.04 or similar):

```sh
sudo apt-get install texinfo libncurses5-dev libelf-dev ncompress nasm
./build.sh            # first run also builds the ia16-elf-gcc cross compiler
./build.sh image      # later: rebuild the image only
```

The image lands in `out/`.

## Layout

| Path | What |
| --- | --- |
| `versions.env` | upstream ELKS and Microwindows commits |
| `patches/elks/`, `patches/microwindows/` | our changes to upstream, applied in name order |
| `overlay/` | files copied over the stock root filesystem (`/bootopts`, `bin/shutdown`, `bin/setmouse`) |
| `src/` | our own programs, one folder each |
| `tools/post-install.sh` | puts `overlay/` into the root tree during the image build |
| `tests/qemu-harness.py` | boots an image headless in QEMU, types keys, takes screenshots |
| `tools/fetch-image.sh` | download the nightly image into the 86Box VM |
| `tools/expand-card.sh` | add a FAT32 data partition (mounted on `/data`) to the rest of a written CF card |
| `patches/elks-viewer/` | bmpview fix, for when the OpenWatcom image viewers are added to the build |

## Book386 fixes included

- The desktop always starts: a stale `/tmp/nxsock` left by a crash is deleted at boot.
- `shutdown`, `reboot` and `poweroff` close the desktop first, so the screen returns to text mode.
- The root filesystem is checked and repaired at boot (`fsck -a`), and the disk cache is flushed every 30 s.
- `setmouse ps2` or `setmouse touchpad` picks the mouse for the desktop.

## Programs

- `fputest`: checks whether a 287/387 coprocessor is present and gives
  correct results. Run `fputest` from the shell; it prints PASS or FAIL.

## License

ELKS and Microwindows are under their own licenses (GPL and MPL/GPL).
Our own files are under the GPL v2, the same as ELKS.
