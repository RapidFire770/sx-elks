/*
 * usbinfo - find the Book386's CH375B USB chip and the USB stick in it.
 *
 * The CH375B is a USB host chip with a simple 8-bit bus interface: two
 * I/O ports, data at base+0 and commands at base+1 (pin A0). It speaks
 * USB mass storage itself, so a program (or a future ELKS disk driver)
 * only sends "read sector N" and takes the data in 64-byte pieces. On
 * pocket 8086/386 laptops like this one it sits at port 0x260 and is
 * polled (no IRQ); bit 7 of the command port is the chip's INT# line.
 *
 *   usbinfo            look at port 0x260 (where the Book386 has it)
 *   usbinfo 0x250      look at another port
 *   usbinfo all        try the ports other laptops use too
 *
 * For each port: CHECK_EXIST (the chip answers the inverted byte), the
 * chip version, then USB host mode. With a stick plugged in it also
 * initialises the stick, prints its size and reads sector 0, showing the
 * partition table (what /data-style FAT partitions are on it). It only
 * reads from the stick, never writes.
 *
 * Commands and codes are from WCH's CH375 datasheet.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __ia16__
static unsigned char inb(unsigned port)
{
	unsigned char v;
	__asm__ volatile ("inb %%dx,%%al" : "=a" (v) : "d" (port));
	return v;
}

static void outb(unsigned char v, unsigned port)
{
	__asm__ volatile ("outb %%al,%%dx" : : "a" (v), "d" (port));
}
#else			/* host build: compile check only */
static unsigned char inb(unsigned port) { (void)port; return 0xff; }
static void outb(unsigned char v, unsigned port) { (void)v; (void)port; }
#endif

/* commands */
#define CMD_GET_IC_VER	0x01
#define CMD_CHECK_EXIST	0x06
#define CMD_SET_USB_MODE 0x15
#define CMD_GET_STATUS	0x22
#define CMD_RD_USB_DATA	0x28
#define CMD_DISK_INIT	0x51
#define CMD_DISK_SIZE	0x53
#define CMD_DISK_READ	0x54
#define CMD_DISK_RD_GO	0x55

/* answers */
#define CMD_RET_SUCCESS	0x51
#define USB_INT_SUCCESS	0x14
#define USB_INT_CONNECT	0x15
#define USB_INT_DISCONNECT 0x16
#define USB_INT_DISK_READ 0x1d
#define USB_INT_DISK_ERR 0x1f

/*
 * Only 0x260 by default: the laptop's DOS driver is set to it, and
 * writing probe bytes to other ports could upset other cards.
 */
static const unsigned ports[] = {
	0x260, 0x250, 0x270, 0x240, 0x280, 0x290, 0x2a0, 0x2b0, 0
};

static unsigned base;
static unsigned char sector[512];

/* about 1 us per ISA read of port 0x80 */
static void wait_us(unsigned n)
{
	while (n--)
		inb(0x80);
}

static void wait_ms(unsigned n)
{
	while (n--)
		wait_us(1000);
}

static void cmd(unsigned char c)
{
	outb(c, base + 1);
	wait_us(10);		/* the chip needs a little time per byte */
}

static void wr(unsigned char v)
{
	outb(v, base);
	wait_us(2);
}

static unsigned char rd(void)
{
	unsigned char v = inb(base);

	wait_us(2);
	return v;
}

/* wait for INT# (bit 7 of the command port goes low), then its status */
static int wait_int(long tries)
{
	while (tries-- > 0) {
		if (!(inb(base + 1) & 0x80)) {
			cmd(CMD_GET_STATUS);
			return rd();
		}
		wait_us(10);
	}
	return -1;
}

/*
 * An interrupt that is already waiting, such as the stick being plugged
 * in: read its status, which also clears it. -1 if none.
 */
static int pending(void)
{
	if (inb(base + 1) & 0x80)
		return -1;
	cmd(CMD_GET_STATUS);
	return rd();
}

static int set_mode(int mode)
{
	cmd(CMD_SET_USB_MODE);
	wr(mode);
	wait_us(50);
	return rd();
}

static int exists(void)
{
	cmd(CMD_CHECK_EXIST);
	wr(0x5a);
	if (rd() != 0xa5)
		return 0;
	cmd(CMD_CHECK_EXIST);
	wr(0x3c);
	return rd() == 0xc3;
}

static unsigned long be32(const unsigned char *p)
{
	return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) |
	       ((unsigned)p[2] << 8) | p[3];
}

static unsigned long le32(const unsigned char *p)
{
	return ((unsigned long)p[3] << 24) | ((unsigned long)p[2] << 16) |
	       ((unsigned)p[1] << 8) | p[0];
}

/* read one sector into sector[]; 0 if it worked */
static int read_sector(unsigned long lba)
{
	int got = 0, st, n, i;

	cmd(CMD_DISK_READ);
	wr(lba & 0xff);
	wr((lba >> 8) & 0xff);
	wr((lba >> 16) & 0xff);
	wr((lba >> 24) & 0xff);
	wr(1);				/* one sector */
	for (;;) {
		st = wait_int(200000L);
		if (st == USB_INT_SUCCESS)
			return got == 512 ? 0 : -1;
		if (st != USB_INT_DISK_READ) {
			printf("  read stopped: status %02x\n", st & 0xff);
			return -1;
		}
		cmd(CMD_RD_USB_DATA);
		n = rd();
		for (i = 0; i < n; i++) {
			unsigned char c = rd();

			if (got < 512)
				sector[got++] = c;
		}
		cmd(CMD_DISK_RD_GO);
	}
}

