// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: GPL-3.0-only
// Source: https://github.com/omerbugraeminov/venomcpu

#include <stdarg.h>
#include "venom.h"

void putc(char c) {
    while (UART_STATUS & 1);
    UART_TX = c;
}

char getc(void) {
    while (!(UART_STATUS & 2));
    return (char)UART_RX;
}

int kbhit(void) {
    return (UART_STATUS & 2) != 0;
}

void puts(const char *s) {
    while (*s) {
        if (*s == '\n') putc('\r');
        putc(*s++);
    }
}

static void putnum(unsigned int n, unsigned int base, int neg) {
    char buf[12];
    int i = 0;
    if (neg) putc('-');
    do {
        unsigned int d = n % base;
        buf[i++] = d < 10 ? '0' + d : 'a' + d - 10;
        n /= base;
    } while (n);
    while (i) putc(buf[--i]);
}

// supported: %d %u %x %c %s %%
void printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            if (*fmt == '\n') putc('\r');
            putc(*fmt);
            continue;
        }
        fmt++;
        switch (*fmt) {
            case 'd': { int v = va_arg(ap, int);
                        putnum(v < 0 ? -(unsigned)v : v, 10, v < 0); break; }
            case 'u': putnum(va_arg(ap, unsigned int), 10, 0); break;
            case 'x': putnum(va_arg(ap, unsigned int), 16, 0); break;
            case 'c': putc((char)va_arg(ap, int)); break;
            case 's': puts(va_arg(ap, const char *)); break;
            case '%': putc('%'); break;
            default:  putc('%'); putc(*fmt); break;
        }
    }
    va_end(ap);
}

void *memset(void *d, int c, unsigned int n) {
    unsigned char *p = d;
    while (n--) *p++ = (unsigned char)c;
    return d;
}

void *memcpy(void *d, const void *s, unsigned int n) {
    unsigned char *p = d;
    const unsigned char *q = s;
    while (n--) *p++ = *q++;
    return d;
}
