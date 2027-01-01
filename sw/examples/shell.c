// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: GPL-3.0-only
// Source: https://github.com/omerbugraeminov/venomcpu

// Venom Shell: a small command line for Venom32.
// Build & upload it with Venom Studio, then type "help".
//
// Commands: help, info, uptime, calc, bench, mandel, primes, dump, peek, poke, clear, exit

#include "venom.h"

#define CLK_HZ   99000000u          // board clock (PLL), used to turn cycles into time
#define LINE_MAX 64
#define MAX_ARGS 6

// ---------------------------------------------------------------- counters
// mcycle / minstret are 64-bit; read the high half twice so a carry between
// the two reads can't give a wrong value.
static unsigned long long rdcycle64(void) {
    unsigned int hi, lo, hi2;
    do {
        __asm__ volatile("csrr %0, mcycleh" : "=r"(hi));
        __asm__ volatile("csrr %0, mcycle"  : "=r"(lo));
        __asm__ volatile("csrr %0, mcycleh" : "=r"(hi2));
    } while (hi != hi2);
    return ((unsigned long long)hi << 32) | lo;
}

static unsigned int rdcycle(void)   { unsigned int x; __asm__ volatile("csrr %0, mcycle"   : "=r"(x)); return x; }
static unsigned int rdinstret(void) { unsigned int x; __asm__ volatile("csrr %0, minstret" : "=r"(x)); return x; }

// 64-bit / 32-bit division by shift-and-subtract (there is no libgcc here)
static unsigned long long udiv64(unsigned long long n, unsigned int d, unsigned int *rem) {
    unsigned long long q = 0, r = 0;
    for (int i = 63; i >= 0; i--) {
        r = (r << 1) | ((n >> i) & 1);
        if (r >= d) { r -= d; q |= 1ull << i; }
    }
    if (rem) *rem = (unsigned int)r;
    return q;
}

// ---------------------------------------------------------------- small helpers
static void puthex(unsigned int v, int digits) {
    for (int i = digits - 1; i >= 0; i--) {
        unsigned int d = (v >> (i * 4)) & 0xF;
        putc(d < 10 ? '0' + d : 'a' + d - 10);
    }
}

static void putdec_pad(unsigned int v, int width) {   // right-aligned decimal
    char buf[11];
    int n = 0;
    do { buf[n++] = '0' + v % 10; v /= 10; } while (v);
    while (width-- > n) putc(' ');
    while (n) putc(buf[--n]);
}

static void put2(unsigned int v) { putc('0' + v / 10); putc('0' + v % 10); }

static int streq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

// "123", "-45", "0x1f" -> value; returns 0 if the text is not a number
static int parse_num(const char *s, int *out) {
    int neg = 0, base = 10, any = 0;
    unsigned int v = 0;
    if (*s == '-') { neg = 1; s++; }
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }
    for (; *s; s++) {
        int d;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (base == 16 && *s >= 'a' && *s <= 'f') d = *s - 'a' + 10;
        else if (base == 16 && *s >= 'A' && *s <= 'F') d = *s - 'A' + 10;
        else return 0;
        v = v * base + d;
        any = 1;
    }
    *out = neg ? -(int)v : (int)v;
    return any;
}

static void put_ms(unsigned int cycles) {
    unsigned int us = cycles / (CLK_HZ / 1000000u);
    printf("%u.", us / 1000);
    unsigned int f = us % 1000;
    putc('0' + f / 100); putc('0' + (f / 10) % 10); putc('0' + f % 10);
    printf(" ms (%u cycles)", cycles);
}

// ---------------------------------------------------------------- line editor
static int read_line(char *buf) {
    int n = 0;
    while (1) {
        char c = getc();
        if (c == '\r' || c == '\n') { printf("\n"); buf[n] = 0; return n; }
        if (c == '\b' || c == 127) {
            if (n) { n--; printf("\b \b"); }
            continue;
        }
        if (c >= ' ' && c < 127 && n < LINE_MAX - 1) { buf[n++] = c; putc(c); }
    }
}

static int split(char *s, char **argv) {
    int argc = 0;
    while (*s && argc < MAX_ARGS) {
        while (*s == ' ') *s++ = 0;
        if (!*s) break;
        argv[argc++] = s;
        while (*s && *s != ' ') s++;
    }
    return argc;
}

// ---------------------------------------------------------------- commands
static void cmd_help(void) {
    printf("Commands:\n");
    printf("  info               what this CPU is\n");
    printf("  uptime             time since reset (from mcycle)\n");
    printf("  calc A op B        integer math, op = + - * / %% & | ^ << >>\n");
    printf("  primes [N]         count primes up to N (sieve, default 10000)\n");
    printf("  bench              a few small benchmarks with cycle counts and IPC\n");
    printf("  mandel             draw the Mandelbrot set\n");
    printf("  dump ADDR [N]      hex dump N bytes of memory (default 64)\n");
    printf("  peek ADDR          read a 32-bit word\n");
    printf("  poke ADDR VALUE    write a 32-bit word (careful!)\n");
    printf("  clear              clear the screen\n");
    printf("  exit               back to the bootloader\n");
    printf("Numbers can be decimal or hex (0x...).\n");
}

