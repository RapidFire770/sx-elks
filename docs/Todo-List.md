# List of Items needed to improve the OS for the Book386

## Bugs:
- [x] Move to trash does not work with files and folders on the /data partition. Just see the message "Can't move filenamehere to the Trash Delete for good instead?" on every file and folder I have tried. This needs to work as this is where the user will be storing most of their files.
    - Done 2026-12-13 (PR 38): the kernel can now rename and move things on FAT disks and move folders (ELKS renamed by making a link, which FAT and folders can't do). Delete to Trash and Restore of files and folders on /data checked in QEMU on a card with /data and confirmed by Josh on the laptop. Long PC names come back under their short name.
- [x] Some of the terminal software and games displays incorrectly in the desktop terminal application but displays fine at the # prompt. One such program is the "Big Clock" aka ttyclock which displays a nice large green clock at the # prompt but in the desktop terminal it is unreadable because the background goes completely green along with the clock text.
    - Done 2026-12-13 (PR 38): the Terminal now handles colours like the text console (it ignored the "reset colours" codes). Big Clock is readable in QEMU and in all three Terminal looks; confirmed by Josh on the laptop with Big Clock and other programs.
- [x] Calculator application does not accept keyboard input.
    - Done 2026-12-13 (PR 38): digits, . + - * / (keypad too), Enter or =, Backspace, Esc/Delete/C to clear. Checked in QEMU and confirmed by Josh on the laptop.
- [x] Sounds when going down for a shutdown or reboot can get stuck playing on a note until the system shuts off and gets powered off.
    - In progress 2026-12-15 (PR 51): the Music Player held its notes when it was closed by Shut Down (seen in QEMU on the nightly: a note rang on to the end). It now lets them go however it ends, Shut Down stops any note left, and the desktop sounds use their own instrument again after the Music Player. Silent after Shut Down in QEMU. Josh: please try Shut Down and Restart while a song plays.
    - Done 2026-12-15 (PR 51): Josh confirmed on the laptop that no sound is left playing.
- [ ] Reboot has broken at some point again after updates and gets stuck at that BIOS screen again (AMIBIOS, after "Pri Master: 20121107 CF 2GB").
    - In progress 2026-12-15 (PR 51): Restart now resets the whole laptop through the M6117 chipset's watchdog (like switching it off and on) instead of only the processor, which left the other chips as they were. Checked in QEMU with a stand-in for the chipset, and that it falls back to the old way without one. Josh: please try Restart a few times on the laptop.
    - Done 2026-12-15 (PR 51): Josh confirmed on the laptop that Restart works again.
    - Reopened 2026-12-15: Josh says it still hangs at the same screen now and then.
    - In progress 2026-12-15 (PR 55): before the reset the kernel now waits for the CF card to finish writing (it can still be busy after the last writes of the shutdown), and waits longer for it after its own reset. Restart still works in QEMU, with and without the chipset stand-in, and the disk checks clean afterwards. Josh: please try Restart several times, also right after saving a file.
    - 2026-12-15: Josh: the hang is random, even right after a fresh start; the disk light is off, Ctrl+Alt+Del does nothing and waiting doesn't help. So the CF card's writing is probably not the cause.
    - In progress 2026-12-15 (PR 56): Restart now says on the screen how it resets the laptop ("Restarting through the chipset's watchdog.", or why it uses the keyboard controller instead), so a hang can be matched to the way it restarted. All three messages checked in QEMU. Josh: please also try with Pri Slave, Sec Master and Sec Slave set to None in the BIOS setup.

## Features and Software:
### OS
- [x] Look into a way to keep our kernel up to date when new versions are published to the main ELKS operating system release.
    - Done 2026-12-14 (PR 40): tools/upstream-check.sh and a weekly GitHub check every Monday (an issue labelled "upstream" lists new ELKS and Nano-X commits and any of our patches that no longer apply; no issue while we are up to date). Moved to the latest ELKS and Nano-X. The nightly runs ELKS commit 5248831 in QEMU with the 387 still shared; the GitHub check ran green.
- [x] The laptops store will be able to do the update the kernel along with all other software we change and make, but it will have a warning to the user that if anything goes wrong the card will require re-flashing so they should make sure their files are backed up before updating.
    - In progress 2026-12-14 (PR 40): System Update now replaces the kernel (old one kept as /linux.old) plus ktcp and shutdown; the Store warns first. Checked in QEMU (update, restart, clean shutdown). Needs a laptop check: the first update after this still uses the card's old sxpkg, so the kernel goes in on the second update (or after writing the card once).
    - Done 2026-12-14 (PR 40, 41, 42): Josh confirmed on the laptop that the Store's System Update shows the kernel warning and updates the kernel.
- [x] Default wallpaper in new builds to the logo wallpaper as it gives the best performance of the image based backgrounds.
    - Done 2026-12-14 (PR 40): Logo is the default. Seen on the nightly in QEMU.
- [x] Able to set the home / default folder to open to in the file manager 
    - Done 2026-12-14 (PR 40): Files > View > Set as Home Folder, and View > Home Folder to go back. Checked on the nightly in QEMU.
- [x] Trashcan to show on the desktop icon when items are in it and allow the user to right click and empty from the icon. 
    - Done 2026-12-14 (PR 40): the Trash icon shows paper in the bin when the Trash isn't empty; right-click > Empty Trash (Files asks first). Checked on the nightly in QEMU.
- [x] Look into support the USB port for storage if it doesn't already work so it the user can more easily move files to and from the laptop.
    - In progress 2026-12-14 (PR 41): the chip is a CH375B at port 0x260 (from the laptop's DOS CONFIG.SYS). New `usbinfo` command finds it and, with a stick plugged in, shows the stick's size and partitions (read only). Josh: please run `usbinfo` on the laptop with and without a stick and send the output. The USB disk driver comes next.
    - 2026-12-14 (PR 42): on the laptop usbinfo found the chip (version 55, a CH375B) and saw the stick come and go, but starting the stick gave status 51, an old answer read too soon. usbinfo now waits for the stick, resets the USB bus and retries, printing each step. Josh: please run `usbinfo` with a stick in once more after the next System Update.
    - 2026-12-14: with PR 42 usbinfo works on the laptop: the stick starts (status 14) and reads, a 29 GB stick with a GPT partition table. Next: the USB disk driver, which has to read GPT tables too.
    - In progress 2026-12-14 (PR 46): a USB stick driver in the kernel (protected-mode image). It reads GPT and MBR partition tables, so Josh's FAT32 stick should open. Files > View > USB Stick opens the stick (and a "USB Stick" desktop icon can be added); View > Eject USB Stick says when it is safe to pull it out. Checked in QEMU with a stand-in CH375 chip and a GPT FAT32 stick: browsing, copying files both ways (byte-identical on the PC), eject, "No USB stick found" without one, Shut Down with the stick in, both disks clean afterwards. Josh: please try it on the laptop with the stick.
    - Done 2026-12-14 (PR 46): Josh confirmed on the laptop that his stick opens and files copy both ways.
- [x] A backup and restore tool for the users OS settings and files. Can backup to a mounted USB or to a configured software store server that is online.
    - In progress 2026-12-14 (PR 41): new Backup app (desktop icon, Start > Programs) backs up settings (/etc, /bootopts, /root) and /data to the store server, lists the backups and restores one. Checked in QEMU on both images (back up, change and delete files, restore, file dates kept, clean shutdown). Backup to a USB stick comes with the USB driver.
    - 2026-12-14: Josh confirmed backup and restore to the store server on the laptop. Left open for backing up to a USB stick, which comes with the USB driver.
    - In progress 2026-12-14 (PR 47): Backup can also save to a USB stick (choose Server or USB stick at the top). Backups go in sxbackup/ on the stick; Backup opens the stick and closes it again, so it can be pulled out right after. Checked in QEMU with the stand-in USB chip: back up, delete a file, restore it, and the tar file reads fine on the PC. Josh: please try it on the laptop once the USB stick works there.
    - Done 2026-12-14 (PR 47): Josh confirmed backing up to the USB stick on the laptop.
- [x] Programs installed from the store can provide their own desktop and menu icon.
    - Done 2026-12-14 (PR 42): a package can carry lib/icon32.txt (desktop) and lib/icon16.txt (menus and taskbar), drawn with the same colour letters as our own icons; without icon16.txt the small one is made from the big one. The sample Store games and Big Clock have icons. Checked in QEMU on both images (menu, Add Icon, desktop icon, double-click runs it) and on the nightly (installing Invaders from the Store shows its icon in Games).
- [x] Start menu can have sub categories for programs (Games, Office, Development, Accessories, etc.)
    - The software store should sort installable programs into these categories.
    - Done 2026-12-14 (PR 42): the Start menu now has Accessories, Games, Graphics, System (and Development, Internet, Office, Sound, Other once programs are in them) straight in it, as Josh chose. Packages pick theirs with category= in app.txt; the Store lists programs under a heading for each category. Checked in QEMU on both images and on the nightly, including installing from the Store.
- [x] Check into the audio support for the sound chip.
    - Making music player installable from the store app.
    - Possibility of some simple sound effects for the desktop that can make use of the laptops sound. Example: a sound for when an error message occurs or the confirmation for file deletion.
    - Done 2026-12-14 (PR 44): desktop sounds on the FM chip: a chime at start-up, a question sound for Shut Down and Files' Delete, an error sound, and a goodbye on Shut Down. Settings > Desktop > "Play desktop sounds" turns them off; `sxsound` tests the chip. Josh confirmed them on the laptop (the sounds themselves may be changed later).
    - Done 2026-12-14 (PR 45): the Music Player, a Store package (Sound category). It plays MIDI songs (.mid) from /data/music and three samples on the FM chip; Files opens .mid songs in it. Checked in QEMU, and Josh confirmed it installs from the Store and plays the samples on the laptop.
- [x] Print server that runs on a local network PC like the Software Store. Detects connected printers on the PC and software on the Book386 can send a document and its print settings to the server and it will then print it.
    - In progress 2026-12-14 (PR 48): the store server prints when started with --print: it lists the PC's printers (CUPS on Linux and macOS, Windows' own printers) and prints files the laptop sends. On the laptop a Print window (printer, copies, landscape) opens from Files (right-click > Print...) and the Text Editor (File > Print...); `sxprint -t FILE` prints from the Terminal. Checked in QEMU against the server with a stand-in for the printer commands (right printer, copies and landscape reach `lp`). Josh: please try a real printer.
    - 2026-12-14: on Josh's Pi (Alpine) the Print window listed the Brother printer but every print gave "lp: No such file or directory". Most likely cause: CUPS's scheduler (cupsd) isn't running; the printer still shows up because CUPS finds network printers by itself. PR 49: the server now checks for that (and for cups-filters, which text needs), tells the laptop "The PC's printing service (CUPS) isn't running", and prints the commands to fix it. Josh: on the Pi run `lpstat -r`, start cupsd, add cups-filters, then try again.
    - 2026-12-14 evening: cupsd was running; CUPS's log showed the real cause: the Pi can't look up the printer's `.local` network name (Alpine can't), so CUPS couldn't reach it. Adding the printer's IP to `/etc/hosts` on the Pi fixed it (a test page from the Pi printed). PR 50: the server and README now say this when it happens.
    - Done 2026-12-14 (PR 48, 49, 50): Josh printed from the laptop on his Brother printer through the store server on the Pi, from the Text Editor (File > Print...) and from Files (right-click > Print...).

