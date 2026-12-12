# Venom32 software folder (sw/)

Everything you need to run C programs on Venom32.

## How it works
1. The board is flashed once with the **bootloader** (`src/program0..3.hex` = bootloader).
2. Your C program is compiled -> `build/<name>.bin`.
3. `tools/venomload.py` sends the program over UART; Venom writes it to 0x1000 and runs it.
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

## Venom Studio (the easy way)
Double-click `sw/VenomStudio.bat` (or run `python sw/tools/venomstudio.py`). One window does everything:
- pick the COM port and a `.c` (or `.bin`) file,
- **Build & Upload (F5)**: compiles with `build.py`, sends the program to the bootloader and runs it,
- the built-in terminal shows what Venom prints and sends what you type (no PuTTY needed).

If a program is already running, Venom Studio asks you to press **S1** (reset) on the board and uploads as soon as the bootloader prompt appears. Needs `pyserial` (it offers to install it) and LLVM for compiling.

## Uploading (Windows)
```
pip install pyserial
python tools/venomload.py COM4 build/echo.bin
```
PuTTY must be closed. The reset button on the board restarts the bootloader.
Pressing `R` in PuTTY runs the last program in memory again.

## Library (lib/venom.h)
`putc`, `getc`, `kbhit`, `puts`, `printf` (%d %u %x %c %s), `memset`, `memcpy`.
Note: RX has a single-byte buffer; bytes that arrive too fast (e.g. pasted text) may be lost.

## License

The software in `sw/` is licensed under the [GNU General Public License v3](LICENSE) (GPL-3.0). The hardware in `src/` is under CERN-OHL-S-2.0 (see the [main README](../README.md#license)).
