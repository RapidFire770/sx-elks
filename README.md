This repo has been archived due to performance issues with the desktop environment. A new project has been started under [SX-LINUX](https://github.com/RapidFire770/sx-linux)

# SX-ELKS

ELKS with a Nano-X desktop, made for the Book386, a pocket laptop with a
386SX/40, 16 MB of RAM, a Cirrus GD542x VGA chip, OPL3 sound, an NE2000
network chip and a serial touchpad on COM2. It should run on any 386 PC
with VGA and a serial mouse.

SX-ELKS is a set of patches, configuration and programs on top of
[ELKS](https://github.com/ghaerr/elks) and
[Microwindows/Nano-X](https://github.com/ghaerr/microwindows), pinned to
known commits in `versions.env`.

Status: phase 1 (desktop shell). Nightly images build in GitHub Actions and boot on the Book386.

## Getting an image

Every push to `main` builds two 64 MB images and attaches them to the
[nightly release](https://github.com/RapidFire770/sx-elks/releases/tag/nightly):

- `sx-elks-hd64.img`, the main image for the Book386. It runs the ELKS
  protected-mode kernel (`CONFIG_286_PMODE`): programs are loaded into
  extended memory, so the desktop can use all 16 MB instead of the first
  640 KB, and up to 20 processes and about 10 desktop programs run at once.
  Each program is still limited to 64 KB of data. There is no BIOS disk
  driver: the root is `/dev/cfa1` on the direct ATA/CF driver. Protected
  mode is experimental upstream and has no memory protection yet.
- `sx-elks-rm-hd64.img`, the same system on the 8086 real-mode kernel and
  BIOS disk driver. Programs share the first 640 KB (about 6 desktop
  programs). Use it in the 86Box test VM, whose XTIDE disk card the
  protected-mode kernel likely can't reach, or as a fallback.

To write it to a CF card for the laptop (Linux; asks before writing and
checks the card afterwards):

```sh
tools/flash-card.sh                # newest nightly; or: tools/flash-card.sh my.img
```

To try it in the Book386 86Box test VM:

```sh
tools/fetch-image.sh                       # keeps the old disk as hda.img.prev
cd ~/Documents/Programming/Book386 && ./run.sh book386-generic
```

`tools/fetch-image.sh` fetches the real-mode image; `SX_VARIANT=pm
tools/fetch-image.sh` fetches the main one.

It boots straight to the desktop. Ctrl+A, or Start > Shut Down... >
"Close the desktop", leaves it for a `#` prompt; `sxdesk` starts it again.

## Building

On Linux (Ubuntu 22.04 or similar):

```sh
sudo apt-get install texinfo libncurses5-dev libelf-dev ncompress nasm
./build.sh            # first run also builds the ia16-elf-gcc cross compiler
./build.sh image      # later: rebuild the image only
```

The image lands in `out/`. `SX_VARIANT=rm ./build.sh` builds the real-mode image.

## Layout

Working on SX-ELKS? Read [AGENTS.md](AGENTS.md) first: toolchain, testing,
hardware facts, pitfalls and the project's rules.

| Path | What |
| --- | --- |
| `versions.env` | upstream ELKS and Microwindows commits |
| `patches/elks/`, `patches/microwindows/` | our changes to upstream, applied in name order |
| `overlay/` | files copied over the stock root filesystem (`/bootopts`, `bin/shutdown`, `bin/setmouse`) |
| `src/` | our own programs, one folder each (`sxdesk` is the desktop) |
| `tools/post-install.sh` | puts `overlay/` into the root tree during the image build |
| `tests/qemu-harness.py` | boots an image headless in QEMU, types keys, takes screenshots |
| `tools/fetch-image.sh` | download the nightly image into the 86Box VM |
| `tools/elks-remote.py` | run commands on / copy files to a networked SX-ELKS machine (telnet + FTP) |
| `tools/flash-card.sh` | write the newest image (or a local one) to a CF card: lists only removable disks, asks you to confirm, verifies, adds the data partition, ejects |
| `tools/expand-card.sh` | add a FAT32 data partition (mounted on `/data`) to the rest of a written CF card |
| `tools/mkpkg.sh` | make a program package for `sxpkg` from a folder (`app.txt`, `bin/`, `lib/`) |
| `patches/elks-viewer/` | bmpview fix, for when the OpenWatcom image viewers are added to the build |

## Startup and memory

- The console logs in as root by itself and the first login after boot
  starts the desktop (`sxdesk`). Leaving the desktop gives a `#` prompt;
  `exit` there logs in again without the desktop. To boot to the prompt
  instead, uncomment `desktop=off` in `/bootopts`. Telnet logins never
  start the desktop.
- The 16 MB is used: the kernel loads into the HMA (`hma=kernel`), the disk
  cache is 1 MB of extended memory (`xms=on`, `xmsbuf=1024`) instead of 64K
  of the 640K, and `/tmp` is a 2 MB RAM disk in extended memory, empty at
  every boot (`tmpdisk=` in `/bootopts` sets the size in K, `0` keeps `/tmp`
  on the card). In QEMU this leaves 386K of the 540K free with the desktop
  up, against 276K before.
- `meminfo` shows conventional (Main) and extended (XMS) memory use, `df`
  shows the RAM disk.

## Desktop

`sxdesk` (in `src/sxdesk/`) is a Windows 95 style shell for Nano-X:

- Desktop with icons; double-click to open (Terminal, Files, Text Editor,
  Calculator, Image Viewer, Minesweeper, Store, Trash). Arrow keys and Enter
  work after clicking the desktop; Space opens the Start menu. Drag an icon
  to move it (onto another icon to swap them). Right-click the desktop for
  Add Icon (any program, installed ones too) and Line Up Icons, or an icon
  for Remove from Desktop. The icons are kept in `/etc/sxdesk.icons`
  ("column row name" lines; delete the file for the starting set).
- Wallpaper: Logo (default, the quickest to draw), the Earth on a starry
  black desktop, Mountains (a full-screen night scene), or none. Wallpapers are `.sxw` files in
  `/lib/sxdesk/`, made by `src/sxdesk/mkwall.py` and `mkart.py` (16
  colours, drawn straight from the file so they use almost no memory).
- Taskbar with a Start button, a button for each open window, free memory
  and a 12-hour clock. Click the clock for a calendar; right-click it for
  Adjust Date/Time. Click a window's button to bring it to the front;
  click it again to minimize it; click it once more to restore it.
- Start menu: a submenu for each kind of program that has programs in it
  (Accessories, Development, Games, Graphics, Internet, Office, Sound,
  System, Other), then Settings (opens the Settings program at a page),
  Help, Run..., and Shut Down... with Shut down, Restart, or Close the
  desktop. Programs installed from the Store go in their own category,
  after a line below the built-in ones. Arrow keys, Enter and Esc work in
  it. Right-click a program in it for Open or Add to Desktop (the icon
  goes in the first free place).
- Run...: type a program name. Names starting with `nx` (graphical
  programs) start directly; anything else (`ls -l`, `vi notes.txt`) opens a
  Terminal and runs it there.
- Settings (`sxset`, Start > Settings, or `sxset desktop|colors|terminal|mouse`):
  - Desktop: wallpaper and desktop colour, with a small picture of the
    screen (`/etc/sxdesk.wall`, `/etc/sxdesk.color`), and whether the
    desktop plays sounds (`/etc/sxdesk.sound`, on unless it says `off`).
  - Colors: colour scheme for title bars and highlights, with a preview
    (`/etc/sxdesk.theme`). The new `GrSetSysColor` request
    (`patches/microwindows/0011-set-sys-color.patch`) changes the colours
    in the server, and open windows are repainted.
  - Terminal: Black on white (default), White on black, or Green on black
    (`/etc/nxterm.look`), used by Terminals opened afterwards.
    `NXTERM_LOOK=green nxterm` overrides it.
  - Mouse: touchpad, PS/2 mouse or both, from the next restart (runs
    `setmouse`, which edits `/bootopts`).

  - Date & Time: date, time, time zone (the `TZ=` line in `/bootopts`;
    ELKS reads whole hours only, so summer time is a check box), and
    whether to set the clock from the internet when the desktop starts
    (`/etc/sxdesk.nettime`), or now. The hardware clock is kept in UTC.

  OK saves and closes, Apply saves, Cancel closes. sxset tells the desktop
  to read the files again with SIGUSR1 (sxdesk puts its process id in
  `SXDESK_PID`).
- Files (`sxfiles [folder]`, desktop icon or Start > System): a file
  manager with File, Edit and View menus, an Up button, the folder's path
  (click it, or Ctrl+L, to type a folder), tabs (the "+" tab or Ctrl+T),
  and a list with icons, names and sizes. Double-click opens: a folder in
  place, a text file in the Text Editor, a `.jpg` in the Image Viewer, a
  `.sh` script or a text-mode program in a Terminal, an `nx`/`sx` program
  directly. Right-click a file for Open, Open with Text Editor, Cut, Copy,
  Delete, Rename, Make Tar File... and Properties (a `.tar` package:
  Install Program; any other `.tar`: Extract Here, or double-click it);
  right-click empty space for Paste, New
  Folder, New Text File, Open Terminal Here and Refresh. Copy and Move work
  on whole folders. Select several by dragging over them, clicking their
  icons, Space (marks one and moves down) or Edit > Select All; Esc or a
  plain click clears the marks. Cut, Copy, Paste, Delete, Make Tar File
  and Copy/Move to Other Pane then work on all of them, and Paste works in
  another Files window too. When a name is already there, Files asks:
  Yes, Yes to All, No or Cancel. View > Two Panes (off at first, remembered in
  `/etc/sxfiles.panes`) shows two folders side by side, with Copy/Move to
  Other Pane; Tab switches panes. View > Set as Home Folder makes the
  folder shown the one Files opens in (for example `/data`; kept in
  `/etc/sxfiles.home`), and View > Home Folder goes back to it.
- Trash: Delete in Files moves things to a trash folder on the same disk
  (`/trash`, or `/data/trash` for the data partition; each item kept under
  a number with a `.inf` file saying where it came from). The desktop's
  Trash icon or View > Trash shows them by name: right-click to Restore or
  Delete for Good, or File > Empty Trash. The desktop's Trash icon shows
  paper in the bin while anything is in the Trash; right-click it for Empty
  Trash (Files opens on the Trash and asks first). The `/tmp` RAM disk has no Trash,
  so Files says when a delete there can't be undone. Space in the Trash is
  only freed when it is emptied.
- Rename and move work on the data partition and for folders
  (`patches/elks/0019`): ELKS used to rename by making a link and removing
  the old name, which FAT and folders can't do. ELKS writes only short
  (8.3) names on FAT, so a file with a long name from a PC loses its long
  name when it is renamed, moved or put in the Trash; Restore brings it back
  under a short name ("My Notes.txt" comes back as "MyNotes.txt").
  Files with long names from a PC can now also be deleted.
- Every window gets Win95 colours and title bars (bold title, minimize and
  [X] buttons) from `patches/microwindows/0002-win95-window-look.patch` and
  `0004-win95-minimize.patch`. Programs that can be resized (Files, Text
  Editor, Terminal) maximize with the middle button or resize by dragging the
  bottom-right corner; for the others it is greyed out.
  `0003-sx-app-looks.patch` gives the Terminal and Text Editor white typing
  areas and plain window titles.
- Terminal (`nxterm`): resizes and maximizes (up to 106 x 34 characters;
  ELKS programs still see 80 x 25, but the shell's output wraps at the new
  width). Lines that scroll off the top are kept (about 300 lines, text only):
  scroll back with the scroll bar or the mouse wheel; a key or new output goes
  back to the bottom. Drag to select text, right-click for Copy and Paste.
  Colours work the way the ELKS text console does them, so text programs
  such as Big Clock (`ttyclock`) look the same as at the `#` prompt
  (`patches/microwindows/0022`).
- Text Editor (`nxedit`): lines longer than the window scroll sideways.
  The view follows the cursor (it jumps 8 columns at a time, since each
  move redraws the text), and the scroll bar under the text moves it with
  the mouse: arrows, a click beside the slider for a page, or drag the
  slider (`patches/microwindows/0025`).
- Calculator (`nxcalc`): click the buttons or type: digits, `.`, `+ - * /`
  (also on the keypad), Enter or `=` for the result, Backspace to rub out a
  digit, Esc, Delete or `C` to clear.

The icons are pixel art drawn by `src/sxdesk/gen_icons.py`, which writes
`icons.h` (one letter per pixel, so small fixes can be made by hand). The old
desktop, `nxdsktop`, is still on the card.

## Book386 fixes included

- The desktop always starts: a stale `/tmp/nxsock` left by a crash is deleted at boot.
- `shutdown`, `reboot` and `poweroff` close the desktop first, so the screen returns to text mode.
- The root filesystem is checked and repaired at boot (`fsck -a`), and the disk cache is flushed every 30 s.
- Ctrl+A closes the desktop and returns to the shell, whatever the mouse is doing.
- If the desktop stops answering altogether (the mouse doesn't move and Ctrl+A does
  nothing), Ctrl+Alt+Backspace is the emergency key. The kernel lists every
  process in its log and stops the desktop's programs, and the `#` prompt comes
  back. `dmesg` then shows the list, which says what was stuck. Press it twice to
  force them. If nothing happens, the kernel itself has stopped. A kernel panic
  also sounds a steady tone from the speaker, because the panic text can't be
  seen while the desktop is on screen.
- Ctrl+Alt+Del restarts the computer with either Delete key, on the protected mode
  kernel too.
- Restart (and `reboot`, Ctrl+Alt+Del) resets the whole laptop, the way turning it
  off and on does, so the BIOS always starts cleanly. Its last line on the
  screen says how: "Restarting through the chipset's watchdog.", or why it
  uses the keyboard controller instead.
- No sound is left playing through Shut Down or Restart, even if the Music
  Player was playing.
- The touchpad (COM2) and an external PS/2 mouse work at the same time.
  `setmouse touchpad` or `setmouse ps2` limits the desktop to one of them;
  `setmouse both` goes back to the default. If no mouse can be opened the
  desktop still starts, keyboard only.
- Pointer speed: `MOUSE_SCALE` (default 3) and `MOUSE_THRESH` (default 2)
  in `/bootopts`, or to try values: `MOUSE_SCALE=4 MOUSE_THRESH=1 nxstart`.
- The PS/2 mouse driver waits long enough for a real keyboard controller
  (it was only tested on emulators upstream). `dmesg | grep psaux` shows
  whether the mouse answered.
- A PS/2 wheel mouse's wheel scrolls Files, the Store, the Text Editor and
  Settings' drop-down lists (`dmesg` shows "PS/2 mouse enabled, wheel").
  Programs get it only if they select `GR_EVENT_MASK_WHEEL`, so the older
  ones don't take the wheel for a click.

## Programs

- `fputest`: checks whether a 287/387 coprocessor is present and gives
  correct results. Run `fputest` from the shell; it prints PASS or FAIL.
- The kernel shares a 287/387 between programs (`patches/elks/0016`): it
  keeps each program's coprocessor state and swaps it in when that
  program next uses the coprocessor, so several can use it at once. At
  boot `dmesg` shows "Math coprocessor found, shared between programs".
- Fractal (`sxfract`, Start > Graphics): draws the Mandelbrot set and
  shows how long it took. The 387 and Software buttons draw it again
  with the coprocessor or with the compiler's software floating point,
  to compare them. Click to zoom in, right-click to zoom out; a click
  while it draws stops it.

- `nicinfo`: finds the RTL8019AS network chip and prints its I/O port, IRQ
  and MAC address, plus the `ne0=` line for `/bootopts`. Warns if the IRQ
  clashes with the touchpad (3) or the PS/2 mouse (12).
- `netsetup`: network on/off at boot, and chip detection (see below).
- Desktop sounds: the FM sound chip (AdLib compatible, port 0x388) plays a
  short tune when the desktop starts, a note when Shut Down or Files' Delete
  asks a question, a low note when Files shows an error, and a falling tune
  when shutting down. The chip plays each note by itself, so nothing waits
  for it. Without the chip the desktop is just quiet.
- `sxsound`: looks for the FM chip, says whether it is an OPL2 or OPL3 and
  plays a chord; `sxsound NAME` plays one of the desktop sounds (`sxsound
  list` names them), even when they are turned off. `sxsound off` stops any
  note still playing.
- `usbinfo`: looks for the CH375B USB chip at port 0x260 (`usbinfo 0x250`
  tries another port, `usbinfo all` the ones other laptops use), prints its
  version, and with a USB stick plugged in, the stick's size and
  partitions. It only reads. It is the first step towards a USB disk
  driver.

### Installing programs on the data partition

The SX-ELKS partition can't grow past 64 MB (a MINIX v1 limit), so extra
programs go on the FAT32 data partition, `/data`, which `flash-card.sh`
adds on the rest of the card. `sxpkg` installs them from a package (a tar
file):

- `sxpkg install FILE.tar` (or right-click the file in Files > Install
  Program, or double-click it): shows what it is, asks, and copies the
  programs to `/data/bin` (on `PATH`) and their other files to
  `/data/lib/<id>/`. Installing a newer package of the same program
  updates it.
- `sxpkg remove ID` and `sxpkg list`.
- What is installed is in `/data/apps/<id>.app`. The Start menu lists it
  in its category (text programs open in a Terminal); sxpkg tells the
  desktop to read the list again.
- `/root/pong.tar` is a sample package (the text-mode Pong game) to try it.
- Packages are made with `tools/mkpkg.sh DIR OUT.tar`. DIR holds `app.txt`
  (`id=pong`, `name=Pong`, `run=pong`, `term=yes`, `version=1.0`,
  `category=games`, `about=...`), `bin/` and maybe `lib/`. Every name must
  be 8.3 and lower case, because FAT on ELKS only makes short names.
- `category=` is one of `accessories`, `development`, `games`, `graphics`,
  `internet`, `office`, `sound`, `system`; anything else, or none, puts the
  program under Other.
- A package can bring its own icons: `lib/icon32.txt` for the desktop and
  `lib/icon16.txt` for menus and the taskbar. Each is a picture made of
  letters, one per pixel, 32 (or 16) lines of 32 (or 16): `.` is
  transparent, and `k b g t r m o l d B G C R M y w` are the 16 colours
  (black, navy, green, teal, maroon, purple, brown, light gray, dark gray,
  blue, lime, cyan, red, magenta, yellow, white). Without `icon16.txt` the
  small icon is made from the big one. `tools/pkg-icons/` has the sample
  packages' icons, drawn by `src/sxdesk/gen_icons.py`.

### Software store

The Store (desktop icon, or Start > System > Store) installs, updates and
removes programs from a folder of packages on another computer on your
network. It lists the programs by category, each with its version and size,
and says which ones are installed or have an update; Install / Update /
Remove use `sxpkg`.

- **Update All** (or Ctrl+U) updates every installed program that has a
  newer version, one after another. If a System Update is waiting too, it
  asks about that one first and does it last; Cancel updates only the
  programs.
- The list has a scroll bar, so it works without a wheel mouse: click the
  arrows, click above or below the slider for a page, or drag the slider.
  Holding an arrow keeps scrolling.
- Maximize (or drag the window's edge) shows more of the list at once.

On the PC (needs Python 3):

```sh
python3 tools/store-server.py store --github   # port 8386, prints the address
```

`--github` downloads the latest nightly packages from GitHub into `./store`
at start, and again when the Store asks for the list (at most every 10
minutes); your own packages in the folder are kept. Without it the server
just serves the folder (the same packages are in the nightly release's
`sx-elks-store.tar.gz`).

**System Update.** The packages include `sxsys.tar`, shown in the Store as
System Update with the build's version (`YYMMDD.HHMM` of the commit). It
replaces the kernel (`/linux`), the desktop programs and apps on the card
(`/bin`: sxdesk, Files, Store, Settings, sxpkg, Nano-X and the nx programs,
`ktcp`, `/lib/shutdown.bin`, `/lib/sxdesk` wallpapers) with the ones from
that build; restart afterwards. Because it replaces the kernel, the Store
warns first: if the power goes off while it runs, the card may not start
and has to be written again, so copy your files somewhere safe before
updating. The kernel is replaced last, and the one before is kept as
`/linux.old`. A card running the real-mode image keeps its kernel (the
update carries the protected-mode one). `/bootopts` and your settings in
`/etc` are left as they are, so changes to the boot setup still need the
card written again. The card's own version is in `/etc/sxsys.ver`. A System Update can't be removed.

On the laptop, open the Store, press Server... and type the PC's address
(for example `192.168.1.20`; `:8386` is added). It is kept in
`/etc/sxstore.conf`.

- Put your own packages in the folder: `.tar` files from `tools/mkpkg.sh`,
  or package folders (with `app.txt`, `bin/`, `lib/`), which the server
  packs when the list is asked for. Raise `version=` to offer an update.
- The list is `http://PC:8386/index.txt`, one line per package:
  `id|version|name|KB|file|about|category`.
- A package can't replace a program in `/data/bin` that another package
  installed.

### Music Player

A Store package (Store > Sound > Music Player): it plays MIDI songs
(`.mid`, the small music files of PC games and keyboards) on the FM sound
chip. Start > Sound > Music Player lists the songs in `/data/music` (put
yours there) and three samples that come with it (Ode to Joy, Greensleeves,
the Minuet in G). Double-click a song or press Play (Enter); Stop (Esc);
Next (N). It goes on to the next song by itself. Double-clicking a `.mid`
in Files plays it in the open player, or opens one.

The bar under the list shows how far the song has got, and the status line
its time and length (`0:12 / 0:33`). Click the bar or drag its slider to
jump forward or back; Left and Right jump 10 seconds. A jump reads the
song again from the start without sound, so a long song can take a moment.

It has 9 voices, the 16 General MIDI instrument families as FM sounds made
for it, and a drum kit for MIDI channel 10, so songs sound like an old
AdLib card, not like the original instruments. `sxmusic -t FILE.mid`
plays a song in the Terminal, without the window.

### USB stick

The laptop's USB port (a CH375B chip) can read and write a USB stick with
a FAT or FAT32 partition, the way PCs format them (GPT or the older MBR
partition table both work). Only the protected-mode image has the driver.

- Plug the stick in, then open it: Files > View > USB Stick, or a "USB
  Stick" desktop icon (right-click the desktop > Add Icon > USB Stick).
  Files mounts it on `/usb` and shows it. Copy files to and from it like
  any other folder.
- Before you pull it out: Files > View > Eject USB Stick. That writes
  everything still waiting to go to the stick and says when it can come
  out. Shut Down also puts everything on it first.
- From the Terminal: `mount /dev/usba1 /usb` (`usba2`.. for other
  partitions, `usba` for a stick with no partition table), then `sync` and
  `umount /usb` before pulling it out.
- Like `/data`, names are 8.3 when written (long names from a PC show cut
  to 14 characters). The chip moves one 512-byte sector at a time, so big
  files take a while.

### Backup

Backup (desktop icon, or Start > System > Backup) copies your settings and
files to the PC that runs the store server, or to a USB stick, and puts
them back. Choose Server or USB stick at the top. The server is the same
one the Store uses.

- **Settings** is `/etc`, `/bootopts` and the home folder `/root`. **Files**
  is everything on the data partition `/data`, except the Trash.
- Back Up Now sends one tar file to the server, which keeps it in
  `store/backups/` as `YYMMDD-HHMM.tar` (the laptop's date and time). An
  older backup is never overwritten. The list shows the backups on the
  server, newest first.
- Restore... (or Enter on a backup) asks first, then puts every file from
  that backup back where it was, with the date it had. Files with the same
  name are replaced; other files are left alone. Restart afterwards so the
  desktop and the boot setup use the restored settings.
- Delete... (or the Delete key on a backup) asks first, then takes the
  backup out of the list. On the server it is moved to
  `store/backups/deleted/`, so a slip can still be undone on the PC (empty
  that folder by hand); on a USB stick the file is removed.
- A backup is a plain tar file, so you can open it on the PC too
  (`tar -tvf store/backups/261214-0031.tar`).
- Restore only writes into `/etc`, `/bootopts`, `/root` and `/data`, so a
  damaged or strange tar file can't overwrite the programs.

On a USB stick (protected-mode image only), a backup is
`sxbackup/MMDDHHMM.tar` (the stick takes 8.3 names; the list shows the full
date from the file). Backup opens the stick by itself and closes it again
when it is done, so the stick can be pulled out as soon as the status line
says so. If the stick fills up, the half-written backup is deleted.

### Printing

The laptop prints on a printer of the PC that runs the store server. Start
the server with `--print` (it is off unless you ask, so nobody else on the
network can print through it):

```sh
python3 tools/store-server.py store --github --print
```

It lists the printers it found when it starts. On Linux and macOS those
are the CUPS printers (`lpstat -e`); on Windows, the printers in Settings.

On Linux, CUPS must be installed **and running**, with `cups-filters` for
text files. A printer on the network can show up in `lpstat -e` even while
CUPS is stopped, but nothing prints then. The server says what is missing
when it starts. On Alpine (for example a Raspberry Pi):

```sh
sudo apk add cups cups-client cups-filters
sudo rc-service cupsd start && sudo rc-update add cupsd
lpstat -r                          # "scheduler is running"
lp -d PRINTER /etc/hostname        # a test page from the PC itself
```

(Debian/Ubuntu: `sudo apt install cups cups-filters`, then
`sudo systemctl enable --now cups`.) If the network printer still won't
print, add it to CUPS for good:
`sudo lpadmin -p NAME -E -v ipp://PRINTER-ADDRESS/ipp/print -m everywhere`.

If `lp` still says "No such file or directory", look at the end of CUPS's
log (`sudo tail /var/log/cups/error_log`). "Unable to connect to
NAME.local ... Name does not resolve" means the PC can't look up the
printer's network name; Alpine can't look up `.local` names at all. Give
the printer a fixed IP address in your router and tell the PC its name:

```sh
echo 'PRINTER-IP NAME.local' | sudo tee -a /etc/hosts
```

- On the laptop: right-click a file in Files > **Print...**, or in the Text
  Editor File > **Print...** (it saves the file first). The Print window
  shows the PC's printers with the default one chosen, the number of
  copies (- and +) and Landscape. Print sends the file to the PC, says
  which printer took it and closes.
- Text files print as they are. Pictures and other files are printed by
  the PC's own programs (CUPS knows most picture types; on Windows the
  program that opens that kind of file prints it).
- From the Terminal: `sxprint -l` lists the printers, `sxprint -t FILE`
  prints on the default one (`-P name` for another, `-n 2` for copies,
  `-L` for landscape).
- At most 4 MB per file. Landscape is not offered for text files on
  Windows.

## Network and remote access

The Book386 has an RTL8019AS (NE2000) on its RJ45 port. ELKS drives it as
`ne0` and runs `telnetd` and `ftpd` when networking starts. There is no ssh,
so keep it on a trusted home network and give root a password (`passwd`).

Networking is on by default, set for the Book386's chip (IRQ 9, port 0x300),
using DHCP. Plug in the cable and boot; `netsetup` shows the address.

- `netsetup on` / `netsetup off`: start networking at boot, or not.
- `netsetup detect`: find the chip's IRQ and port with `nicinfo` and save
  them (for other machines; run `net stop` first).
- A fixed address instead of DHCP: set `LOCALIP=`, `GATEWAY=` and
  `NETMASK=` in `/bootopts`.

From another machine on the network, `tools/elks-remote.py` logs in over
telnet and runs commands, and copies files with FTP:

```sh
tools/elks-remote.py 192.168.1.50 run 'dmesg | tail' 'nicinfo'
tools/elks-remote.py 192.168.1.50 put myprog /root/myprog
tools/elks-remote.py 192.168.1.50 get /bootopts bootopts.txt
```

Set `ELKS_PASS` if root has a password.

## nettime

`nettime [-n] [-q] [host]` (in `src/nettime/`) sets the clock from the
internet. ELKS's network stack gives programs TCP only, so it can't use NTP
(UDP); it asks a web server (`google.com`, or the name in
`/etc/nettime.host`) for its header and reads the `Date:` line, which is UTC
to the second, then writes the hardware clock with `clock -w -u`. The
desktop runs it at start when the network is up (Settings > Date & Time).

## License

ELKS and Microwindows are under their own licenses (GPL and MPL/GPL).
Our own files are under the GPL v2, the same as ELKS.
