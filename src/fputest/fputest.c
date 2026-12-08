/*
 * fputest - is there a working 287/387 in the Book386?
 *
 * Detects a coprocessor with FNINIT/FNSTSW/FNSTCW, tells 287 from 387 by
 * how it treats infinity, then checks exact results of a few instructions
 * against known IEEE bit patterns, and finally runs a loop many times
 * looking for any result that differs (a flaky or too-slow chip).
 *
 * Integer only on the C side: no floating point library is used, so the
 * program means the same thing whatever the compiler does with floats.
 * Safe to run on a machine with no FPU: detection happens before any
 * instruction that waits for the chip.
 *
 * ELKS saves no FPU state on task switch, so run it with nothing else
 * using the FPU (nothing in stock ELKS does).
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef unsigned short u16;

/*
 * The ELKS assembler accepts only 8086 instructions by default. Each asm
 * block switches on 387 instructions for itself and switches back after,
 * so the compiler's own code is still assembled for the 8086.
 */
#ifdef __ia16__
#define FPU_ON  ".arch i386\n\t.arch .387\n\t"
#define FPU_OFF "\n\t.arch i8086"
#else                   /* host build, for checking the logic */
#define FPU_ON  ""
#define FPU_OFF ""
#endif

static int detect(void)
{
    u16 sw = 0x5a5a, cw = 0x5a5a;

    __asm__ volatile (FPU_ON "fninit\n\tfnstsw %0" FPU_OFF : "=m" (sw));
    if ((sw & 0xff) != 0)
        return 0;
    __asm__ volatile (FPU_ON "fnstcw %0" FPU_OFF : "=m" (cw));
    return (cw & 0x103f) == 0x003f;
}

/* 387 and later: +inf != -inf (affine). 8087/287: projective, they compare equal. */
static int is_387(void)
{
    u16 sw;

    __asm__ volatile (FPU_ON "finit\n\t"
        "fld1\n\t"
        "fldz\n\t"
        "fdivrp %%st, %%st(1)\n\t"   /* st0 = 1/0 = +inf */
        "fld %%st(0)\n\t"
        "fchs\n\t"                    /* st0 = -inf, st1 = +inf */
        "fcompp\n\t"
        "fstsw %0\n\t"
        "fwait"
        FPU_OFF : "=m" (sw));
    /* C3 set means equal */
    return !(sw & 0x4000);
}

/* each test leaves one double, stored as 4 words, compared bit for bit */
static void run_sqrt2(u16 r[4])
{
    __asm__ volatile (FPU_ON "finit\n\tfld1\n\tfadd %%st(0), %%st\n\tfsqrt\n\tfstpl %0\n\tfwait"
                      FPU_OFF : "=m" (*(u16 (*)[4])r));
}

static void run_pi(u16 r[4])
{
    __asm__ volatile (FPU_ON "finit\n\tfldpi\n\tfstpl %0\n\tfwait"
                      FPU_OFF : "=m" (*(u16 (*)[4])r));
}

static void run_div(u16 r[4])          /* 1/3 */
{
    static const u16 three = 3;
    __asm__ volatile (FPU_ON "finit\n\tfld1\n\tfidivs %1\n\tfstpl %0\n\tfwait"
                      FPU_OFF : "=m" (*(u16 (*)[4])r) : "m" (three));
}

static void run_sin(u16 r[4])          /* sin(1), 387-only instruction */
{
    __asm__ volatile (FPU_ON "finit\n\tfld1\n\tfsin\n\tfstpl %0\n\tfwait"
                      FPU_OFF : "=m" (*(u16 (*)[4])r));
}

struct test {
    const char *name;
    void (*fn)(u16 r[4]);
    u16 want[4];        /* little-endian words of the IEEE double */
    int need387;    /* also: allow the lowest bits to differ by a few units */
};

static const struct test tests[] = {
    { "sqrt(2)", run_sqrt2, { 0x3bcd, 0x667f, 0xa09e, 0x3ff6 }, 0 },  /* 0x3FF6A09E667F3BCD */
    { "pi",      run_pi,    { 0x2d18, 0x5444, 0x21fb, 0x4009 }, 0 },  /* 0x400921FB54442D18 */
    { "1/3",     run_div,   { 0x5555, 0x5555, 0x5555, 0x3fd5 }, 0 },  /* 0x3FD5555555555555 */
    { "sin(1)",  run_sin,   { 0x0cee, 0x8f09, 0xed54, 0x3fea }, 1 },  /* 0x3FEAED548F090CEE, last bits may vary */
};
#define NTESTS (sizeof(tests) / sizeof(tests[0]))

int main(int argc, char **argv)
{
    u16 r[4];
    unsigned long i, loops = 20000, bad = 0;
    unsigned int t;
    int fails = 0, has387;

    if (argc > 1)
        loops = strtoul(argv[1], NULL, 10);

    if (!detect()) {
        printf("No math coprocessor found.\n");
        return 2;
    }
    has387 = is_387();
    printf("Coprocessor found: %s\n", has387 ? "387 or later" : "8087/287");

    for (t = 0; t < NTESTS; t++) {
        if (tests[t].need387 && !has387)
            continue;
        tests[t].fn(r);
        if (memcmp(r + 1, tests[t].want + 1, 6) == 0 &&
            (tests[t].need387 ? abs((int)r[0] - (int)tests[t].want[0]) <= 4
                              : r[0] == tests[t].want[0])) {
            printf("  %-8s ok\n", tests[t].name);
        } else {
            printf("  %-8s WRONG: got %04x%04x%04x%04x want %04x%04x%04x%04x\n",
                   tests[t].name, r[3], r[2], r[1], r[0],
                   tests[t].want[3], tests[t].want[2], tests[t].want[1], tests[t].want[0]);
            fails++;
        }
    }

    printf("Repeating %lu times...\n", loops);
    for (i = 0; i < loops; i++) {
        tests[i % 3].fn(r);
        if (memcmp(r, tests[i % 3].want, sizeof(r)) != 0)
            bad++;
    }
    printf("  %lu differing results\n", bad);

    if (fails || bad) {
        printf("FAIL\n");
        return 1;
    }
    printf("PASS\n");
    return 0;
}
