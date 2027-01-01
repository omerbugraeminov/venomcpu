// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: GPL-3.0-only
// Source: https://github.com/omerbugraeminov/venomcpu

// Timer interrupt demo.
//
// Part 1: does the same calculation twice, first with interrupts off, then with an interrupt
//         every 2000 clocks. Both results must be the same: an interrupt may stop the program
//         anywhere, but the program must not notice it.
// Part 2: main() counts prime numbers and never looks at the clock. The line that appears every
//         second is printed by the interrupt handler.  q = quit

#include "venom.h"

#ifndef CLK_HZ
#define CLK_HZ 99000000u
#endif

#define MTIME_LO     (*(volatile unsigned int *)0xFFE0)
#define MTIME_HI     (*(volatile unsigned int *)0xFFE4)
#define MTIMEGOAL_LO (*(volatile unsigned int *)0xFFE8)
#define MTIMEGOAL_HI (*(volatile unsigned int *)0xFFEC)

#define MSTATUS_MIE  0x8u          // mstatus bit 3: interrupts allowed
#define MIE_TIMER    0x80u         // mie bit 7: timer interrupt allowed
#define CAUSE_TIMER  0x80000007u

static unsigned long long goal;               // time of the next interrupt
static unsigned int period;                   // clocks between two interrupts
static volatile unsigned int interrupts;      // how many interrupts were taken
static volatile unsigned int primes, number;  // written by main, printed by the handler
static volatile int show;                     // 1 = the handler prints a line

static unsigned long long now(void) {
    unsigned int hi, lo;
    do { hi = MTIME_HI; lo = MTIME_LO; } while (hi != MTIME_HI);   // LO may overflow between the reads
    return ((unsigned long long)hi << 32) | lo;
}

static void set_goal(unsigned long long t) {
    MTIMEGOAL_HI = 0xFFFFFFFFu;               // keep the goal far away while only half of it is new
    MTIMEGOAL_LO = (unsigned int)t;
    MTIMEGOAL_HI = (unsigned int)(t >> 32);
}

// The "interrupt" attribute makes the compiler save every register it uses and return with mret.
__attribute__((interrupt("machine"), aligned(4)))
static void handler(void) {
    unsigned int cause, pc;
    __asm__ volatile("csrr %0, mcause" : "=r"(cause));
    __asm__ volatile("csrr %0, mepc" : "=r"(pc));
    if (cause != CAUSE_TIMER) {               // not ours: a real error in the program
        printf("\n*** trap: mcause=%x mepc=%x. Press S1 (reset).\n", cause, pc);
        while (1) ;
    }
    goal += period;
    set_goal(goal);                           // this also ends the current request
    interrupts++;
    if (show)
        printf("[%u s] main is at %x, numbers tried: %u, primes: %u\n", interrupts, pc, number, primes);
}

static void timer_on(unsigned int clocks) {
    interrupts = 0;
    period = clocks;
    goal = now() + clocks;
    set_goal(goal);
    __asm__ volatile("csrw mtvec, %0" : : "r"(handler));
    __asm__ volatile("csrs mie, %0" : : "r"(MIE_TIMER));
    __asm__ volatile("csrs mstatus, %0" : : "r"(MSTATUS_MIE));
}

static void timer_off(void) {
    __asm__ volatile("csrc mstatus, %0" : : "r"(MSTATUS_MIE));
    __asm__ volatile("csrc mie, %0" : : "r"(MIE_TIMER));
}

// Uses the slow parts of the CPU too: multiply, divide, load and store.
static unsigned int table[64];
__attribute__((noinline))
static unsigned int calculate(void) {
    unsigned int x = 12345;
    for (int i = 0; i < 64; i++) table[i] = i;
    for (unsigned int i = 1; i <= 20000; i++) {
        x = x * 1103515245u + 12345u;
        table[x >> 26] += x / i;
        x ^= table[i & 63] % (i + 7);
    }
    return x;
}

static int is_prime(unsigned int n) {
    if (n < 2) return 0;
    for (unsigned int d = 2; d * d <= n; d++)
        if (n % d == 0) return 0;
    return 1;
}

int main(void) {
    printf("\nTimer interrupt demo\n\n");

    unsigned int off = calculate();
    printf("1) interrupts off: result %x\n", off);
    timer_on(2000);
    unsigned int on = calculate();
    timer_off();
    printf("   interrupts on:  result %x, %u interrupts  ->  %s\n\n",
           on, interrupts, on == off && interrupts ? "OK" : "WRONG");

    printf("2) main() counts primes, the handler prints once a second. q = quit\n");
    show = 1;
    timer_on(CLK_HZ);
    for (unsigned int n = 0; ; n++) {
        if (is_prime(n)) primes++;
        number = n + 1;
        if (kbhit() && getc() == 'q') break;
    }
    timer_off();
    printf("Bye! Returning to the bootloader.\n");
    return 0;
}
