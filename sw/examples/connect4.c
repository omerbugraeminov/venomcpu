// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: GPL-3.0-only
// Source: https://github.com/omerbugraeminov/venomcpu

// Connect Four against Venom. Venom searches the game tree (negamax with alpha-beta pruning)
// and shows how many positions it looked at per second: a pure CPU workout.
//
// click a column  drop your piece (you are red, Venom is yellow)
// + / -           Venom searches deeper / shallower (stronger / faster)
// v               let Venom move now (e.g. to let it start)
// n               new game        q (or close the window)  quit

#include "venom.h"
#include "gfx.h"

#define CLK_HZ 99000000u
#define COLS 7
#define ROWS 6
#define CELL 40
#define PW (COLS * CELL)
#define PH (ROWS * CELL + 8)

enum { EMPTY, HUMAN, VENOM };
enum { C_BG = 1, C_HOLE, C_RED, C_YELLOW, C_WIN, C_TEXT };

static unsigned char board[ROWS][COLS];      // row 0 = bottom
static unsigned char height[COLS];
static int depth = 7;
static unsigned int nodes;
static const int order[COLS] = { 3, 2, 4, 1, 5, 0, 6 };   // try the middle first: better pruning

static unsigned int rdcycle(void) { unsigned int x; __asm__ volatile("csrr %0, mcycle" : "=r"(x)); return x; }

// ---------------------------------------------------------------- rules
// a move can only win through the piece just dropped: check the 4 lines through it
static int wins_at(int r, int c, int p) {
    static const int d[4][2] = { {0, 1}, {1, 0}, {1, 1}, {1, -1} };
    for (int k = 0; k < 4; k++) {
        int n = 1;
        for (int s = -1; s <= 1; s += 2)
            for (int i = 1; i < 4; i++) {
                int rr = r + s * i * d[k][0], cc = c + s * i * d[k][1];
                if (rr < 0 || rr >= ROWS || cc < 0 || cc >= COLS || board[rr][cc] != p) break;
                n++;
            }
        if (n >= 4) return 1;
    }
    return 0;
}

// score of a position for player p: every window of 4 cells that only one player uses
static int evaluate(int p) {
    static const int value[5] = { 0, 1, 8, 50, 10000 };
    static const int d[4][2] = { {0, 1}, {1, 0}, {1, 1}, {1, -1} };
    int score = 0;
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++)
            for (int k = 0; k < 4; k++) {
                int re = r + 3 * d[k][0], ce = c + 3 * d[k][1];
                if (re < 0 || re >= ROWS || ce < 0 || ce >= COLS) continue;
                int mine = 0, theirs = 0;
                for (int i = 0; i < 4; i++) {
                    int v = board[r + i * d[k][0]][c + i * d[k][1]];
                    mine += v == p;
                    theirs += v && v != p;
                }
                if (!theirs) score += value[mine];
                else if (!mine) score -= value[theirs];
            }
    return score;
}

// negamax with alpha-beta: best score for p, looking `left` moves ahead
static int search(int p, int left, int alpha, int beta, int moves) {
    nodes++;
    if (moves == ROWS * COLS) return 0;                  // board full: draw
    if (left == 0) return evaluate(p);
    for (int i = 0; i < COLS; i++) {
        int c = order[i];
        if (height[c] == ROWS) continue;
        int r = height[c];
        board[r][c] = p; height[c]++;
        int s = wins_at(r, c, p) ? 1000000 + left          // win sooner = better
                                 : -search(3 - p, left - 1, -beta, -alpha, moves + 1);
        board[r][c] = EMPTY; height[c]--;
        if (s > alpha) alpha = s;
        if (alpha >= beta) break;                         // the opponent won't allow this line
    }
    return alpha;
}

static int best_move(int moves, int *score) {
    int best = -1, alpha = -2000000;
    for (int i = 0; i < COLS; i++) {
        int c = order[i];
        if (height[c] == ROWS) continue;
        int r = height[c];
        board[r][c] = VENOM; height[c]++;
        int s = wins_at(r, c, VENOM) ? 1000000 + depth
                                     : -search(HUMAN, depth - 1, -2000000, -alpha, moves + 1);
        board[r][c] = EMPTY; height[c]--;
        if (best < 0 || s > alpha) { alpha = s; best = c; }
    }
    *score = alpha;
    return best;
}