static void cmd_info(void) {
    printf("Venom32 - RISC-V RV32IMAB_Zicsr_Zifencei\n");
    printf("  pipeline : 8 stages (IF IF2 ID EX1 EX2 MEM LA WB)\n");
    printf("  predictor: 64-entry BTB + 16-entry return-address stack\n");
    printf("  memory   : 64 KB block RAM, program at 0x1000, UART at 0xfff0\n");
    printf("  clock    : %u MHz\n", CLK_HZ / 1000000u);
}

static void cmd_uptime(void) {
    unsigned int rem;
    unsigned long long secs = udiv64(rdcycle64(), CLK_HZ, &rem);
    unsigned int s = (unsigned int)secs;
    printf("up ");
    if (s >= 3600) { printf("%u h ", s / 3600); }
    printf("%u min ", (s / 60) % 60);
    put2(s % 60);
    printf(".");
    put2(rem / (CLK_HZ / 100));
    printf(" s\n");
}

static void cmd_calc(int argc, char **argv) {
    int a, b;
    if (argc != 4 || !parse_num(argv[1], &a) || !parse_num(argv[3], &b)) {
        printf("usage: calc A op B   (example: calc 0x40 * 3)\n");
        return;
    }
    const char *op = argv[2];
    int r;
    if      (streq(op, "+"))  r = a + b;
    else if (streq(op, "-"))  r = a - b;
    else if (streq(op, "*"))  r = a * b;
    else if (streq(op, "/") || streq(op, "%")) {
        if (b == 0) { printf("division by zero\n"); return; }
        r = streq(op, "/") ? a / b : a % b;
    }
    else if (streq(op, "&"))  r = a & b;
    else if (streq(op, "|"))  r = a | b;
    else if (streq(op, "^"))  r = a ^ b;
    else if (streq(op, "<<")) r = a << (b & 31);
    else if (streq(op, ">>")) r = a >> (b & 31);
    else { printf("unknown op '%s'\n", op); return; }
    printf("= %d  (0x", r);
    puthex((unsigned int)r, 8);
    printf(")\n");
}

static unsigned char sieve[65536 / 4];   // 16 KB, enough for N up to 16383

static unsigned int count_primes(unsigned int n) {
    memset(sieve, 1, n + 1);
    sieve[0] = sieve[1] = 0;
    for (unsigned int i = 2; i * i <= n; i++)
        if (sieve[i])
            for (unsigned int j = i * i; j <= n; j += i) sieve[j] = 0;
    unsigned int c = 0;
    for (unsigned int i = 2; i <= n; i++) c += sieve[i];
    return c;
}

static void cmd_primes(int argc, char **argv) {
    int n = 10000;
    if (argc > 1 && (!parse_num(argv[1], &n) || n < 2 || n >= (int)sizeof sieve)) {
        printf("N must be 2..%u\n", (unsigned int)sizeof sieve - 1);
        return;
    }
    unsigned int t = rdcycle();
    unsigned int c = count_primes(n);
    t = rdcycle() - t;
    printf("%u primes up to %d, in ", c, n);
    put_ms(t);
    printf("\n");
}

// one benchmark line: name, cycles, instructions, IPC
static void bench_line(const char *name, unsigned int cyc, unsigned int ins, unsigned int check) {
    int len = 0;
    while (name[len]) len++;
    printf("  %s", name);
    while (len++ < 10) putc(' ');
    putdec_pad(cyc, 9);
    putdec_pad(ins, 12);
    unsigned int ipc = ins * 100u / cyc;          // two decimals (ins stays well below 40 million)
    printf("    %u.", ipc / 100);
    put2(ipc % 100);
    printf("   (check %x)\n", check);
}

static unsigned int fib(unsigned int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }

static void cmd_bench(void) {
    unsigned int c0, i0, r;
    printf("  test           cycles       instr    IPC\n");

    c0 = rdcycle(); i0 = rdinstret();
    r = 0; for (unsigned int i = 0; i < 20000; i++) r += i ^ (r << 1);
    bench_line("alu loop", rdcycle() - c0, rdinstret() - i0, r);

    c0 = rdcycle(); i0 = rdinstret();
    r = 1; for (unsigned int i = 1; i < 5000; i++) r = r * 2654435761u + i;
    bench_line("multiply", rdcycle() - c0, rdinstret() - i0, r);

    c0 = rdcycle(); i0 = rdinstret();
    r = fib(20);
    bench_line("fib(20)", rdcycle() - c0, rdinstret() - i0, r);

    c0 = rdcycle(); i0 = rdinstret();
    r = count_primes(10000);
    bench_line("sieve 10k", rdcycle() - c0, rdinstret() - i0, r);

    c0 = rdcycle(); i0 = rdinstret();
    r = 0; for (unsigned int i = 1; i < 2000; i++) r += 1000000u / i;
    bench_line("divide", rdcycle() - c0, rdinstret() - i0, r);
}

