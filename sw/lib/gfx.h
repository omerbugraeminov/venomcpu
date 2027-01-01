// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: GPL-3.0-only
// Source: https://github.com/omerbugraeminov/venomcpu

// Venom32 graphics over UART.
//
// A program draws into a picture that Venom Studio shows in its own window. The window opens by
// itself the first time a program calls gfx_open(); any program can use it. Normal printf text
// still goes to the terminal.
//
// Pixels are palette indexes (0..255). Venom Studio starts with a default palette
// (0 = black, 1..15 = basic colors, 16..255 = a smooth rainbow); gfx_palette() changes it.
//
// Wire format (Venom -> PC): ESC '_' 'G' cmd len_lo len_hi payload[len]
// Events (PC -> Venom) are only sent when the program asks for them (gfx_poll / gfx_wait),
// because Venom's UART receiver holds a single byte.
#ifndef GFX_H
#define GFX_H

// opens (or resizes) the graphics window: w x h pixels, each shown as scale x scale
void gfx_open(int w, int h, int scale, const char *title);

// sets count palette entries starting at first; rgb holds count * 3 bytes (r, g, b)
void gfx_palette(int first, int count, const unsigned char *rgb);

// draws one row of w pixels at (0, y); runs of the same color are compressed automatically
void gfx_row(int y, const unsigned char *pix, int w);

// draws part of a row: n pixels starting at (x, y)
void gfx_span(int x, int y, const unsigned char *pix, int n);

void gfx_rect(int x, int y, int w, int h, int color);
void gfx_clear(int color);                    // fills the whole picture
void gfx_pixel(int x, int y, int color);      // fine for a few pixels; use gfx_row for many

// text under the picture (e.g. "frame 12 ms")
void gfx_status(const char *text);

// events from the window
typedef struct {
    char type;        // 0 = none, 'M' = mouse click, 'K' = key, 'C' = window closed
    unsigned char b;  // mouse button (1 left, 2 middle, 3 right) or the key's character
    short x, y;       // mouse position in picture pixels
} gfx_event;

int  gfx_poll(gfx_event *e);   // returns 1 and fills e if an event is waiting, else 0 (does not wait)
void gfx_wait(gfx_event *e);   // waits for the next event

#endif