// ---------------------------------------------------------------- drawing
static void disc(int c, int r, int color) {
    int cx = c * CELL + CELL / 2, cy = (ROWS - 1 - r) * CELL + CELL / 2 + 4, rad = CELL / 2 - 4;
    for (int dy = -rad; dy <= rad; dy++) {
        int dx = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= rad * rad) dx++;
        gfx_rect(cx - dx, cy + dy, 2 * dx + 1, 1, color);
    }
}

static void draw_board(void) {
    gfx_clear(C_BG);
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++)
            disc(c, r, board[r][c] == HUMAN ? C_RED : board[r][c] == VENOM ? C_YELLOW : C_HOLE);
}

// ---------------------------------------------------------------- status text
static char text[180];
static int tlen;
static void t_str(const char *s) { while (*s && tlen < (int)sizeof text - 1) text[tlen++] = *s++; text[tlen] = 0; }
static void t_int(int v) {
    char d[12]; int n = 0; unsigned int u = v < 0 ? -v : v;
    if (v < 0) t_str("-");
    do { d[n++] = '0' + u % 10; u /= 10; } while (u);
    while (n) { char c[2] = { d[--n], 0 }; t_str(c); }
}

static void say(const char *msg) { tlen = 0; text[0] = 0; t_str(msg); gfx_status(text); }

int main(void) {
    printf("\nConnect Four: play in the graphics window. Click a column to drop your piece.\n");
    printf("+/- = Venom thinks deeper/shallower, v = Venom moves, n = new game, q = quit\n");
    static const unsigned char pal[6 * 3] = {
        20, 60, 160,    10, 25, 70,    230, 40, 50,    250, 210, 40,    120, 255, 120,   255, 255, 255 };
    gfx_open(PW, PH, 2, "Venom32 - Connect Four");
    gfx_palette(C_BG, 6, pal);

    gfx_event e;
    int moves = 0, over = 0;
    draw_board();
    say("Your move (red). Click a column.");
    while (1) {
        gfx_wait(&e);
        if (e.type == 'C' || (e.type == 'K' && e.b == 'q')) break;
        int venom_turn = 0;
        if (e.type == 'K') {
            if (e.b == 'n') {
                for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) board[r][c] = EMPTY;
                for (int c = 0; c < COLS; c++) height[c] = 0;
                moves = over = 0;
                draw_board();
                say("New game. Your move (red), or press v to let Venom start.");
            }
            if (e.b == '+' && depth < 14) depth++;
            if (e.b == '-' && depth > 1) depth--;
            if (e.b == '+' || e.b == '-') {
                tlen = 0; t_str("Venom now looks "); t_int(depth); t_str(" moves ahead."); gfx_status(text);
            }
            if (e.b == 'v' && !over) venom_turn = 1;
        } else if (e.type == 'M' && !over) {
            int c = e.x / CELL;
            if (c < 0 || c >= COLS || height[c] == ROWS) continue;
            int r = height[c]++;
            board[r][c] = HUMAN;
            moves++;
            disc(c, r, C_RED);
            if (wins_at(r, c, HUMAN)) { over = 1; say("You win! (n = new game)"); continue; }
            if (moves == ROWS * COLS) { over = 1; say("Draw. (n = new game)"); continue; }
            venom_turn = 1;
        }
        if (!venom_turn) continue;

        tlen = 0; t_str("Venom is thinking ("); t_int(depth); t_str(" moves ahead)..."); gfx_status(text);
        nodes = 0;
        int score;
        unsigned int t = rdcycle();
        int c = best_move(moves, &score);
        t = rdcycle() - t;
        int r = height[c]++;
        board[r][c] = VENOM;
        moves++;
        disc(c, r, C_YELLOW);

        unsigned int ms = t / (CLK_HZ / 1000u);
        unsigned int per_s = ms ? nodes / ms * 1000u : nodes * 1000u;
        tlen = 0;
        if (wins_at(r, c, VENOM)) { over = 1; t_str("Venom wins!  "); }
        else if (moves == ROWS * COLS) { over = 1; t_str("Draw.  "); }
        else if (score > 900000) t_str("Venom sees a forced win.  ");
        else if (score < -900000) t_str("Venom sees it is lost.  ");
        t_str("Thought "); t_int(ms); t_str(" ms, ");
        t_int(nodes); t_str(" positions ("); t_int(per_s); t_str("/s), depth "); t_int(depth);
        gfx_status(text);
    }
    printf("Bye!\n");
    return 0;
}
