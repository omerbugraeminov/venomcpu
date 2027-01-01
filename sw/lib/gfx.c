// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: GPL-3.0-only
// Source: https://github.com/omerbugraeminov/venomcpu

// Venom32 graphics over UART, see gfx.h for the format.
#include "venom.h"
#include "gfx.h"

static int gfx_w, gfx_h;                           // picture size (for gfx_clear)
static unsigned char buf[4 + 2 * 1024];            // one encoded row (up to 1024 pixels wide)

static void put16(unsigned int v) { putc(v & 0xFF); putc((v >> 8) & 0xFF); }

static void header(char cmd, unsigned int len) {
    putc(0x1B); putc('_'); putc('G'); putc(cmd);
    put16(len);
}

void gfx_open(int w, int h, int scale, const char *title) {
    int n = 0;
    while (title && title[n]) n++;
    gfx_w = w; gfx_h = h;
    header('O', 5 + n);
    put16(w); put16(h); putc(scale);
    for (int i = 0; i < n; i++) putc(title[i]);
}

void gfx_palette(int first, int count, const unsigned char *rgb) {
    header('P', 2 + 3 * count);
    putc(first); putc(count);
    for (int i = 0; i < 3 * count; i++) putc(rgb[i]);
}

// payload: x(2) y(2), then (run length, color) pairs
void gfx_span(int x, int y, const unsigned char *pix, int n) {
    if (n > 1024) n = 1024;
    int len = 4;
    buf[0] = x; buf[1] = x >> 8; buf[2] = y; buf[3] = y >> 8;
    for (int i = 0; i < n; ) {
        unsigned char c = pix[i];
        int run = 1;
        while (i + run < n && pix[i + run] == c && run < 255) run++;
        buf[len++] = run;
        buf[len++] = c;
        i += run;
    }
    header('R', len);
    for (int i = 0; i < len; i++) putc(buf[i]);
}

void gfx_row(int y, const unsigned char *pix, int w) { gfx_span(0, y, pix, w); }

void gfx_rect(int x, int y, int w, int h, int color) {
    header('F', 9);
    put16(x); put16(y); put16(w); put16(h); putc(color);
}

void gfx_clear(int color) { gfx_rect(0, 0, gfx_w, gfx_h, color); }

void gfx_pixel(int x, int y, int color) { gfx_rect(x, y, 1, 1, color); }

void gfx_status(const char *text) {
    int n = 0;
    while (text[n]) n++;
    header('S', n);
    for (int i = 0; i < n; i++) putc(text[i]);
}

// ask Venom Studio for an event; it answers with exactly 6 bytes: type b x_lo x_hi y_lo y_hi
static void ask(gfx_event *e, int wait) {
    header('Q', 1);
    putc(wait);
    e->type = getc();
    e->b = getc();
    unsigned int x = (unsigned char)getc(); x |= (unsigned char)getc() << 8;
    unsigned int y = (unsigned char)getc(); y |= (unsigned char)getc() << 8;
    e->x = (short)x; e->y = (short)y;
    if (e->type == 'N') e->type = 0;
}

int gfx_poll(gfx_event *e) { ask(e, 0); return e->type != 0; }

void gfx_wait(gfx_event *e) { ask(e, 1); }
