/*
 * nicinfo - find the Book386's RTL8019AS network chip and show how it is set up.
 *
 * Scans the NE2000 I/O bases the RTL8019AS can use (0x200-0x3E0) for its
 * chip ID ('P' 'p' in page 0 registers 0x0A/0x0B), then reads the
 * chip's own configuration registers (page 3) to learn which IRQ and I/O
 * base it was given by its EEPROM or jumpers, and its MAC address.
 * Prints the matching /bootopts line for ELKS's ne0 driver and warns
 * when the IRQ clashes with the touchpad (IRQ 3) or the PS/2 mouse (IRQ 12).
 *
 * "nicinfo -q" prints just "IRQ PORT" (used by netsetup).
 *
 * Only reads, apart from switching the chip's register page and back.
 * Run it before "net start" (or after "net stop").
 */
#include <stdio.h>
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
#else                   /* host build: compile check only */
static unsigned char inb(unsigned port) { (void)port; return 0xff; }
static void outb(unsigned char v, unsigned port) { (void)v; (void)port; }
#endif

/* CONFIG1 IRQS2-0 -> ISA IRQ (RTL8019AS datasheet) */
static const int irqs[8] = { 9, 3, 4, 5, 10, 11, 12, 15 };
/* CONFIG1 IOS3-0 -> I/O base */
static const unsigned iobase[16] = {
    0x300, 0x320, 0x340, 0x360, 0x200, 0x220, 0x240, 0x260,
    0x380, 0x3A0, 0x3C0, 0x3E0, 0x280, 0x2A0, 0x2C0, 0x2E0
};

/* returns 'p' for an RTL8019, 'C' for an RTL8029 (QEMU's NE2000), else 0 */
static int realtek_id(unsigned base)
{
    unsigned char cr = inb(base), id1;

    if (cr == 0xff || (cr & 0xc0) != 0)     /* nothing there, or not on page 0 */
        return 0;
    if (inb(base + 0x0a) != 'P')
        return 0;
    id1 = inb(base + 0x0b);
    return (id1 == 'p' || id1 == 'C')? id1: 0;
}

int main(int ac, char **av)
{
    unsigned base;
    int found = 0;
    int quiet = (ac > 1 && !strcmp(av[1], "-q"));  /* print "IRQ PORT" only */

    for (base = 0x200; base <= 0x3e0; base += 0x20) {
        unsigned char cr, c0, c1, c3, mac[6];
        int i, irq, id;

        if (!(id = realtek_id(base)))
            continue;
        found = 1;

        cr = inb(base) & 0x3f;              /* page bits cleared = page 0 */
        outb(cr | 0xc0, base);              /* page 3: configuration */
        c0 = inb(base + 3);
        c1 = inb(base + 4);
        c3 = inb(base + 6);
        outb(cr | 0x40, base);              /* page 1: station address */
        for (i = 0; i < 6; i++)
            mac[i] = inb(base + 1 + i);
        outb(cr, base);                     /* back to page 0 */

        irq = irqs[(c1 >> 4) & 7];
        if (quiet) {
            printf("%d 0x%x\n", irq, base);
            return 0;
        }
        printf("RTL80%s found at I/O 0x%x\n", (id == 'p')? "19AS": "29 (emulator)", base);
        printf("  CONFIG0 %02x  CONFIG1 %02x  CONFIG3 %02x\n", c0, c1, c3);
        printf("  set up for I/O 0x%x, IRQ %d (IRQ output %s)\n",
            iobase[c1 & 15], irq, (c1 & 0x80)? "on": "OFF");
        printf("  mode: %s%s\n", (c0 & 0x08)? "jumpers": "jumperless (EEPROM)",
            (c3 & 0x80)? ", Plug and Play (BIOS may move it)": "");
        printf("  MAC %02x:%02x:%02x:%02x:%02x:%02x\n",
            mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        if (id != 'p')
            printf("  (an emulated RTL8029 doesn't report its IRQ; ignore the IRQ above)\n");
        if (irq == 3)
            printf("  WARNING: IRQ 3 is COM2, the touchpad.\n");
        if (irq == 12)
            printf("  WARNING: IRQ 12 is the PS/2 mouse; mouse and network can't both run.\n");
        printf("Line for /bootopts:\n  ne0=%d,0x%x,,0x80\n", irq, base);
    }
    if (!found && !quiet)
        printf("No RTL8019AS found at 0x200-0x3E0 (stop networking first: net stop)\n");
    return !found;
}