### Needed before new software
- [x] Update all button in the software store if there are multiple updates available.
    - In progress 2026-12-15 (PR 52): Update All button (and Ctrl+U) updates every program with a newer version; a waiting System Update is asked about first and done last. Checked in QEMU: 3 programs updated, Cancel on the System Update warning skipped it.
    - Done 2026-12-15 (PR 52): Josh confirmed it works on the laptop.
- [x] Button to delete a backup from the server or USB from the backup application.
    - In progress 2026-12-15 (PR 53): Backup has a Delete... button (and the Delete key), which asks first. On the server the backup goes to store/backups/deleted (so it can be undone on the PC); on a USB stick it is removed. Checked in QEMU with the server and a USB stick.
    - Done 2026-12-15 (PR 53): Josh confirmed it works on the laptop.
- [x] To be able to scroll left and right in the text editor if the text leaves the screen.
    - In progress 2026-12-15 (PR 53): the view follows the cursor past the right edge (in jumps of 8 columns) and there is a scroll bar under the text (arrows, page clicks, drag). Checked in QEMU with a file of long lines: End, typing past the edge, the arrows, the track and dragging.
    - Done 2026-12-15 (PR 53): Josh confirmed it works on the laptop.
- [x] A song progress bar in the music player for the user to see the progress and can click or drag to a position to go forward or back in a playing song.
    - In progress 2026-12-15 (PR 54): a bar under the song list with a slider, and "0:12 / 0:33" in the status line. Click or drag to jump; Left/Right jump 10 s. Music Player 1.2 in the Store. Checked in QEMU: Right, Left and a drag all jump to the right time, and the sound goes on after each jump.
    - Done 2026-12-15 (PR 54): Josh confirmed it works on the laptop.
