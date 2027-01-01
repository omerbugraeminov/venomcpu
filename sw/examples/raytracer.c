// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: GPL-3.0-only
// Source: https://github.com/omerbugraeminov/venomcpu

// A ray tracer: three shiny balls over a checkerboard, with shadows and reflections.
// Every pixel shoots a ray into the scene and follows its bounces, all in fixed point math
// (multiplies, divisions and square roots). Venom works for a while, then you get a picture.
//
// h  resolution: 160x120 / 320x240 / 640x480   a  anti-aliasing on/off (4 rays per pixel, 4x slower)
// r  render again                      q  (or close the window) quit

#include "venom.h"
#include "gfx.h"

#define CLK_HZ 99000000u
#define FB     16                      // fixed point: 16 fractional bits (Q16)
#define ONE    (1 << FB)
#define MAX_DEPTH 3                    // reflections followed per ray

typedef long long i64;
typedef struct { int x, y, z; } vec;

static int W = 160, H = 120, SCALE = 4, aa = 0;
static unsigned int rays;
static unsigned char row[640];

static unsigned int rdcycle(void) { unsigned int x; __asm__ volatile("csrr %0, mcycle" : "=r"(x)); return x; }

// ---------------------------------------------------------------- fixed point
static inline int fmul(int a, int b) { return (int)(((i64)a * b) >> FB); }
// (a << 16) / b without a 64-bit division routine: long division, one quotient bit per step
static int fdiv(int a, int b) {
    int neg = (a < 0) ^ (b < 0);
    unsigned long long n = (unsigned long long)(a < 0 ? -a : a) << FB;
    unsigned int d = b < 0 ? -b : b, q = 0;
    unsigned long long r = n >> 32;
    if (r >= d) return neg ? -0x7fffffff : 0x7fffffff;     // too big: saturate
    for (int i = 31; i >= 0; i--) {
        r = (r << 1) | ((n >> i) & 1);
        if (r >= d) { r -= d; q |= 1u << i; }
    }
    return neg ? -(int)q : (int)q;
}

