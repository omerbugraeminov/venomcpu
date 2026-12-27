<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/dlogo.svg">
    <img src="docs/llogo.svg" alt="Venom32" width="460">
  </picture>
</p>

# Venom32

A 32-bit RISC-V core (**RV32IMAB_Zicsr_Zifencei**) written from scratch in Verilog, with an 8-stage pipeline, branch prediction and a small C SDK. It is a learning project, developed on a Sipeed Tang Nano 20K, but the core is plain Verilog and runs on any FPGA.

| | |
|---|---|
| **ISA** | RV32I + M, A, B (Zba/Zbb/Zbs), Zicsr, Zifencei, machine-mode traps, timer interrupt |
| **Pipeline** | 8 stages: IF → IF2 → ID → EX1 → EX2 → MEM → LA → WB, full forwarding |
| **Branch prediction** | 64-entry BTB with 2-bit counters (branches, JAL, JALR) + 16-entry return-address stack |
| **Execution** | 1-cycle ALU for common ops, 3-cycle B ops, CSR instructions and DSP multiplier, 35-cycle divider (measured in simulation) |
| **Memory** | 64 KB unified dual-port block RAM (code + data), clocked reads |
| **I/O** | Memory-mapped UART (891,892 baud) and 64-bit timer, boot monitor (command line + program upload), x1 on the LEDs |
| **Fmax** | 100.1 MHz (Gowin, GW2AR-18; varies with placement); the board runs at 99 MHz |
| **Size** | ~5,800 logic cells (28%), ~2,150 registers, 33 of 46 BSRAM, 2 DSP |
| **CoreMark** | **1.73 CoreMark/MHz** with `-mtune=sifive-7-series` (~172 at 99 MHz); 1.56 with plain `-O2` (~154) |
| **Tests** | riscv-tests: 89 / 90 in the six user-level suites (only `ma_data` fails: misaligned accesses trap instead of being done in hardware); machine-mode suite rv32mi: 9 / 16 |

> **Branches:** `main` is the original 8-bit single-cycle **Venom**, `extended` the 8-bit 5-stage **Venom Extended**, and `venom32` (this branch) the RISC-V core.

## Extensions

| Extension | | Status |
|---|---|:-:|
| **I** | Base integer | ✅ |
| **M** | Multiply / divide | ✅ |
| **A** (Zalrsc + Zaamo) | LR/SC and atomic memory operations | ✅ |
| **B** (Zba + Zbb + Zbs) | Bit manipulation | ✅ |
| **Zicsr** | CSR instructions, cycle / instret counters | ✅ |
| **Zifencei** | FENCE.I (NOP, single unified memory) | ✅ |
| Machine-mode traps | ECALL, EBREAK, MRET, misaligned load/store/AMO (`mcause` 4 / 6), `mtvec` / `mepc` / `mcause` / `mtval` | ✅ |
| `mtval` | address of a misaligned access (0 for ECALL / EBREAK / interrupts) | ✅ |
| Interrupts | machine timer interrupt (`mcause` 0x80000007): `mstatus` MIE / MPIE, `mie` / `mip` bit 7, memory-mapped timer | ✅ |
| External / software interrupts | for example UART receive | ⬜ |
| Misaligned access | handled by trapping (`mcause` 4 / 6), as RISC-V allows | ✅ |
| **C** | Compressed instructions | ⬜ |
| **F** / **D** | Floating point | ⬜ |

## Roadmap

<p align="center">
  <img src="docs/roadmap.svg" alt="Venom32 → Venom32 Pro → Venom32 Max" width="100%">
</p>

- **Venom32**: this core.
- **Venom32 Pro**: multi-issue, with specialized lanes (ALU, load/store), on `venom32-pro`.
- **Venom32 Max**: planned.

## Getting started

### Get a release

To use Venom32, take a release, not the latest commit. The `venom32` branch is where development happens: a commit between releases can miss timing and compute wrong results on the board. Releases come in two models:

| Model | Board clock |
|---|---|
| **Venom32-95** | 93 MHz |
| **Venom32-100** | 99 MHz |