- [ ] Right clicking in the start menu to add icons to desktop.
    - In progress 2026-12-15 (PR 55): right-click a program in the Start menu for Open or Add to Desktop ("On the Desktop already" if it has one); the icon goes in the first free place. Checked in QEMU with a built-in program (Tetris) and a Store one (pong).
- [x] Maximize button should work for the software store.
    - In progress 2026-12-15 (PR 52): the Store can be maximized and resized; the list grows to fit. Checked in QEMU.
    - Done 2026-12-15 (PR 52): Josh confirmed it works on the laptop.
- [ ] File manager ability to select multiple files to copy, move, delete and to create and extract tar files.
    - In progress 2026-12-15 (PR 56): select several by dragging over them, clicking their icons, Space (marks and moves down) or Edit > Select All; Esc or a plain click clears. Cut, Copy, Paste, Delete (one question for all) and Copy/Move to Other Pane work on all of them; Paste works between Files windows too. File > Make Tar File... (or right-click) packs them into a .tar; a .tar that isn't a program package unpacks with a double-click or Extract Here. Checked in QEMU on the root disk and /data (copy, move across disks, Trash, tar both ways; disk checks clean).
- [ ] Ability to overwrite an existing file of the same name when copying or moving. Should pop up and ask the user if they want to overwrite the existing file.
    - In progress 2026-12-15 (PR 56): a name that is already there asks "Replace it?" with Yes, Yes to All, No and Cancel (a folder is replaced with everything in it). Unpacking a tar asks too, when it would replace something. Checked in QEMU: Yes, Yes to All, No and Cancel each did the right thing.
