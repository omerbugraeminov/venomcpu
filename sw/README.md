# Venom32 software folder (sw/)

Everything you need to run C programs on Venom32.

## How it works
1. The board is flashed once with the **bootloader** (`src/program0..3.hex` = bootloader).
2. Your C program is compiled -> `build/<name>.bin`.
3. Venom Studio (or `tools/venomload.py`) sends the program over UART; Venom writes it to 0x1000 and runs it.
4. When the program ends (`main` returns), control goes back to the bootloader, so you can send a new program.

## Memory map
| Address | What |
|---|---|
| 0x0000 - 0x0FFF | bootloader |
| 0x1000 - 0xEFFF | user program (up to 56 KB) |
| ... 0xFF00 | stack (grows down) |
| 0xFFF0 | UART: write = send, read = bit0 TX busy, bit1 RX byte ready |
| 0xFFF4 | UART: read = received byte |

## Building
Install LLVM once (Windows):  `winget install LLVM.LLVM`  (then close and reopen the terminal)
```
python sw/build.py sw/examples/echo.c     # -> sw/build/echo.bin
python sw/build.py boot                   # -> sw/build/boot_hex/program0..3.hex (copied to src/)
```
On Linux, `./build.sh` does the same.
Compiler: clang (RISC-V target), `-march=rv32ima_zicsr_zifencei_zba_zbb_zbs -O2 -mtune=sifive-7-series`. The `-mtune` option makes the compiler schedule instructions around Venom's pipeline stalls (CoreMark: 1.58 → 1.76 CoreMark/MHz).

## Examples
| File | What it does |
|---|---|
| `examples/shell.c` | **Venom Shell**: a small command line. `help`, `info`, `calc`, `primes`, `bench` (cycles, instructions and IPC of small loops), `mandel` (draws the Mandelbrot set), `dump` / `peek` / `poke` memory, `uptime`, `exit`. |
| `examples/fractal.c` | **Mandelbrot explorer** in a graphics window: click to zoom in, right click to zoom out, `+`/`-` iterations, `h` resolution. Venom does the math (fixed point, `mulh`) and shows how long each frame took. |
| `examples/life.c` | **Game of Life** (160x120, wraps around) in a graphics window: `space` pause, `n` step, click to toggle cells, `r` random, `g` glider gun, `c` clear. Shows ms per generation. |
| `examples/connect4.c` | **Connect Four against Venom**: a negamax / alpha-beta search; shows think time and positions per second. `+`/`-` search depth, `v` Venom moves, `n` new game. A pure CPU workout. |
| `examples/raytracer.c` | **Ray tracer**: three shiny balls over a checkerboard with shadows and reflections, all in fixed point (multiply, divide, square root). `h` 160x120 / 320x240 / 640x480, `a` anti-aliasing. About 2 s at 160x120 on the board; shows rays per second. |
| `examples/echo.c` | Echoes what you type in upper case. |

## Venom Studio (the easy way)
Double-click `sw/VenomStudio.bat` (or run `python sw/tools/venomstudio.py`). One window does everything:
- pick the COM port and a `.c` (or `.bin`) file,
- **Build & Upload (F5)**: compiles with `build.py`, sends the program to the bootloader and runs it,
- the built-in terminal shows what Venom prints and sends what you type (no PuTTY needed),
- a **graphics window** opens by itself when a program draws with `lib/gfx.h` (see below).

If a program is already running, Venom Studio asks you to press **S1** (reset) on the board and uploads as soon as the bootloader prompt appears. Needs `pyserial` (it offers to install it) and LLVM for compiling.

## Uploading from the command line
```
pip install pyserial
python sw/tools/venomload.py COM4 sw/build/echo.bin
```
PuTTY must be closed (only one program can use the COM port). The reset button (S1) restarts the bootloader.
Pressing `R` at the bootloader prompt runs the last program in memory again.

## Graphics (lib/gfx.h)
Any program can draw a picture that Venom Studio shows in its own window; it is sent over the same UART as text, in small packets that the terminal never shows. Pixels are palette indexes (0..255).

```c
#include "gfx.h"
gfx_open(160, 120, 4, "My picture");    // 160x120 pixels, each shown 4x4; opens the window
gfx_palette(1, 1, (unsigned char[]){255, 128, 0});  // color 1 = orange (optional)
gfx_rect(10, 10, 50, 30, 1);            // filled rectangle
gfx_row(y, pixels, 160);                // one row; runs of the same color are compressed
gfx_status("frame 12 ms");              // text under the picture
gfx_event e;
gfx_wait(&e);                           // e.type: 'M' click (e.b = button, e.x, e.y), 'K' key (e.b), 'C' closed
```
`gfx_poll(&e)` checks for an event without waiting. Events only travel when the program asks for them, because Venom's UART receiver holds a single byte. At 115200 baud the link carries about 11 KB/s, so a 160x120 picture takes roughly half a second to arrive. Graphics programs need Venom Studio (`venomload.py` would print the packets as garbage).

Every `.c` file in `lib/` is built into each program; code you don't call is left out (`--gc-sections`).

## Library (lib/venom.h)
`putc`, `getc`, `kbhit`, `puts`, `printf` (%d %u %x %c %s), `memset`, `memcpy`.
Note: RX has a single-byte buffer; bytes that arrive too fast may be lost (Venom Studio sends pasted text slowly for this reason).

## License

The software in `sw/` is licensed under the [GNU General Public License v3](LICENSE) (GPL-3.0). The hardware in `src/` is under CERN-OHL-S-2.0 (see the [main README](../README.md#license)).
