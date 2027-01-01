// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: GPL-3.0-only
// Source: https://github.com/omerbugraeminov/venomcpu

#include "venom.h"

int main(void) {
    printf("\nHello from Venom32! A C program is running.\n");
    printf("Type something, I will send it back in upper case. (q = quit)\n> ");
    int lines = 0;
    while (1) {
        char c = getc();
        if (c == 'q') break;
        if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
        if (c == '\b' || c == 127) {      // backspace: step back, print a space, step back
            printf("\b \b");
            continue;
        }
        if (c == '\r') {
            lines++;
            printf("\n[line %d] > ", lines);
            continue;
        }
        putc(c);
    }
    printf("\nBye! Returning to the bootloader.\n");
    return 0;
}