static unsigned int isqrt64(unsigned long long n) {         // floor(sqrt(n)), bit by bit
    unsigned long long r = 0, bit = 1ull << 62;
    while (bit > n) bit >>= 2;
    while (bit) {
        if (n >= r + bit) { n -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return (unsigned int)r;
}
static int fsqrt(int a) { return a <= 0 ? 0 : (int)isqrt64((unsigned long long)a << FB); }

static vec v(int x, int y, int z) { vec r = { x, y, z }; return r; }
static vec add(vec a, vec b) { return v(a.x + b.x, a.y + b.y, a.z + b.z); }
static vec sub(vec a, vec b) { return v(a.x - b.x, a.y - b.y, a.z - b.z); }
static vec scale(vec a, int s) { return v(fmul(a.x, s), fmul(a.y, s), fmul(a.z, s)); }
static int dot(vec a, vec b) { return (int)(((i64)a.x * b.x + (i64)a.y * b.y + (i64)a.z * b.z) >> FB); }
static vec norm(vec a) {
    int len = fsqrt(dot(a, a));
    return len ? v(fdiv(a.x, len), fdiv(a.y, len), fdiv(a.z, len)) : a;
}

// ---------------------------------------------------------------- scene
#define F(x) ((int)((x) * ONE))
typedef struct { vec c; int r, r2; vec color; int refl; } sphere;
static sphere balls[3] = {
    { {F(-1.4), F(0.8), F(1.0)}, F(0.8), 0, {F(0.95), F(0.25), F(0.2)},  F(0.35) },   // red
    { {F(0.4),  F(1.0), F(2.4)}, F(1.0), 0, {F(0.9),  F(0.9),  F(0.95)}, F(0.8)  },   // mirror
    { {F(1.7),  F(0.55), F(0.6)}, F(0.55), 0, {F(0.2), F(0.5),  F(1.0)},  F(0.3)  },  // blue
};
static vec light;                      // direction towards the light (normalized)
static const vec cam = { F(0), F(1.3), F(-3.2) };

// nearest hit along o + t*d; returns t (0 = nothing), sets *id: 0..2 ball, 3 floor
static int hit(vec o, vec d, int *id) {
    int best = 0;
    for (int i = 0; i < 3; i++) {
        vec oc = sub(o, balls[i].c);
        int b = dot(oc, d);
        int c = dot(oc, oc) - balls[i].r2;
        int disc = fmul(b, b) - c;
        if (disc <= 0) continue;
        int s = fsqrt(disc);
        int t = -b - s;
        if (t < F(0.002)) t = -b + s;
        if (t > F(0.002) && (!best || t < best)) { best = t; *id = i; }
    }
    if (d.y < -F(0.001)) {                                   // floor: y = 0
        int t = fdiv(o.y, -d.y);
        if (t > F(0.002) && t < F(40) && (!best || t < best)) { best = t; *id = 3; }
    }
    return best;
}

static vec trace(vec o, vec d, int depth) {
    rays++;
    int id, t = hit(o, d, &id);
    if (!t) {                                                // sky: blue, lighter near the horizon
        int k = d.y > 0 ? d.y : 0;
        return v(F(0.55) - fmul(k, F(0.4)), F(0.7) - fmul(k, F(0.35)), F(0.95));
    }
    vec p = add(o, scale(d, t)), n, base;
    int refl;
    if (id == 3) {
        n = v(0, ONE, 0);
        int check = ((p.x >> FB) + (p.z >> FB) + 1000) & 1;
        base = check ? v(F(0.9), F(0.9), F(0.85)) : v(F(0.15), F(0.15), F(0.18));
        refl = F(0.25);
    } else {
        n = norm(sub(p, balls[id].c));
        base = balls[id].color;
        refl = balls[id].refl;
    }
    // light: ambient + diffuse, unless something is between the point and the light
    int diff = dot(n, light), shadow_id;
    if (diff < 0) diff = 0;
    if (diff && hit(add(p, scale(n, F(0.01))), light, &shadow_id)) diff = 0;
    int lit = F(0.18) + fmul(diff, F(0.82));
    vec col = scale(base, lit);

    // shiny highlight: (reflection . light) ^ 32
    vec r = sub(d, scale(n, 2 * dot(d, n)));
    int sp = dot(r, light);
    if (sp > 0 && diff) {
        for (int i = 0; i < 5; i++) sp = fmul(sp, sp);
        col = add(col, v(sp, sp, sp));
    }
    // reflection: follow the bounced ray and mix it in
    if (depth < MAX_DEPTH && refl) {
        vec rc = trace(add(p, scale(n, F(0.01))), r, depth + 1);
        col = add(scale(col, ONE - refl), scale(rc, refl));
    }
    return col;
}

// ---------------------------------------------------------------- colors: RGB 3-3-2 with dithering
static void set_palette(void) {
    unsigned char rgb[256 * 3];
    for (int i = 0; i < 256; i++) {
        rgb[i * 3 + 0] = (i >> 5) * 255 / 7;
        rgb[i * 3 + 1] = ((i >> 2) & 7) * 255 / 7;
        rgb[i * 3 + 2] = (i & 3) * 255 / 3;
    }
    gfx_palette(0, 256, rgb);
}

static int chan(int c, int levels, int dither) {           // Q16 color -> 0..levels-1
    if (c < 0) c = 0;
    if (c > ONE) c = ONE;
    int v = (c * (levels - 1) + dither) >> FB;
    return v > levels - 1 ? levels - 1 : v;
}

static unsigned char pixel(int x, int y) {
    static const unsigned char bayer[4][4] = { {0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5} };
    vec sum = v(0, 0, 0);
    int n = aa ? 2 : 1;
    for (int sy = 0; sy < n; sy++)
        for (int sx = 0; sx < n; sx++) {
            // screen point -> ray direction (the screen is 2.4 units wide, 2 units in front)
            int px = ((2 * x * n + 2 * sx + 1 - W * n) << FB) / (W * n);      // -1 .. 1
            int py = ((H * n - (2 * y * n + 2 * sy + 1)) << FB) / (W * n);
            vec d = norm(v(fmul(px, F(1.2)), fmul(py, F(1.2)), F(1.6)));
            sum = add(sum, trace(cam, d, 0));
        }
    if (aa) sum = v(sum.x >> 2, sum.y >> 2, sum.z >> 2);
    int dth = (bayer[y & 3][x & 3] * ONE + ONE / 2) >> 4;
    return chan(sum.x, 8, dth) << 5 | chan(sum.y, 8, dth) << 2 | chan(sum.z, 4, dth);
}

// ---------------------------------------------------------------- status text
static char text[160];
static int tlen;
static void t_str(const char *s) { while (*s && tlen < (int)sizeof text - 1) text[tlen++] = *s++; text[tlen] = 0; }
static void t_uint(unsigned int v) {
    char d[11]; int n = 0;
    do { d[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n) { char c[2] = { d[--n], 0 }; t_str(c); }
}
static void t_secs(unsigned int ms) { t_uint(ms / 1000); t_str("."); t_uint(ms / 100 % 10); t_str(" s"); }

int main(void) {
    printf("\nRay tracer: look at the graphics window.\n");
    printf("h = resolution (160x120, 320x240, 640x480), a = anti-aliasing, r = render again, q = quit\n");
    for (int i = 0; i < 3; i++) balls[i].r2 = fmul(balls[i].r, balls[i].r);
    light = norm(v(F(-0.6), F(1.0), F(-0.5)));

    gfx_event e;
    int opened = 0;
    while (1) {
        if (opened != W) { gfx_open(W, H, SCALE, "Venom32 - Ray tracer"); set_palette(); opened = W; }
        rays = 0;
        unsigned int math = 0, start = rdcycle();
        int stopped = 0;
        for (int y = 0; y < H && !stopped; y++) {
            unsigned int t = rdcycle();
            for (int x = 0; x < W; x++) row[x] = pixel(x, y);
            math += rdcycle() - t;
            gfx_row(y, row, W);
            if ((y & 7) == 7) {
                tlen = 0; text[0] = 0;
                t_str("rendering "); t_uint(W); t_str("x"); t_uint(H); if (aa) t_str(" anti-aliased");
                t_str("...  row "); t_uint(y + 1); t_str(" / "); t_uint(H);
                t_str("   "); t_secs(math / (CLK_HZ / 1000u));
                gfx_status(text);
                if (gfx_poll(&e)) stopped = 1;
            }
        }
        if (!stopped) {
            unsigned int ms = math / (CLK_HZ / 1000u), total = (rdcycle() - start) / (CLK_HZ / 1000u);
            tlen = 0; text[0] = 0;
            t_str("done: "); t_uint(W); t_str("x"); t_uint(H); if (aa) t_str(" anti-aliased");
            t_str("   Venom: "); t_secs(ms); t_str(" math, "); t_uint(rays); t_str(" rays (");
            t_uint(ms ? rays / ms * 1000 : rays); t_str("/s)   total "); t_secs(total);
            gfx_status(text);
            gfx_wait(&e);
        }
        if (e.type == 'C' || (e.type == 'K' && e.b == 'q')) break;
        if (e.type == 'K' && e.b == 'h') {
            if (W == 160) { W = 320; H = 240; SCALE = 2; }
            else if (W == 320) { W = 640; H = 480; SCALE = 1; }
            else { W = 160; H = 120; SCALE = 4; }
        }
        if (e.type == 'K' && e.b == 'a') aa = !aa;
    }
    printf("Bye!\n");
    return 0;
}