1. Open the [Releases page](https://github.com/omerbugraeminov/venomcpu/releases) and find the newest release of your model: the one with the highest version among the titles that start with `Venom32-95` or `Venom32-100`. GitHub's "Latest" badge does not look at the model, so go by the title.
2. Download its **Source code (zip)** under **Assets** and unpack it. With git, clone the repository and run `git checkout <tag>`, with the tag shown on the release.
3. Follow the README inside that release. Serial speed, PLL settings and features differ between releases; the numbers below describe the branch you are reading.

### Tang Nano 20K

Requires [Gowin EDA](https://www.gowinsemi.com/en/support/download_eda/) (Education edition is enough).

1. Open `venom.gprj` from the release you downloaded. The device (`GW2AR-LV18QN88C8/I7`) and pins (`src/venom.cst`) are already set.
2. Set **Project → Configuration → Synthesize → Top Module/Entity** to `top` (this setting is not stored in the repository).
3. **Run All**, then load `impl/pnr/venom.fs` with Gowin Programmer or `openFPGALoader -b tangnano20k impl/pnr/venom.fs`.
4. Open the board's USB serial port at 891892 baud (or start Venom Studio, below) and press S1: the monitor prints the Venom32 logo and a `venom>` prompt (type `help`).

The RAM starts with the boot monitor (`src/program0.hex` … `program3.hex`, one file per byte lane; Gowin does not notice when only these change, so touch `src/datamemory.v` or rerun synthesis). The PLL makes 99 MHz from the 27 MHz board clock (`IDIV_SEL` 2, `FBDIV_SEL` 10, `ODIV_SEL` 8); if you change it, update `CLKSPERBIT` in `src/uart.v` (now 111; the counter is 11 bits, so up to 2047) and `BAUD` in `sw/tools/venomload.py` and `sw/tools/venomstudio.py` to clock / `CLKSPERBIT` (99,000,000 / 111 = 891,892), plus `CLK_HZ` in the programs that use it. Gowin reports 100.1 MHz; small changes move the placement a lot (87–100 MHz). An Fmax just above the PLL clock is not proof: one placement reported 100.1 MHz and still computed wrong results on the board at 99 MHz. So test a new bitstream on the board (`hex 100` a few times, `calc 70 * 80`, then `shell`, `life` and `timer`), not only in the report. Place & route options: Place Option 2, Route Option 1 (both timing-driven). Pins: clock 4, reset button 88, LEDs 15–20 (active-low, show x1[5:0]), UART TX 69, RX 70. If the CPU never starts, your reset button may be inverted: use `.reset(~btn)` in `src/top.v`.

### Other boards

Only `src/top.v`, `src/venom.cst` and `src/venom.sdc` are board-specific. Add the other files in `src/` (except the legacy ones listed below) to your project and instantiate the core:

```verilog
datapath cpu(
    .clk(clk), .reset(rst),       // active-high reset
    .start(1'b0),                 // unused
    .r1(r1),                      // low 8 bits of x1
    .ubusy(ubusy), .usend(usend), .udata(udata),          // to uarttx
    .rxdata(rxdata), .rxready(rxready), .rxclear(rxclear) // to uartrx
);
```

Connect `uarttx` / `uartrx` from `src/uart.v` to your serial pins (or tie `ubusy` and `rxready` to 0) and write a constraints file for your board.

## Running C programs

[`sw/`](sw/README.md) has the boot monitor source, a small library (`putc`, `getc`, `printf`, …), a linker script, examples and build/upload tools. Needs clang (LLVM) and Python with pyserial. Use the `sw/` folder of the same [release](#get-a-release) as the bitstream on your board: the serial speed in the tools must match it.

The easiest way is **Venom Studio** (`sw/VenomStudio.bat`, or `python sw/tools/venomstudio.py`): pick the COM port and a `.c` file, press **Build & Upload (F5)**, and talk to the program in its built-in terminal. Try `sw/examples/shell.c`, a small command line with `calc`, `bench` (cycles and IPC of small loops), `mandel`, memory `dump` / `peek` / `poke` and more, or `sw/examples/fractal.c`, a Mandelbrot explorer: Venom computes the picture and Venom Studio shows it in a graphics window (click to zoom). Any program can draw that way with `sw/lib/gfx.h`. `sw/examples/timer.c` shows the timer interrupt.

From the command line:

```
python sw/build.py sw/examples/shell.c               # -> sw/build/shell.bin
python sw/tools/venomload.py COM4 sw/build/shell.bin # upload, then terminal
```

The monitor loads the program at `0x1000`, checks it and jumps to it. When `main` returns, Venom goes back to the monitor. If a program traps (for example a misaligned `lw`), its start-up code prints `*** trap: mcause=... mepc=...` instead of silently restarting.

### The boot monitor

After reset Venom shows a small command line (`sw/boot/monitor.c`, under 4 KB so programs still start at `0x1000`):

| Command | What it does |
|---|---|
| `help` | list the commands |
| `calc A op B` | integer math, op = `+ - * / % & \| ^ << >>`; prints the result in decimal and hex (`calc 7 * 6`, `calc 0xff & 12`) |
| `hex N` | shows N in decimal and hex (`hex 255`, `hex 0x7b`) |
| `echo TEXT` | prints TEXT |
| `peek ADDR` | reads a 32-bit word (`peek 0x1000`) |
| `poke ADDR VALUE` | writes a 32-bit word (careful: you can overwrite the monitor or your program) |
| `dump ADDR [N]` | hex dump of N bytes (default 64) |
| `mem` | memory map |
| `run` | starts the program at `0x1000` again |
| `uptime` | seconds since reset (from `mcycle`, wraps every ~43 s) |
| `info` | about this CPU |
| `clear` | clears the screen |
| `reboot` | restarts the monitor |

Numbers can be decimal or hex (`0x...`). At the start of an empty line, `V` (upload) and `R` (run again) are protocol bytes for Venom Studio and `venomload.py`; commands are lowercase, so they never clash.

| Address | Write | Read |
|---|---|---|
| `0xFFF0` | send a byte | bit 0 = TX busy, bit 1 = RX byte waiting |
| `0xFFF4` | | received byte (clears "waiting") |
| `0xFFE0` / `0xFFE4` | | `mtime`, low / high half (64-bit clock cycle counter) |
| `0xFFE8` / `0xFFEC` | `mtimecmp` low / high half (`mtimegoal` in the RTL): interrupt when `mtime` ≥ it | the same value |

Bare programs that run straight from RAM without the monitor are described in [docs/architecture.md](docs/architecture.md#writing-programs).

## Architecture

![Venom32 architecture](docs/architecture.svg)

| Stage | |
|---|---|
| **IF** | PC, branch prediction (BTB), RAM port B address |
| **IF2** | instruction arrives from the clocked RAM |
| **ID** | decode, register read, return-address stack, use stall (computed one cycle early) |
| **EX1** | one-hot forwarding, ALU operand select |
| **EX2** | ALU, branch/JALR check, CSRs, traps, interrupts |
| **MEM** | load/store address to RAM port A, AMOs (4 cycles), LR/SC, UART, timer |
| **LA** | load alignment and sign extension |
| **WB** | register write |

A misprediction found in EX2 costs 5 cycles (a return caught by the return-address stack in ID costs 2). An ALU result can be used by the second instruction after it (the next one waits a cycle); a load's value by the fourth. Execute was split into EX1 and EX2 to raise the clock (76 → ~87–100 MHz, depending on placement; the board runs at 99 MHz). Most decisions on the critical paths (forwarding, use stall, ALU result select, branch redirect) are computed one cycle early and registered.

Every block is explained in detail in **[docs/architecture.md](docs/architecture.md)**: instruction formats, control unit, ALU, branch prediction, forwarding, multiplier/divider, atomics, memory, CSRs, traps, verification and timing history.

## Verification and performance

- **riscv-tests** (official, `p` environment, simulated with Icarus Verilog on the real sources): rv32ui 42/43, rv32um 8/8, rv32ua 10/10, rv32uzba 3/3, rv32uzbb 18/18, rv32uzbs 8/8. The one failure is `ma_data`: Venom32 traps on misaligned accesses (mcause 4 / 6) instead of doing them in hardware, which RISC-V allows. The machine-mode suite is counted separately: rv32mi 9/16 (98/106 with it). `lh-`, `lw-`, `sh-`, `sw-misaligned`, `ma_addr`, `csr`, `sbreak`, `scall` and `zicntr` pass; `illegal`, `instret_overflow`, `ma_fetch`, `mcsr`, `pmpaddr` and `shamt` need machine-mode features Venom32 does not have, and `breakpoint` does not build here.
- **Timer interrupt:** in simulation the same program was interrupted at 400 different cycles; its result was always the same as without interrupts. `sw/examples/timer.c` repeats a check like this on the board.
- **CoreMark:** 1.73 CoreMark/MHz with `-O2 -mtune=sifive-7-series` (the compiler schedules around the use stalls), 1.56 with plain `-O2` (clang, `-march=rv32im_zba_zbb_zbs_zicsr`, measured with `mcycle` in simulation, CRCs match).

## Source files

| File | |
|---|---|
| `src/top.v` | Tang Nano 20K wrapper: PLL, reset, LEDs, UART |
| `src/datapath.v` | the core: pipeline registers, forwarding, hazards, branch check and flush, LR/SC, AMOs, UART decoding, timer |
| `src/pc.v` | program counter |
| `src/bpu.v` | branch predictor (64-entry BTB, 2-bit counters) |
| `src/ras.v` | return-address stack (16 entries) |
| `src/instructions.v` | instruction fields and immediates |
| `src/controlunit.v` | decoder: control signals and ALU operation |
| `src/registerfile.v` | 32 × 32-bit registers |
| `src/alu.v`, `src/aluopcodes.vh` | ALU (43 operations) and its operation numbers |
| `src/adder32bit.v`, `src/sub32bit.v` | adder and subtractor |
| `src/mul32bit.v`, `src/div32bit.v` | DSP multiplier and multi-cycle divider |
| `src/csr.v` | CSRs, counters, trap registers, interrupt enables |
| `src/lsu.v`, `src/datamemory.v` | load-store unit and the 64 KB RAM (4 byte lanes) |
| `src/mux.v` | write-back mux |
| `src/uart.v` | UART TX/RX |
| `src/venom.cst`, `src/venom.sdc` | pins and timing constraints |
| `src/program0.hex` … `program3.hex` | boot monitor, one file per byte lane |
| `sw/` | C SDK, see [`sw/README.md`](sw/README.md) |

Legacy files from the 8-bit versions, not used by Venom32: `program.hex`, `instructionmemory.v`, `mul8bit.v`, `div8bit.v`, `sub8bit.v`, `adder8bit.v`, `adder4bit.v`, `adder2bit.v`, `fulladder.v`, `halfadder.v`, `tb.v`.

## Simulation

From `src/` (so `$readmemh` and `` `include `` find their files), with Icarus Verilog and your own testbench around `datapath` (here `my_tb.v`; the repository does not ship one for Venom32):

```
cd src
iverilog -g2005 -o sim datapath.v pc.v bpu.v ras.v instructions.v controlunit.v registerfile.v \
    alu.v adder32bit.v sub32bit.v mul32bit.v div32bit.v csr.v lsu.v datamemory.v mux.v my_tb.v
vvp sim
```

## License

- **Hardware** (`src/`, `docs/`): [CERN Open Hardware Licence v2 – Strongly Reciprocal](LICENSE) (CERN-OHL-S-2.0).
- **Software** (`sw/`: boot monitor, library, tools): [GNU General Public License v3](sw/LICENSE) (GPL-3.0).
- `src/gowin_rpll/` is generated by Gowin's IP Core Generator and belongs to Gowin Semiconductor; it is not covered by these licences.