- [x] A scroll bar in the software store for a mouse without a scroll wheel.
    - In progress 2026-12-15 (PR 52): the list has a scroll bar (arrows, page clicks, drag the slider, hold to repeat). Checked in QEMU.
    - Done 2026-12-15 (PR 52): Josh confirmed it works on the laptop.

### Software Store - New Software
- [ ] Office (Word Processor, Spread Sheets)
- [ ] Image Editor / Paint Program (Not sure how well this can work with the way the desktop enviroment currently does major screen redrawing / refreshing)
- [ ] Simple web browser that can search using https://frogfind.com or our own similar hosted web search tool that converts webpages down to a readable state on the laptop.

## Other Items:
- [ ] Screenshots for the README
- [ ] Check into how ELKS BASIC works and document it. I cannot figure out how to write and run any programs as it doesn't seem to work anything like the C64 BASIC I have knowledge of. Once I have the BASIC program open I cannot exit it with typing exit or quit and using CTRL+C doesn't work either. So when in the desktop I have to hit the X on the title bar of the terminal application but if I am at the # prompt I have to force a reboot to get back to a working system.
- [ ] Possibly merge the store server, print server and web search tool into one piece of software that the user can launch with whichever options enabled that they want to host.

## Less important - To be done at a later time
- [ ] Software store and CF card flash tool to allow choosing between nightly build or stable releases once we have a stable release.
- [ ] On a fresh CF card flash at boot have the user create a username and password. Possible login screen for making and logging in as multiple users.
    - Prompt user for their password for sudo when needed to modify or install things they don't have permission for.
    - They need to be able to create and store files and folders in the data partition without needing sudo permissions.
    - Settings option / user tab where they can see their user info and change their password.