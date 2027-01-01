// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: GPL-3.0-only
// Source: https://github.com/omerbugraeminov/venomcpu

// Venom32 monitor: the boot program at address 0 (must fit in 4 KB, programs load at 0x1000).
// A small shell on the UART. It also speaks the upload protocol of Venom Studio / venomload.py:
//   'V' + length (4 bytes, little-endian) + data  ->  'K' + byte sum (4 bytes)  -> run at 0x1000
//   'R'                                           ->  run the program at 0x1000 again
// 'V' and 'R' are only taken as protocol bytes at the start of an empty line (commands are lowercase).

#define UART      ((volatile unsigned *)0xFFF0)
#define PROG      0x1000u
#define PROG_MAX  0xE000u
#define CLK_HZ    99000000u

static void putc_(int c) { while (UART[0] & 1) {} *(volatile unsigned char *)0xFFF0 = c; }
static int  getc_(void)  { while (!(UART[0] & 2)) {} return UART[1] & 0xFF; }
static void puts_(const char *s) { while (*s) putc_(*s++); }

static void puthex(unsigned v, int digits) {
    for (int i = digits - 1; i >= 0; i--) putc_("0123456789abcdef"[(v >> (i * 4)) & 15]);
}
static void putdec(unsigned v) {
    char b[11]; int n = 0;
    do { b[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n) putc_(b[--n]);
}

static unsigned cycles(void) { unsigned c; __asm__ volatile("csrr %0, mcycle" : "=r"(c)); return c; }

static void run(void) {
    __asm__ volatile("fence.i");
    ((void (*)(void))PROG)();
    // if the program returns, its start-up code jumps back to 0 and the monitor starts again
}

static void upload(void) {
    unsigned len = 0;
    for (int i = 0; i < 4; i++) len |= (unsigned)getc_() << (8 * i);
    if (len > PROG_MAX) { putc_('E'); return; }
    unsigned sum = 0;
    unsigned char *p = (unsigned char *)PROG;
    for (unsigned i = 0; i < len; i++) { int b = getc_(); p[i] = b; sum += b; }
    putc_('K');
    for (int i = 0; i < 4; i++) putc_(sum >> (8 * i));
    while (UART[0] & 1) {}
    run();
}

// --- tiny parser ---
static const char *skip(const char *s) { while (*s == ' ') s++; return s; }
static int word(const char *s, const char *w) {        // does s start with the word w?
    while (*w) if (*s++ != *w++) return 0;
    return *s == 0 || *s == ' ';
}
static const char *num(const char *s, unsigned *v, int *ok) {
    s = skip(s); unsigned r = 0; int base = 10, any = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }
    for (;; s++) {
        int d;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (base == 16 && *s >= 'a' && *s <= 'f') d = *s - 'a' + 10;
        else if (base == 16 && *s >= 'A' && *s <= 'F') d = *s - 'A' + 10;
        else break;
        r = r * base + d; any = 1;
    }
    *v = r; *ok = any; return s;
}

static void dump(unsigned a, unsigned n) {
    for (unsigned i = 0; i < n; i += 16) {
        puthex(a + i, 4); puts_(": ");
        for (unsigned j = 0; j < 16 && i + j < n; j++) { puthex(*(volatile unsigned char *)(a + i + j), 2); putc_(' '); }
        puts_("\r\n");
    }
}

static void putsigned(int v) { if (v < 0) { putc_('-'); v = -v; } putdec(v); }

static void calc(const char *s) {
    unsigned a, b; int ok, ok2;
    s = num(s, &a, &ok); s = skip(s);
    char op = s[0], op2 = s[1];
    if (op == '<' || op == '>') s++;
    if (op) s++;
    num(s, &b, &ok2);
    if (!ok || !ok2 || !op) { puts_("usage: calc A op B\r\n"); return; }
    unsigned r;
    switch (op) {
    case '+': r = a + b; break;
    case '-': r = a - b; break;
    case '*': r = a * b; break;
    case '/': case '%': if (!b) { puts_("division by zero\r\n"); return; } r = op == '/' ? a / b : a % b; break;
    case '&': r = a & b; break;
    case '|': r = a | b; break;
    case '^': r = a ^ b; break;
    case '<': if (op2 != '<') goto bad; r = a << b; break;
    case '>': if (op2 != '>') goto bad; r = a >> b; break;
    default: bad: puts_("unknown operator\r\n"); return;
    }
    putsigned(r); puts_("  (0x"); puthex(r, 8); puts_(")\r\n");
}

