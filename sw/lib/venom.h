// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: GPL-3.0-only
// Source: https://github.com/omerbugraeminov/venomcpu

// Venom32 small library
#ifndef VENOM_H
#define VENOM_H

#define UART_STATUS (*(volatile unsigned int *)0xFFF0)  // bit0 = TX busy, bit1 = RX byte ready
#define UART_TX     (*(volatile unsigned char *)0xFFF0)
#define UART_RX     (*(volatile unsigned int *)0xFFF4)

void putc(char c);
char getc(void);
int  kbhit(void);              // has a byte arrived? (does not wait)
void puts(const char *s);
void printf(const char *fmt, ...);

void *memset(void *d, int c, unsigned int n);
void *memcpy(void *d, const void *s, unsigned int n);

#endif
