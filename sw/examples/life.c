// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: GPL-3.0-only
// Source: https://github.com/omerbugraeminov/venomcpu

// Conway's Game of Life in a graphics window.
//
// Rules: a live cell with 2 or 3 live neighbours stays alive, a dead cell with exactly 3 comes
// alive, everything else dies. The edges wrap around (the world is a torus).
//
// space  pause / run          n  one step (while paused)
// click  add / remove a cell  r  random world      g  glider gun
// c      clear                q  (or close the window) quit
//
// Colors show age: new cells are bright, cells that have lived a while turn blue.
// Only the changed part of each row is sent, so a quiet world updates fast.

#include "venom.h"
#include "gfx.h"

#define CLK_HZ 99000000u
#define W 160
#define H 120

// two worlds with a 1-cell border (copied from the opposite edge for wrap-around)
static unsigned char wa[H + 2][W + 2], wb[H + 2][W + 2];
static unsigned char (*cur)[W + 2] = wa, (*nxt)[W + 2] = wb;   // value = age (0 = dead)
static unsigned char row[W];
static unsigned int seed = 12345;

static unsigned int rdcycle(void) { unsigned int x; __asm__ volatile("csrr %0, mcycle" : "=r"(x)); return x; }
static unsigned int rnd(void) { seed = seed * 1103515245u + 12345u; return seed >> 16; }

static int color(int age) { return age == 0 ? 0 : age < 4 ? age : 4; }   // 1..3 young, 4 old

// ---------------------------------------------------------------- tiny string builder
static char text[160];
static int tlen;
static void t_str(const char *s) { while (*s && tlen < (int)sizeof text - 1) text[tlen++] = *s++; text[tlen] = 0; }
static void t_uint(unsigned int v) {
    char d[11]; int n = 0;
    do { d[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n) { char c[2] = { d[--n], 0 }; t_str(c); }
}

// ---------------------------------------------------------------- world
static void clear(void) {
    for (int y = 0; y < H + 2; y++)
        for (int x = 0; x < W + 2; x++) cur[y][x] = nxt[y][x] = 0;
}

static void randomize(void) {
    clear();
    for (int y = 1; y <= H; y++)
        for (int x = 1; x <= W; x++) cur[y][x] = (rnd() % 100) < 30;
}

static void glider_gun(void) {
    // Gosper glider gun: (x, y) of each live cell
    static const unsigned char g[][2] = {
        {1,5},{1,6},{2,5},{2,6},{11,5},{11,6},{11,7},{12,4},{12,8},{13,3},{13,9},{14,3},{14,9},
        {15,6},{16,4},{16,8},{17,5},{17,6},{17,7},{18,6},{21,3},{21,4},{21,5},{22,3},{22,4},
        {22,5},{23,2},{23,6},{25,1},{25,2},{25,6},{25,7},{35,3},{35,4},{36,3},{36,4} };
    clear();
    for (unsigned int i = 0; i < sizeof g / sizeof g[0]; i++) cur[g[i][1] + 10][g[i][0] + 10] = 1;
}

static void wrap(unsigned char (*w)[W + 2]) {
    for (int x = 1; x <= W; x++) { w[0][x] = w[H][x]; w[H + 1][x] = w[1][x]; }
    for (int y = 0; y <= H + 1; y++) { w[y][0] = w[y][W]; w[y][W + 1] = w[y][1]; }
}

// one generation: cur -> nxt; returns the number of live cells
static unsigned int step(void) {
    unsigned int live = 0;
    wrap(cur);
    for (int y = 1; y <= H; y++) {
        const unsigned char *up = cur[y - 1], *mid = cur[y], *dn = cur[y + 1];
        unsigned char *out = nxt[y];
        for (int x = 1; x <= W; x++) {
            int n = (up[x - 1] != 0) + (up[x] != 0) + (up[x + 1] != 0)
                  + (mid[x - 1] != 0)                + (mid[x + 1] != 0)
                  + (dn[x - 1] != 0) + (dn[x] != 0) + (dn[x + 1] != 0);
            int a = mid[x];
            int alive = n == 3 || (a && n == 2);
            out[x] = alive ? (a < 255 ? a + 1 : 255) : 0;
            live += alive;
        }
    }
    return live;
}

// sends the rows of new that look different from old (only the changed part of each row)
static void show(unsigned char (*old)[W + 2], unsigned char (*new_)[W + 2], int all) {
    for (int y = 1; y <= H; y++) {
        int first = -1, last = -1;
        for (int x = 1; x <= W; x++) {
            int c = color(new_[y][x]);
            row[x - 1] = c;
            if (all || c != color(old[y][x])) { if (first < 0) first = x - 1; last = x - 1; }
        }
        if (first >= 0) gfx_span(first, y - 1, row + first, last - first + 1);
    }
}

static void status(unsigned int gen, unsigned int live, unsigned int math, unsigned int total, int paused) {
    tlen = 0; text[0] = 0;
    t_str("generation "); t_uint(gen);
    t_str("   live "); t_uint(live);
    if (paused) t_str("   PAUSED (space = run, n = step, click = edit)");
    else {
        t_str("   |   Venom: "); t_uint(math / (CLK_HZ / 10000u) / 10); t_str(".");
        t_uint(math / (CLK_HZ / 10000u) % 10); t_str(" ms per step");
        if (total) { t_str(", "); t_uint(CLK_HZ / total); t_str(" steps/s with sending"); }
    }
    gfx_status(text);
}

int main(void) {
    printf("\nGame of Life: look at the graphics window.\n");
    printf("space = pause/run, n = step, click = toggle cell, r = random, g = glider gun, c = clear, q = quit\n");
    static const unsigned char pal[4 * 3] = { 120, 255, 120,   220, 255, 90,   90, 230, 255,   40, 110, 255 };
    gfx_open(W, H, 4, "Venom32 - Game of Life");
    gfx_palette(1, 4, pal);
    gfx_clear(0);
    randomize();
    show(nxt, cur, 1);

    unsigned int gen = 0, live = 0, math = 0, total = 0;
    int paused = 0;
    gfx_event e;
    while (1) {
        int one = 0;
        status(gen, live, math, total, paused);
        if (paused) gfx_wait(&e); else if (!gfx_poll(&e)) e.type = 0;

        if (e.type == 'C' || (e.type == 'K' && e.b == 'q')) break;
        if (e.type == 'K') {
            unsigned char k = e.b;
            if (k == ' ') paused = !paused;
            if (k == 'n') one = 1;
            if (k == 'r' || k == 'g' || k == 'c') {
                if (k == 'r') { seed += rdcycle(); randomize(); }
                if (k == 'g') glider_gun();
                if (k == 'c') { clear(); paused = 1; }
                gen = 0;
                show(nxt, cur, 1);
            }
        } else if (e.type == 'M' && e.x >= 0 && e.x < W && e.y >= 0 && e.y < H) {
            unsigned char *c = &cur[e.y + 1][e.x + 1];
            *c = *c ? 0 : 1;
            unsigned char px = color(*c);
            gfx_span(e.x, e.y, &px, 1);
        }

        if (!paused || one) {
            unsigned int t0 = rdcycle();
            live = step();
            math = rdcycle() - t0;
            show(cur, nxt, 0);
            unsigned char (*t)[W + 2] = cur; cur = nxt; nxt = t;
            gen++;
            total = rdcycle() - t0;
        }
    }
    printf("Bye!\n");
    return 0;
}
