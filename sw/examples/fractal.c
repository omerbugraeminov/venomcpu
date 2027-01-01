// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: GPL-3.0-only
// Source: https://github.com/omerbugraeminov/venomcpu

// Mandelbrot explorer: Venom computes the picture, Venom Studio shows it in a window.
//
// left click   zoom in (x4) around the point
// right click  zoom out
// middle click move the center to the point
// + / -        more / fewer iterations (sharper / faster)
// h            switch between 160x120 and 320x240
// r            reset         q (or close the window)  quit
//
// Math is fixed point with 28 fractional bits (Q28); each product is one mulh instruction
// (M extension). That allows zooming in about 100,000x before pixels run out of precision.

#include "venom.h"
#include "gfx.h"

#define CLK_HZ 99000000u
#define FRAC   28
#define ONE    (1 << FRAC)

static int W = 160, H = 120, SCALE = 4;
static int maxit = 128;
static int cx, cy;              // center (Q28)
static int step;                // size of one pixel (Q28)
static unsigned char row[320];

static unsigned int rdcycle(void) { unsigned int x; __asm__ volatile("csrr %0, mcycle" : "=r"(x)); return x; }

// ---------------------------------------------------------------- a tiny string builder
static char text[160];
static int tlen;

static void t_str(const char *s) { while (*s && tlen < (int)sizeof text - 1) text[tlen++] = *s++; text[tlen] = 0; }