static const char *ptype(int t)
{
	switch (t) {
	case 0x01: return "FAT12";
	case 0x04: case 0x06: case 0x0e: return "FAT16";
	case 0x0b: case 0x0c: return "FAT32";
	case 0x07: return "NTFS/exFAT (ELKS can't read it)";
	case 0x80: case 0x81: return "MINIX";
	case 0x83: return "Linux";
	}
	return "other";
}

static void stick(void)
{
	unsigned char buf[8];
	int st, i, n;
	unsigned long secs, ssize;

	int tries, old, k;

	/*
	 * The order of WCH's examples: the chip reports a stick that is
	 * already in (CONNECT) soon after host mode is set; reset the USB bus
	 * (mode 7, then 6 again), give the stick time to wake, then DISK_INIT,
	 * a few times if needed. Each status is printed, to see what a stick
	 * does on this laptop.
	 */
	st = wait_int(100000L);		/* about a second */
	printf("  after host mode: status %02x\n", st & 0xff);
	if (st == USB_INT_DISCONNECT) {
		printf("  no USB stick found\n");
		return;
	}
	printf("  resetting the USB bus: %02x", set_mode(7));
	wait_ms(20);
	printf(" %02x\n", set_mode(6));
	st = wait_int(100000L);
	printf("  after the reset: status %02x\n", st & 0xff);
	wait_ms(300);
	for (tries = 0; tries < 5; tries++) {
		for (k = 0; k < 8 && (old = pending()) >= 0; k++)
			printf("  (an older status %02x)\n", old);
		cmd(CMD_DISK_INIT);
		st = wait_int(500000L);		/* a few seconds */
		printf("  starting the stick: status %02x\n", st & 0xff);
		if (st == USB_INT_SUCCESS || st == USB_INT_DISCONNECT)
			break;
		wait_ms(300);
	}
	if (st == USB_INT_DISCONNECT || st == -1) {
		printf("  no USB stick found\n");
		return;
	}
	if (st != USB_INT_SUCCESS) {
		printf("  the USB stick didn't start\n");
		return;
	}
	cmd(CMD_DISK_SIZE);
	st = wait_int(300000L);
	if (st != USB_INT_SUCCESS) {
		printf("  can't read the stick's size (status %02x)\n", st & 0xff);
		return;
	}
	cmd(CMD_RD_USB_DATA);
	n = rd();
	for (i = 0; i < n; i++) {
		unsigned char c = rd();

		if (i < 8)
			buf[i] = c;
	}
	if (n < 8) {
		printf("  odd size answer (%d bytes)\n", n);
		return;
	}
	secs = be32(buf) + 1;		/* SCSI READ CAPACITY: the last LBA */
	ssize = be32(buf + 4);
	printf("  USB stick: %lu sectors of %lu bytes, %lu MB\n", secs, ssize,
	       secs / 2048 * (ssize / 512));
	if (read_sector(0) < 0) {
		printf("  can't read sector 0\n");
		return;
	}
	if (sector[510] != 0x55 || sector[511] != 0xaa) {
		printf("  sector 0 has no partition table\n");
		return;
	}
	if (!memcmp(sector + 0x52, "FAT32", 5) || !memcmp(sector + 0x36, "FAT", 3)) {
		printf("  no partitions: the whole stick is one FAT disk\n");
		return;
	}
	for (i = 0; i < 4; i++) {
		unsigned char *p = sector + 0x1be + 16 * i;

		if (!p[4])
			continue;
		printf("  partition %d: type %02x %s, starts at %lu, %lu MB\n", i + 1,
		       p[4], ptype(p[4]), le32(p + 8), le32(p + 12) / 2048);
	}
}

int main(int ac, char **av)
{
	int i, k, found = 0, all = 0, one = 1;
	unsigned char v;

	if (ac > 1 && !strcmp(av[1], "all"))
		all = 1, one = 0;
	for (i = 0; ports[i]; i++) {
		base = ac > 1 && !all ? (unsigned)strtoul(av[1], NULL, 0) : ports[i];
		if (exists()) {
			found = 1;
			cmd(CMD_GET_IC_VER);
			v = rd();
			printf("CH375 at port 0x%x, version %d\n", base, v & 0x3f);
			for (k = 0; k < 8 && pending() >= 0; k++)
				;		/* anything from before */
			v = set_mode(6);	/* USB host, SOF on */
			if (v != CMD_RET_SUCCESS)
				printf("  can't switch it to USB host mode (%02x)\n", v);
			else
				stick();
			break;
		}
		if (one)
			break;
	}
	if (!found) {
		if (all)
			printf("No CH375 USB chip found at the usual ports.\n");
		else
			printf("No CH375 USB chip found at port 0x%x.\n", base);
		return 1;
	}
	return 0;
}