// "Venom32" logo; bytes 2..31 stand for that many spaces
static const char logo[] = "__\005__\031_________\n\\ \\\003/ /__ _ __\003___\002_ __ ___ |___ /___ \\\n \\ \\ / / _ \\ '_ \\ / _ \\| '_ ` _ \\\002|_ \\ __) |\n\002\\ V /\002__/ | | | (_) | | | | | |___) / __/\n\003\\_/ \\___|_| |_|\\___/|_| |_| |_|____/_____|\002monitor\n";
static void putlogo(void) {
    for (const char *p = logo; *p; p++) {
        if (*p == '\n') puts_("\r\n");
        else if (*p < ' ') for (int i = 0; i < *p; i++) putc_(' ');
        else putc_(*p);
    }
}

static void help(void) {
    puts_("  calc A op B     + - * / % & | ^ << >>\r\n"
          "  hex N\r\n"
          "  echo TEXT\r\n"
          "  peek ADDR\r\n"
          "  poke ADDR VALUE\r\n"
          "  dump ADDR [N]\r\n"
          "  mem\r\n"
          "  run\r\n"
          "  uptime\r\n"
          "  info\r\n"
          "  clear\r\n"
          "  reboot\r\n"
          "Numbers: 123 or 0x7b. Upload programs with Venom Studio (F5).\r\n");
}

static void command(const char *s) {
    unsigned a, b; int ok, ok2;
    s = skip(s);
    if (!*s) return;
    if (word(s, "help") || word(s, "?")) help();
    else if (word(s, "run")) run();
    else if (word(s, "calc")) calc(s + 4);
    else if (word(s, "hex")) {
        num(s + 3, &a, &ok);
        if (!ok) { puts_("usage: hex N\r\n"); return; }
        putdec(a); puts_(" = 0x"); puthex(a, 8); puts_("\r\n");
    }
    else if (word(s, "echo")) { puts_(skip(s + 4)); puts_("\r\n"); }
    else if (word(s, "mem"))
        puts_("0000 monitor  1000 program  FF00 stack top\r\nFFF0 UART send/status  FFF4 UART receive\r\n");
    else if (word(s, "reboot")) ((void (*)(void))0)();
    else if (word(s, "info"))
        puts_("Venom32 RV32IMAB, 8 stages, 99 MHz, 64 KB\r\n");
    else if (word(s, "clear")) puts_("\x1b[2J\x1b[H");
    else if (word(s, "uptime")) {
        unsigned t = cycles() / (CLK_HZ / 1000);
        putdec(t / 1000); putc_('.'); putdec(t / 100 % 10); puts_(" s\r\n");
    }
    else if (word(s, "peek")) {
        num(s + 4, &a, &ok);
        if (!ok || (a & 3)) { puts_("usage: peek ADDR\r\n"); return; }
        puthex(a, 4); puts_(": 0x"); puthex(*(volatile unsigned *)a, 8); puts_("\r\n");
    }
    else if (word(s, "poke")) {
        const char *t = num(s + 4, &a, &ok); num(t, &b, &ok2);
        if (!ok || !ok2 || (a & 3)) { puts_("usage: poke ADDR VALUE\r\n"); return; }
        *(volatile unsigned *)a = b; puts_("ok\r\n");
    }
    else if (word(s, "dump")) {
        const char *t = num(s + 4, &a, &ok); num(t, &b, &ok2);
        if (!ok) { puts_("usage: dump ADDR [N]\r\n"); return; }
        dump(a, ok2 ? b : 64);
    }
    else { puts_("unknown command, try help\r\n"); }
}

int main(void) {
    char line[64];
    puts_("\r\n"); putlogo(); puts_("\r\nVenom32 monitor ready. Type help.\r\n");
    for (;;) {
        puts_("venom> ");
        int n = 0;
        for (;;) {
            int c = getc_();
            if (n == 0 && c == 'V') { upload(); n = -1; break; }
            if (n == 0 && c == 'R') { run(); n = -1; break; }
            if (c == '\r' || c == '\n') { puts_("\r\n"); break; }
            if ((c == 8 || c == 127)) { if (n) { n--; puts_("\b \b"); } continue; }
            if (c >= ' ' && n < (int)sizeof line - 1) { line[n++] = c; putc_(c); }
        }
        if (n < 0) continue;
        line[n] = 0;
        command(line);
    }
}