static void t_uint(unsigned int v) {
    char d[11]; int n = 0;
    do { d[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n) { char c[2] = { d[--n], 0 }; t_str(c); }
}

static void t_fix(int v) {                        // Q28 -> "-0.743643"
    if (v < 0) { t_str("-"); v = -v; }
    t_uint((unsigned int)v >> FRAC);
    unsigned int f = (unsigned int)(((unsigned long long)(v & (ONE - 1)) * 1000000u) >> FRAC);
    t_str(".");
    for (unsigned int p = 100000; p; p /= 10) { char c[2] = { '0' + (f / p) % 10, 0 }; t_str(c); }
}

static void t_ms(unsigned int cycles) {           // cycles -> "123 ms"
    t_uint(cycles / (CLK_HZ / 1000u));
    t_str(" ms");
}

// ---------------------------------------------------------------- palette
static void set_palette(void) {
    // a smooth cycle of 64 colors: dark blue -> white -> orange -> dark -> ...
    static const unsigned char keys[4][3] = { {0, 7, 100}, {255, 255, 255}, {255, 170, 0}, {0, 2, 0} };
    unsigned char rgb[255 * 3];
    for (int i = 0; i < 255; i++) {
        int t = i % 64, k = t / 16, f = t % 16;
        const unsigned char *a = keys[k], *b = keys[(k + 1) % 4];
        for (int c = 0; c < 3; c++) rgb[i * 3 + c] = a[c] + (b[c] - a[c]) * f / 16;
    }
    unsigned char black[3] = { 0, 0, 0 };
    gfx_palette(0, 1, black);                     // 0 = inside the set
    gfx_palette(1, 255, rgb);
}

// ---------------------------------------------------------------- the math
// high 32 bits of a 32x32 product: a single mulh instruction
static inline int mulh(int a, int b) { return (int)(((long long)a * b) >> 32); }

static int iterate(int cr, int ci) {
    // points inside the big cardioid or the circle left of it never escape: skip them
    // (they would otherwise cost maxit iterations each)
    int xq = cr - ONE / 4;
    long long q = ((long long)xq * xq + (long long)ci * ci) >> FRAC;          // Q28
    if (((q * (q + xq)) >> FRAC) * 4 <= ((long long)ci * ci) >> FRAC) return maxit;
    int xb = cr + ONE;
    if ((((long long)xb * xb + (long long)ci * ci) >> FRAC) * 16 <= ONE) return maxit;

    int zr = 0, zi = 0;
    for (int k = 0; k < maxit; k++) {
        // |z| > 2 means escaped; checking it first also keeps zr << 2 inside 32 bits
        if (zr >= 2 * ONE || zr <= -2 * ONE || zi >= 2 * ONE || zi <= -2 * ONE) return k;
        int zr2 = mulh(zr << 2, zr << 2);         // zr*zr in Q28
        int zi2 = mulh(zi << 2, zi << 2);
        if ((unsigned int)(zr2 + zi2) > 4u * ONE) return k;
        zi = (mulh(zr << 2, zi << 2) << 1) + ci;  // 2*zr*zi + ci
        zr = zr2 - zi2 + cr;
    }
    return maxit;
}

// draws one frame; returns 1 if the user did something meanwhile (the event is in *e)
static int draw(gfx_event *e, unsigned int *compute) {
    unsigned int busy = 0;
    int x0 = cx - step * (W / 2), y0 = cy - step * (H / 2);
    for (int y = 0; y < H; y++) {
        unsigned int t = rdcycle();
        int ci = y0 + step * y;
        for (int x = 0; x < W; x++) {
            int k = iterate(x0 + step * x, ci);
            row[x] = k == maxit ? 0 : 1 + k % 255;
        }
        busy += rdcycle() - t;
        gfx_row(y, row, W);
        if ((y & 7) == 7 && gfx_poll(e)) return 1;   // stay responsive during long frames
    }
    *compute = busy;
    return 0;
}

static void reset_view(void) {
    cx = -(3 * ONE / 4);                          // -0.75
    cy = 0;
    step = (int)((7u * ONE / 2) / W);             // 3.5 wide
}

static void status(unsigned int compute, unsigned int total, int done) {
    tlen = 0; text[0] = 0;
    t_str("x "); t_fix(cx); t_str("  y "); t_fix(cy);
    unsigned int zoom = (7u * ONE / 2) / W / (unsigned int)step;
    t_str("   zoom "); t_uint(zoom ? zoom : 1);
    t_str("x   iter "); t_uint(maxit);
    if (done) {
        t_str("   |   Venom: "); t_ms(compute);
        t_str(" math, "); t_ms(total); t_str(" with sending");
    } else {
        t_str("   |   drawing...");
    }
    gfx_status(text);
}

int main(void) {
    printf("\nMandelbrot explorer: look at the graphics window.\n");
    printf("left click = zoom in, right click = zoom out, middle = center, +/- = iterations,\n");
    printf("h = resolution, r = reset, q = quit\n");
    reset_view();
    gfx_event e;
    int have_event = 0, opened = 0;
    while (1) {
        if (opened != W) {                        // first frame, or the size changed
            gfx_open(W, H, SCALE, "Venom32 - Mandelbrot");
            set_palette();                        // Venom Studio keeps it, send it once
            opened = W;
        }
        status(0, 0, 0);
        unsigned int compute = 0, t0 = rdcycle();
        have_event = draw(&e, &compute);
        if (!have_event) {
            status(compute, rdcycle() - t0, 1);
            gfx_wait(&e);
        }

        if (e.type == 'C' || (e.type == 'K' && e.b == 'q')) break;
        if (e.type == 'M') {
            int px = cx + step * (e.x - W / 2), py = cy + step * (e.y - H / 2);
            if (e.b == 1 && step >= 16) { cx = px; cy = py; step /= 4; }
            else if (e.b == 3 && step < 2 * ONE / W) { step *= 4; }   // at most 8 wide
            else if (e.b == 2) { cx = px; cy = py; }
        } else if (e.type == 'K') {
            if (e.b == '+' && maxit < 1024) maxit *= 2;
            if (e.b == '-' && maxit > 16) maxit /= 2;
            if (e.b == 'r') { reset_view(); maxit = 128; }
            if (e.b == 'h') {
                int big = W == 160;
                unsigned int width = (unsigned int)step * W;
                W = big ? 320 : 160; H = big ? 240 : 120; SCALE = big ? 2 : 4;
                step = (int)(width / W);
            }
        }
    }
    printf("Bye!\n");
    return 0;
}