static void cmd_mandel(void) {
    // fixed point, 12 fractional bits: x -2.0..0.6, y -1.1..1.1
    static const char shade[] = " .:-=+*#%@";
    unsigned int t = rdcycle();
    for (int row = 0; row < 22; row++) {
        int ci = -4506 + row * 410;                    // -1.1 .. +1.1
        for (int col = 0; col < 64; col++) {
            int cr = -8192 + col * 166;                // -2.0 .. +0.6
            int zr = 0, zi = 0, k = 0;
            for (; k < 40; k++) {
                int zr2 = (zr * zr) >> 12, zi2 = (zi * zi) >> 12;
                if (zr2 + zi2 > (4 << 12)) break;
                zi = ((zr * zi) >> 11) + ci;
                zr = zr2 - zi2 + cr;
            }
            putc(k == 40 ? '@' : shade[k * 9 / 40]);
        }
        printf("\n");
    }
    t = rdcycle() - t;
    printf("drawn in ");
    put_ms(t);
    printf("\n");
}

static void cmd_dump(int argc, char **argv) {
    int a, n = 64;
    if (argc < 2 || !parse_num(argv[1], &a) || (argc > 2 && !parse_num(argv[2], &n))) {
        printf("usage: dump ADDR [N]\n");
        return;
    }
    const unsigned char *p = (const unsigned char *)(a & ~15);
    for (int line = 0; line < (n + 15) / 16; line++, p += 16) {
        puthex((unsigned int)p, 8);
        printf(": ");
        for (int i = 0; i < 16; i++) { puthex(p[i], 2); putc(i == 7 ? '-' : ' '); }
        printf(" ");
        for (int i = 0; i < 16; i++) putc(p[i] >= 32 && p[i] < 127 ? p[i] : '.');
        printf("\n");
    }
}

static void cmd_peek(int argc, char **argv) {
    int a;
    if (argc != 2 || !parse_num(argv[1], &a)) { printf("usage: peek ADDR\n"); return; }
    unsigned int v = *(volatile unsigned int *)(a & ~3);
    puthex(a & ~3, 8);
    printf(" = 0x");
    puthex(v, 8);
    printf(" (%d)\n", (int)v);
}

static void cmd_poke(int argc, char **argv) {
    int a, v;
    if (argc != 3 || !parse_num(argv[1], &a) || !parse_num(argv[2], &v)) {
        printf("usage: poke ADDR VALUE\n");
        return;
    }
    *(volatile unsigned int *)(a & ~3) = (unsigned int)v;
    printf("ok\n");
}

// ---------------------------------------------------------------- main
int main(void) {
    char line[LINE_MAX];
    char *argv[MAX_ARGS];
    printf("\n__     __                         _________\n");
    printf("\\ \\   / /__ _ __   ___  _ __ ___ |___ /___ \\ \n");
    printf(" \\ \\ / / _ \\ '_ \\ / _ \\| '_ ` _ \\  |_ \\ __) |\n");
    printf("  \\ V /  __/ | | | (_) | | | | | |___) / __/ \n");
    printf("   \\_/ \\___|_| |_|\\___/|_| |_| |_|____/_____|  shell\n\n");
    printf("Type 'help' for commands.\n");
    while (1) {
        printf("venom> ");
        read_line(line);
        int argc = split(line, argv);
        if (argc == 0) continue;
        const char *c = argv[0];
        if      (streq(c, "help"))   cmd_help();
        else if (streq(c, "info"))   cmd_info();
        else if (streq(c, "uptime")) cmd_uptime();
        else if (streq(c, "calc"))   cmd_calc(argc, argv);
        else if (streq(c, "primes")) cmd_primes(argc, argv);
        else if (streq(c, "bench"))  cmd_bench();
        else if (streq(c, "mandel")) cmd_mandel();
        else if (streq(c, "dump"))   cmd_dump(argc, argv);
        else if (streq(c, "peek"))   cmd_peek(argc, argv);
        else if (streq(c, "poke"))   cmd_poke(argc, argv);
        else if (streq(c, "clear"))  printf("\x1b[2J\x1b[H");
        else if (streq(c, "exit"))   break;
        else printf("unknown command '%s' (try 'help')\n", c);
    }
    printf("Bye! Returning to the bootloader.\n");
    return 0;
}
