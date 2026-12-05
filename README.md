<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/dlogo.svg">
    <img src="docs/llogo.svg" alt="Venom32" width="460">
  </picture>
</p>

# Venom32

Venom32 is a 32-bit RISC-V processor written from scratch in Verilog. It implements the RV32I base instruction set with the M (multiply/divide), A (atomics), B (bit manipulation), Zicsr (control and status registers) and Zifencei extensions on a 7-stage pipeline. It is a learning project: the goal is to understand how a CPU works by designing every part of it by hand. It is developed with Gowin EDA on a Sipeed Tang Nano 20K, but the CPU core itself is plain Verilog and can be used on any FPGA.

![Venom32 core](docs/core.svg)

> **Branches:** Venom grew in three steps, and each one has its own branch.
> - `main`: **Venom**, the original 8-bit single-cycle CPU with its own 16-instruction set.
> - `extended`: **Venom Extended**, the same 8-bit CPU with a 5-stage pipeline.
> - `venom32` (this branch): **Venom32**, the pipelined core ported to 32-bit RISC-V.

## Roadmap

<p align="center">
  <img src="docs/roadmap.svg" alt="Venom32 → Venom32 Pro → Venom32 Max" width="100%">
</p>

- **Venom32**: the current core (this branch).
- **Venom32 Pro**: next step, a multi-issue version with specialized lanes (ALU lane, load/store lane), on the `venom32-pro` branch.
- **Venom32 Max**: planned.

## Overview

- **ISA:** RV32IMAB_Zicsr_Zifencei. All RV32I computational, load/store, branch and jump instructions, all eight M-extension instructions (MUL, MULH, MULHSU, MULHU, DIV, DIVU, REM, REMU), all 11 A-extension instructions (LR.W, SC.W and the nine AMOs), all 29 B-extension instructions (Zba, Zbb, Zbs), the six CSR instructions (Zicsr) with cycle and instruction counters, and machine-mode traps (ECALL, EBREAK, MRET). Passes the official [riscv-tests](#verification-riscv-tests) for RV32I, RV32M, RV32A and the three B sub-extensions. See [Extensions](#extensions) for what is done and what is not.
- 32 general-purpose 32-bit registers (x0–x31), x0 is always 0
- 7-stage pipeline (Fetch, Fetch 2, Decode, Execute, Memory, Load Align, Write-back) with forwarding, load-use stall and branch flush
- Branch prediction in Fetch: a 64-entry branch target buffer with 2-bit counters predicts branches, JAL and JALR (JALR goes to the target it took last time), so a correctly predicted jump costs nothing. Branches and JALR targets are checked in Execute, and a misprediction costs 4 cycles
- Split ALU: the common operations (add, sub, logic, shifts, compares) finish in one cycle; the less common B-extension operations take 2 cycles, which keeps the ALU's result mux short
- Multiplier on the FPGA's DSP block (2 cycles) and a multi-cycle divider, both signed and unsigned; the pipeline stalls until they finish
- Atomic instructions: LR/SC with a reservation register, and AMOs that read, compute and write back in four cycles in the Memory stage
- Unified memory (von Neumann): one dual-port RAM of 64 KB holds both code and data. Port B fetches instructions, port A serves loads and stores. Reads are clocked, so the RAM maps onto the FPGA's block RAM
- Byte, halfword and word loads and stores (LB, LH, LW, LBU, LHU, SB, SH, SW) through a load-store unit
- UART (115200 baud) through memory-mapped I/O at `0xFFF0` / `0xFFF4`, a small UART bootloader in RAM at address 0, and a C SDK in [`sw/`](sw/README.md): write a program in C, compile it with clang and send it to the board over USB
- The bootloader is loaded into RAM with `$readmemh` from four hex files, one per byte lane (`src/program0.hex` … `program3.hex`)
- **On the Tang Nano 20K:** runs at **69 MHz** from the on-chip PLL; Gowin timing report Fmax about **74 MHz**, about 5,200 logic cells (25% of the chip), and the RAM uses 32 of the 46 block RAMs (BSRAM)
- **Performance:** **1.99 CoreMark/MHz**, about **148 CoreMark** at 74 MHz (see [CoreMark](#csrs-and-performance-counters))
- The low 8 bits of x1 are exposed as an output, and the board wrapper shows them on the LEDs

## Getting started

### Requirements

- [Gowin EDA](https://www.gowinsemi.com/en/support/download_eda/) (the Education edition is enough) to build for Tang Nano 20K
- Optional: [Icarus Verilog](https://steveicarus.github.io/iverilog/) and [GTKWave](https://gtkwave.sourceforge.net/) for simulation
- Optional: a RISC-V GNU toolchain (`riscv64-unknown-elf-gcc` / `as`) to assemble your own programs

```
git clone <repository-url>
cd venom
git checkout venom32
```

### Running on Tang Nano 20K

1. Open `venom.gprj` in Gowin EDA. The project is already set up for the Tang Nano 20K chip (`GW2AR-LV18QN88C8/I7`), and `src/venom.cst` contains the pin assignments.
2. Set the top module. This setting is stored in Gowin's local files, so it is not included in the repository:
   **Project → Configuration → Synthesize → Top Module/Entity** → `top`
   (the module name, not the file name `top.v`).
3. The repository ships with the UART bootloader in `program0.hex` … `program3.hex`, so you normally don't change these: programs are sent over UART after the board starts (see [Running C programs](#running-c-programs)). To run a bare program straight from RAM instead, see [Writing programs](#writing-programs).
4. Click **Run All** to synthesize and place & route.
5. Load the bitstream (`impl/pnr/venom.fs`) onto the board with Gowin Programmer, or with [openFPGALoader](https://github.com/trabucayre/openFPGALoader):
   ```
   openFPGALoader -b tangnano20k impl/pnr/venom.fs
   ```

**What you will see:** the board's USB port also works as a serial port (on Windows it shows up as a COM port, for example COM4). Open it at 115200 baud and the bootloader prints a banner and waits for a program. The six onboard LEDs show the lower 6 bits of x1 in binary (LED0 is the least significant bit; the LEDs are active-low, so `top.v` inverts the value and a lit LED means `1`).

**Clock:** `top.v` feeds the 27 MHz board clock into a Gowin rPLL (`src/gowin_rpll/`), which makes the 69 MHz CPU clock (27 × 23 / 9). The UART modules count `CLKSPERBIT` = 599 clock cycles per bit (69 MHz / 115200); if you change the clock, recompute it.

**Pins:** clock 4, reset button 88, LEDs 15–20, UART TX 69, UART RX 70 (with pull-up), see `src/venom.cst`.

**Reset:** the button on pin 88 is used as reset. Reset is synchronous and sets the PC to 0, which restarts the bootloader.

> If the CPU never seems to start, the button may work the other way around on your board and keep the CPU in reset. Change `.reset(btn)` to `.reset(~btn)` in `src/top.v`.

> If Gowin cannot find the `program*.hex` files during synthesis, write the full paths in the `$readmemh` lines in `src/datamemory.v`.

### Using a different board

Only two files are specific to the Tang Nano 20K: `src/top.v` and `src/venom.cst` (plus `src/venom.sdc`, the clock constraint). Everything else is board-independent.

1. **Create a new project** in your FPGA vendor's tool for your chip and add every `.v` file in `src/` except `top.v` and the unused legacy files (see [Source files](#source-files)). Keep `program0.hex` … `program3.hex` where your tool can find them.
2. **Write your own top module.** The CPU core is `datapath`:
   ```verilog
   datapath cpu(
       .clk(clk),      // board clock
       .reset(rst),    // active-high: 1 = reset
       .start(1'b0),   // unused, tie to 0
       .r1(r1),        // low 8 bits of x1
       .ubusy(ubusy),  .usend(usend),  .udata(udata),          // to uarttx
       .rxdata(rxdata), .rxready(rxready), .rxclear(rxclear)   // to uartrx
   );
   ```
   and connect `uarttx` / `uartrx` from `src/uart.v` to your board's serial pins like `top.v` does (set `CLKSPERBIT` to your clock / 115200). If you don't need the UART, tie `ubusy` and `rxready` to 0.
   Then connect `r1` to whatever your board has: LEDs, a 7-segment display, and so on. Check the following for your board:
   - **LED polarity:** if the LEDs are active-low (0 = on), invert the value with `~` like `top.v` does. If they are active-high, don't.
   - **Reset polarity:** `datapath` expects an active-high reset. If your button reads 0 when pressed, invert it.
   - **Number of LEDs:** `top.v` uses `r1[5:0]` for 6 LEDs. Adjust the width for your board.
3. **Write a constraints file** for your board that maps your top module's ports (clock, reset button, LEDs) to the physical pins. Your board's documentation or example projects list the pin numbers.

`datapath` runs at whatever clock you give it (the UART baud rate depends on `CLKSPERBIT`).

## Running C programs

`sw/` holds everything needed to run C on Venom32: the bootloader source, a small library (`putc`, `getc`, `puts`, `printf`, …), a linker script, a build script and an upload tool. The short version, on Windows:

```
winget install LLVM.LLVM                     # once: clang for RISC-V
pip install pyserial                         # once: for the upload tool
python sw/build.py sw/examples/echo.c        # -> sw/build/echo.bin
python sw/tools/venomload.py COM4 sw/build/echo.bin
```

The upload tool sends the program, the bootloader writes it to address `0x1000`, checks the sum and jumps to it; the tool then stays open as a terminal. When `main` returns, control goes back to the bootloader. See [`sw/README.md`](sw/README.md) for the memory map and details.

**Memory-mapped UART:**

| Address | Write | Read |
|---------|-------|------|
| `0xFFF0` | send the low byte | bit 0 = TX busy, bit 1 = RX byte waiting |
| `0xFFF4` | | the received byte (reading it clears the "waiting" bit) |

A store to `0xFFF0` goes to the UART transmitter (`uarttx` in `src/uart.v`) instead of the RAM; loads from these two addresses read the UART status and the received byte (`uartrx`). Both decisions are made from registered pipeline signals, so the UART adds nothing to the CPU's longest paths. The receiver holds one byte, so bytes that arrive faster than the program reads them (for example pasted text) can be lost.

## Writing programs

This section is about bare programs that run straight from RAM after reset, without the bootloader (for C programs, use [`sw/`](#running-c-programs)). Programs are standard RV32IMAB_Zicsr machine code (`-march=rv32ima_zba_zbb_zbs_zicsr` for GCC or Clang; plain `-march=rv32im` code runs too). `src/program.hex` holds one 32-bit word per line, in hexadecimal. Line 0 is address `0x000`, line 1 is address `0x004`, and so on. The CPU starts executing at address 0 after reset. The same file also gives the initial contents of the data part of the RAM, since code and data share one memory.

```
00000093    // 0x000: addi x1, x0, 0
00108093    // 0x004: addi x1, x1, 1
...
```

(`$readmemh` does not accept comments after the values like this, the comments here are only for explanation. The file itself must contain only the hex words.)

The RAM is built from four 8-bit byte lanes (see [Memory and the load-store unit](#memory-and-the-load-store-unit)), so the hardware does not read `program.hex` directly. It reads four files, one per lane: `program0.hex` holds byte 0 (bits `[7:0]`) of every word, `program1.hex` byte 1, and so on. `program.hex` stays as the readable source. After every change, regenerate the four files from `src/`:

```
python3 -c "w=[l.strip() for l in open('program.hex') if l.strip()]; [open('program%d.hex'%b,'w').write('\n'.join(x.zfill(8)[6-2*b:8-2*b] for x in w)+'\n') for b in range(4)]"
```

Things to keep in mind:

- **Memory map:** RAM is 64 KB, addresses `0x0000`–`0xFFFF`. Put your code at the bottom and your data above it. Higher addresses wrap around. `0xFFF0` and `0xFFF4` are the UART (see above).
- **Ending a program:** there is no HALT instruction. End with a jump to itself, `jal x0, 0` (`0000006f`).
- **Output:** whatever the program writes to x1 appears on the LEDs, and bytes stored to `0xFFF0` go out over the UART.
- **Alignment:** loads and stores must be naturally aligned (halfwords on even addresses, words on multiples of 4).

### Assembling with the GNU toolchain

```
riscv64-unknown-elf-as -march=rv32ima_zba_zbb_zbs_zicsr -mabi=ilp32 -o prog.o prog.s
riscv64-unknown-elf-objcopy -O binary prog.o prog.bin
python3 -c "import sys,struct; d=open('prog.bin','rb').read(); d+=bytes(-len(d)%4); [print('%08x'%w) for (w,) in struct.iter_unpack('<I',d)]" > src/program.hex
```

Then split it into the four lane files as shown above. `$readmemh` leaves the remaining RAM words uninitialized (on the FPGA they start as 0, in simulation as `x`).

### Example: LED counter

This was the shipped program before the bootloader (its hex files are kept in the project notes). x1 counts up forever. Each value is written to RAM and read back with a byte load, which checks that code and data really share the same memory, then a countdown loop keeps it on the LEDs for about half a second.

```
0x00: addi x1, x0, 0         # x1 = 0
0x04: addi x1, x1, 1         # loop: x1++
0x08: sw   x1, 256(x0)       # store x1 into the data area of RAM
0x0C: lbu  x1, 256(x0)       # read it back (byte load)
0x10: lui  x2, 10            # x2 = 40960
0x14: addi x2, x2, -960      # x2 = 40000
0x18: addi x2, x2, -1        # delay loop
0x1C: bne  x2, x0, -4        #   -> 0x18
0x20: jal  x0, -28           # -> 0x04
```

Because of the byte load, x1 wraps from 255 back to 0.

## Instruction formats

Venom32 uses the six standard RISC-V instruction formats. `rs1`, `rs2` and `rd` are always in the same place, only the immediate moves around:

```
 31        25 24    20 19    15 14  12 11          7 6      0
+------------+--------+--------+------+-------------+--------+
|   funct7   |  rs2   |  rs1   |funct3|     rd      | opcode |  R-type
+------------+--------+--------+------+-------------+--------+
|      imm[11:0]      |  rs1   |funct3|     rd      | opcode |  I-type
+------------+--------+--------+------+-------------+--------+
| imm[11:5]  |  rs2   |  rs1   |funct3|  imm[4:0]   | opcode |  S-type
+------------+--------+--------+------+-------------+--------+
|imm[12|10:5]|  rs2   |  rs1   |funct3| imm[4:1|11] | opcode |  B-type
+------------+--------+--------+------+-------------+--------+
|            imm[31:12]               |     rd      | opcode |  U-type
+-------------------------------------+-------------+--------+
|       imm[20|10:1|11|19:12]         |     rd      | opcode |  J-type
+-------------------------------------+-------------+--------+
```

`src/instructions.v` splits the word into these fields and builds the sign-extended 32-bit immediate for each format.

## Instruction set

| Group | Instructions | Notes |
|-------|--------------|-------|
| Register-register | ADD, SUB, SLL, SLT, SLTU, XOR, SRL, SRA, OR, AND | R-type |
| Register-immediate | ADDI, SLTI, SLTIU, XORI, ORI, ANDI, SLLI, SRLI, SRAI | I-type |
| Multiply/divide (M) | MUL, MULH, MULHSU, MULHU, DIV, DIVU, REM, REMU | MUL 2 cycles (DSP), DIV ~32 cycles; division by 0 follows the RISC-V rules |
| Loads | LB, LH, LW, LBU, LHU | through the load-store unit |
| Atomics (A) | LR.W, SC.W, AMOSWAP.W, AMOADD.W, AMOXOR.W, AMOAND.W, AMOOR.W, AMOMIN.W, AMOMAX.W, AMOMINU.W, AMOMAXU.W | see [Atomics](#atomics-a); `aq`/`rl` bits are ignored (single in-order core) |
| Stores | SB, SH, SW | byte enables, only the selected bytes are written |
| Branches | BEQ, BNE, BLT, BGE, BLTU, BGEU | target = PC + imm |
| Jumps | JAL, JALR | write PC + 4 to `rd`, JALR clears bit 0 of the target |
| Upper immediate | LUI, AUIPC | AUIPC adds the immediate to its own PC |
| Address generation (Zba) | SH1ADD, SH2ADD, SH3ADD | `rd = (rs1 << n) + rs2`, array indexing in one instruction; 2 cycles (slow path) |
| Basic bit manipulation (Zbb) | ANDN, ORN, XNOR, MIN, MINU, MAX, MAXU, ROL, ROR, RORI, REV8, ORC.B, SEXT.B, SEXT.H, ZEXT.H, CLZ, CTZ, CPOP | 2 cycles, in the ALU's slow path (see [ALU](#alu)); CLZ/CTZ/CPOP are combinational `for` loops |
| Single-bit (Zbs) | BSET, BCLR, BINV, BEXT and the immediate forms BSETI, BCLRI, BINVI, BEXTI | bit number = low 5 bits of `rs2` or the immediate; 2 cycles (slow path) |
| CSR (Zicsr) | CSRRW, CSRRS, CSRRC, CSRRWI, CSRRSI, CSRRCI | done in Execute, see [CSRs](#csrs-and-performance-counters) |
| System | ECALL, EBREAK, MRET | machine-mode traps, see [Traps](#traps) |
| Fences | FENCE, FENCE.I | executed as NOP (in-order core, one unified memory) |

## Extensions

RISC-V is modular: a small base instruction set plus optional extensions, each with its own letter or name. A CPU's full name lists everything it supports, so Venom32 is **RV32IMAB_Zicsr_Zifencei**.

| Extension | What it adds | Status |
|-----------|--------------|:------:|
| **I** | Base integer instructions (32-bit) | ✅ |
| **M** | Multiply and divide | ✅ |
| **A** = **Zalrsc** + **Zaamo** | Atomic instructions: load-reserved / store-conditional and atomic memory operations | ✅ |
| **B** = **Zba** + **Zbb** + **Zbs** | Bit manipulation: address generation, basic bit operations, single-bit operations | ✅ |
| **Zicsr** | Control and status registers (CSR instructions) | ✅ |
| Machine-mode traps | ECALL, EBREAK, MRET, `mtvec` / `mepc` / `mcause` | ✅ |
| Interrupts | `mstatus`, `mie` / `mip`, timer interrupt | ⬜ planned |
| **Zifencei** | FENCE.I (instruction-fetch fence) | ✅ (NOP, the `fence_i` test passes) |
| Misaligned access | Loads/stores to addresses that are not a multiple of their size | ⬜ (the only riscv-tests failure, `ma_data`) |
| **C** | 16-bit compressed instructions | ⬜ |
| **F** / **D** | Single / double precision floating point | ⬜ |

## Architecture

![Venom32 architecture](docs/architecture.svg)

### Pipeline

Each instruction goes through seven stages, and seven instructions are in flight at the same time:

```
[Fetch] ─if2 regs─▶ [Fetch 2] ─id regs─▶ [Decode] ─ex regs─▶ [Execute] ─mem regs─▶ [Memory] ─la regs─▶ [Load Align] ─wb regs─▶ [Write-back]
 PC, BTB,           RAM output          split fields,      forwarding,          address to RAM     pick byte/half/word,   write the
 address to         arrives,            immediate,         ALU, MUL/DIV,        port A, stores,    sign extension,        register file,
 RAM port B         stored in idinst    control unit,      branch comparator,   result mux         lafinal mux            forward
                                        read registers     jump target
```

- **Fetch → Fetch 2:** the PC is the RAM's read address; the RAM's output register catches the instruction at the clock edge (the read is clocked). The `if2` registers carry what belongs to it: its address (`if2pc`), the prediction (`if2pred`, `if2ctr`, `if2target`) and `killif2`.
- **Fetch 2 → Decode:** `idinst` stores the instruction that came out of the RAM, and the `if2` values move into `idpc`, `idpred`, `idctr`, `idtarget` and `killid`. Decode starts from a register instead of the slow RAM output; this stage was added (Fetch used to feed Decode directly) because the RAM output → control unit path had become one of the longest in the CPU. `killid` turns the instruction into a NOP after reset or a flush.
- **Decode → Execute:** the `ex` registers hold everything Execute needs: the two operand values (`exA`, `exB`), the ALU operation (`exop`), the immediate (`exdata`), the destination register (`exout`), the source register numbers (`exopregA`, `exopregB`, used for forwarding), `funct3` (`exf3`, for the branch comparator and the LSU), the instruction's address (`expc`) and the decoded control signals (`exwen`, `exload`, `exstore`, `exalusrc`, `exbranch`, `exjal`, `exjalr`, `exauipc`, `exwbsel`).
- **Execute → Memory:** the `mem` registers: the ALU result (`memalu`, also the load/store address), the immediate (`memdata`, the LUI value), the value a store writes (`memA`), the return address (`mempc4` = PC + 4), `memf3`, the destination register (`memout`) and the control signals `memwen`, `memstore`, `memwbsel`.
- **Memory → Load Align:** the `la` registers: the non-load result (`ladata`, from the result mux), the destination register (`lareg`), `laenable`, and what the LSU needs to format a load: the byte offset (`laoff` = address[1:0]), the load type (`laf3`) and `laload`. The RAM's port A output register holds the loaded word.
- **Load Align → Write-back:** `wbdata` (the final value, `lafinal`), `wbreg` (destination register) and `wbenable` (write or not). The register file is written from these.

### Control unit

`controlunit.v` decodes the 7-bit opcode into the control signals (`regwrite`, `alusrc`, `memread`, `memwrite`, `branch`, `jal`, `jalr`, `auipc`, `wbsel`) and, from `opcode`, `funct3` and `funct7`, the 6-bit ALU operation `aluop` (43 operations). The operation numbers are defined once in `src/aluopcodes.vh` and pulled into `controlunit.v`, `alu.v`, `mul32bit.v` and `div32bit.v` with `` `include ``, so the decoder and the ALU can never disagree.

For register instructions the decoder looks at `funct7` first (it names the group: base, M, Zba, the Zbs groups, MIN/MAX, rotates, ZEXT.H) and then at `funct3`. For immediate instructions it looks at `funct3` first and checks `funct7` only for `001` and `101` (shifts, Zbs immediates, RORI, REV8, ORC.B), because in all other I-type instructions those bits belong to the immediate. The one-operand Zbb instructions (CLZ, CTZ, CPOP, SEXT.B, SEXT.H) share one `funct7` and are told apart by the whole upper 12 bits (`funct12`).

The ALU's second operand is either `rs2` or the immediate (`alusrc`). Its first operand is `rs1`, or the instruction's own PC for AUIPC.

The result is chosen by a 4-input mux (`wbsel`). For loads the value comes from Load Align instead (`lafinal = laload ? loaddata : ladata`):

- `00`: ALU result (arithmetic/logic instructions, AUIPC)
- `01`: data from the load-store unit (loads)
- `10`: the immediate (LUI)
- `11`: PC + 4 (JAL, JALR)

### ALU

The ALU is split in two so that its final result mux stays short:

- **Fast path (1 cycle):** ADD, SUB, XOR, AND, OR, SLL, SRL, SRA, SLT, SLTU. These are about 90% of the ALU operations in real programs (measured on Embench).
- **Slow path (2 cycles):** the other 25 B-extension operations (SH1ADD … CPOP). In the first cycle their operands are copied into `sa` and `sb`; in the second cycle `slowres` is computed from them.

The result is chosen one-hot, the same way as the forwarding inputs. Which fast result to take is decided one cycle early, in Decode: `exfastsel <= (!csr && aluop < 10) ? (10'd1 << aluop) : 10'd0`, so exactly one of its 10 bits is set for a fast operation. The multi-cycle results (multiplier, divider, slow path: `polyres`) are picked by the registered `exispoly`, and a CSR read by `excsr`. Exactly one select is 1, so the whole choice is a single AND-OR instead of a chain of muxes:

```verilog
fastres = ({32{fastsel[ALUADD]}} & addresult) | ({32{fastsel[ALUSUB]}} & diff) | ... ;
result  = fastres | ({32{poly}} & polyres);                    // alu.v
memalu <= ({32{excsr}} & csrdata) | aluresult;                 // datapath.v
```

A slow operation reuses the multi-cycle mechanism of MUL/DIV (`ispoly`, `runi`, see [Multiplier and divider](#multiplier-and-divider)): in the first cycle the pipeline stalls and the two operands are copied into `sa` and `sb`; in the second cycle `slowres` is computed from `sa`/`sb`, `runi` is set and `done` is 1, so the instruction moves on. Copying the operands first keeps the forwarding mux and the heavy slow operations (CPOP, CLZ, rotates) out of the same cycle. No extra ready flag is needed, because `runi` already waits exactly one cycle. On CoreMark this costs 1.8% more cycles; the shorter mux, together with the precomputed forwarding below, raised Fmax from 59 to 71.5 MHz.

### Branches and jumps

Branches are resolved in Execute. A small comparator, separate from the ALU, checks the condition given by `funct3` on the forwarded operands:

| funct3 | Branch | Taken if |
|--------|--------|----------|
| `000` | BEQ | rs1 == rs2 |
| `001` | BNE | rs1 != rs2 |
| `100` | BLT | rs1 < rs2 (signed) |
| `101` | BGE | rs1 >= rs2 (signed) |
| `110` | BLTU | rs1 < rs2 (unsigned) |
| `111` | BGEU | rs1 >= rs2 (unsigned) |

```verilog
assign jalrtarget  = (exdata + exfwdA) & ~32'd1;
assign actualtaken = (exbranch && istkn) || exjal || exjalr;            // what really happened
assign mispred     = (actualtaken != expred) ||                         // wrong direction, or
                     (exjalr && jalrtarget != {16'd0, extarget});       // JALR went somewhere else
wire   flushnow    = (mispred || extrap || exmret) && !amostall && !redir;
assign target = extrap ? mtvecout : exmret ? mepcout :
                exjalr ? jalrtarget :
                actualtaken ? expc + exdata : expc + 4;
```

When a misprediction is found in Execute, `flushnow` is registered first (`redir`, `redirpc`) and acts one cycle later: the PC jumps to `redirpc`, `killif2` and `killid` turn the instructions in Fetch 2 and Decode into NOPs (`addi x0, x0, 0`) and the `ex` control signals are cleared, so the wrong instructions behind the branch are thrown away. Delaying the redirect by one cycle takes the branch comparator off the PC's path; meanwhile the wrong-path instruction in Execute is blocked from writing anything (registers, memory, CSRs, the predictor). A misprediction costs four cycles; a correct prediction costs nothing. A JALR's target comes from a register, so besides the direction its predicted target (`extarget`, carried down from Fetch) is compared with the real one. The JALR target has its own adder and wire (`jalrtarget`), so this check runs side by side with the branch comparator instead of after it: when it went through the `target` mux, which depends on the branch outcome, the two long paths were in series and Fmax fell from 68 to 65 MHz; with its own wire it rose to 73.5 MHz. JAL and JALR write their return address (`mempc4`) through the write-back mux.

### Branch prediction

`bpu.v` predicts, in Fetch and from the PC alone, whether the instruction being fetched is a taken branch or jump, and where it goes. It is a 64-entry table (branch target buffer):

| Field | Bits | Meaning |
|-------|------|---------|
| `valid` | 1 | the entry holds a branch |
| `tag` | 8 (`pc[15:8]`) | which branch owns the entry (many addresses share one entry) |
| `target` | 14 (`target[15:2]`) | where the branch jumps |
| `ctr` | 2 | saturating counter: `00` strongly not taken … `11` strongly taken |

The entry is chosen by `pc[7:2]` (instructions are 4-byte aligned, so `pc[1:0]` is always `00`). A prediction is made when the entry is valid, its tag matches and the counter's top bit is 1; the PC then goes to the stored target instead of PC + 4.

```verilog
wire hit       = valid[idx] && (tagmem[idx] == pc[15:8]);
assign predtaken = hit && ctrmem[idx][1];
```

The prediction travels down the pipeline with its instruction (`idpred` → `expred`, together with the counter value and the predicted target `idtarget` → `extarget`). In Execute the real outcome is compared with it, and the table entry is written: valid, tag, target and the counter moved one step toward taken or not taken (it saturates at `11` and `00`, so one odd outcome in a loop does not flip the prediction). Carrying the counter down the pipeline means the table needs only one read port. The table write happens one cycle after Execute (the update signals are registered first), which takes the predictor off the longest path at no cost in cycles. Branches, JAL and JALR are predicted. For JALR the table stores the target it jumped to last time (`.updtarget(exjalr ? target : expc + exdata)`), which is right most of the time for switch tables and function pointers that keep going to the same place.

On CoreMark, conditional branches are predicted in the right direction 92.5% of the time. Until JALR was predicted, every one of CoreMark's 7,962 JALRs flushed the pipeline; now 4,168 of them are predicted correctly, which cut the run from 504,779 to 492,458 cycles (−2.4%). A trace of all 75,545 CoreMark branches and jumps, replayed through models of other predictors, showed that a gshare predictor (global history) would add only half a percentage point here, and a return-address stack nothing, so the simple table stays. Simulated table sizes (before JALR prediction): 16 entries 489,716 cycles, 64 entries 482,734, 256 entries 482,268, 1024 entries 481,874, so 64 is where it stops paying off.

### Forwarding (data hazards)

An instruction may need a register that an earlier instruction has not written yet. The value is forwarded from the stage that holds it. The decision *where* the value comes from is made one cycle early, while the instruction is still in Decode, and stored in 1-bit registers, so Execute only has a mux and no comparisons at the start of its cycle:

```verilog
// Decode: an older instruction is being written back right now
assign fwdA   = (wbenable && (wbreg == opregA) && (wbreg != 0)) ? wbdata : reddataA;
// next cycle: who will be in Execute, Memory and Load Align
assign pipemove   = !stall;
assign nextexregA = pipemove ? opregA: exopregA;        // instruction stalled in Execute stays
assign nextmemwen = pipemove ? exwen: (amostall && memwen);
assign nextmemreg = pipemove ? exout: memout;
assign nextlawen  = memwen && !amostall && (memwbsel != 2'b01);
assign nextmemwbsel = pipemove ? exwbsel: memwbsel;
assign memhitA = nextmemwen && (nextmemreg == nextexregA) && (nextexregA != 0);
assign lahitA  = nextlawen  && (memout     == nextexregA) && (nextexregA != 0);
assign wbhitA  = laenable   && (lareg      == nextexregA) && (nextexregA != 0);
// registered decisions: exactly one of the six is 1 (one-hot)
fwdmemaluA  <= memhitA && !nextmemwbsel[1];          // ALU result (or address) in Memory
fwdmemdataA <= memhitA && (nextmemwbsel == 2'b10);   // LUI immediate in Memory
fwdmempc4A  <= memhitA && (nextmemwbsel == 2'b11);   // JAL/JALR return address in Memory
fwdlaA      <= lahitA && !memhitA;
fwdwbA      <= wbhitA && !memhitA && !lahitA;
fwdnoneA    <= !memhitA && !lahitA && !wbhitA;       // register file value
// Execute: a flat AND-OR mux, no priority chain
assign exfwdA = ({32{fwdmemaluA}}  & memalu)  |
                ({32{fwdmemdataA}} & memdata) |
                ({32{fwdmempc4A}}  & mempc4)  |
                ({32{fwdlaA}}      & ladata)  |
                ({32{fwdwbA}}      & wbdata)  |
                ({32{fwdnoneA}}    & exA);
```

(and the same for B). The newest value wins: Memory first, then Load Align, then Write-back. Each comparison looks one stage back, because one cycle later every instruction will have moved one stage on. When Execute is stalled (MUL, DIV, a slow ALU operation, an AMO), the instruction in Execute stays, Memory gets a bubble (or keeps the AMO), and the decisions are recomputed for that situation. This took 3 ns off the start of the three longest paths (ALU result, slow path, branch redirect). A load is never forwarded from Load Align: its value comes out of the RAM and the LSU in that stage, and sending it on to the ALU in the same cycle made the longest path of the whole CPU. It is forwarded one cycle later from Write-back, out of a register. An SC result is not forwarded from Memory either (the reservation check is a 32-bit compare); it is forwarded from Load Align, and the load-use stall treats SC like a load. Which value of the Memory stage to take (ALU result, LUI immediate or JAL/JALR return address) is also decided one cycle early, so `memwbsel` is no longer on the path into the ALU; and because the decisions are one-hot (the priority is already in them), `exfwdA` is a flat AND-OR of six values instead of a chain of muxes. `{32{x}}` repeats the bit `x` 32 times, so each term is either the value or zero. x0 is never forwarded, so writes to x0 are ignored as RISC-V requires. `exfwdA` and `exfwdB` feed the ALU and the branch comparator, `exfwdB` is also the value a store carries into Memory, and `exfwdA` is the base of the JALR target.

### Load-use stall

A load's value is ready to forward only in Write-back. An instruction that needs it must wait in Decode while the load is in Execute or Memory. The condition is: the load in Execute (or Memory) writes a register that the instruction in Decode reads.

Checking this in Decode itself put a long chain in one cycle (Decode's instruction → its source registers → compare → `stall` → PC → predictor). So the decision is made one cycle early and kept in a flip-flop, `preloadstall`, and `loadstall` simply reads it:

- **Normal cycle:** everyone moves one step, so next cycle's Decode instruction is the one now coming out of the RAM in Fetch 2 (its `rs1`/`rs2` are always at bits [19:15]/[24:20], no decoding needed), next cycle's Execute is today's Decode, and next cycle's Memory is today's Execute. If the Fetch 2 instruction will be killed (`killif2`), there is no reason to wait.
- **`stall` cycle** (MUL/DIV/AMO): Decode and Execute hold, Memory becomes a bubble unless an AMO is waiting there.
- **`loadstall` cycle:** Decode holds, a bubble goes into Execute and today's Execute moves to Memory.

```verilog
assign loadstall = preloadstall;
// normal cycle:
preloadstall <= !killif2 && (nextexhit || nextmemhit);   // compares against outinsmem[19:15] / [24:20]
```

When `loadstall` is 1, the PC and Decode hold, and a bubble goes into Execute. The instruction right after a load waits 2 cycles, one with an instruction in between waits 1, and with two in between there is no wait. In simulation `preloadstall` was checked against the old, directly computed `loadstall` on every cycle of the riscv-tests and CoreMark before switching over.

### Multiplier and divider

**Multiplier (`mul32bit.v`).** `a * b` maps onto one of the FPGA's DSP blocks (one MULT36X36). Both operands are extended to 33 bits and multiplied as signed numbers: a signed operand gets its own sign bit on top, an unsigned one gets a 0, so a single signed multiplier serves MUL, MULH, MULHSU and MULHU.

```verilog
assign aext = {signa & a[31], a};
assign bext = {signb & b[31], b};
// cycle 1: ra <= aext; rb <= bext;   cycle 2: prod <= ra * rb; done <= 1;
```

The operands are registered first and multiplied in the next cycle, so the multiplier does not become the longest path. A multiply takes 2 cycles. MULH/MULHSU/MULHU return the upper 32 bits of the 64-bit product.

**Divider (`div32bit.v`).** Restoring long division, one quotient bit per cycle, about 32 cycles. The sign logic lives inside the module: it works on absolute values and negates the result when needed. Division by zero returns all ones for the quotient and the dividend for the remainder, and the signed overflow case (−2³¹ / −1) follows the RISC-V rules.

When a MUL, DIV or slow ALU instruction reaches Execute (the same mechanism for all of them):

1. A one-cycle `start` pulse is sent to the ALU and the `runi` flag is set. Whether an instruction is multi-cycle is decided when it enters Execute and kept in a register (`exispoly <= aluop >= ALUMUL`), so `stall` does not have to decode `exop` at the start of the cycle; this took about 2 ns off the CSR and forwarding paths.
2. The `stall` signal holds the PC, Decode and the `ex` registers, and sends bubbles into Memory.
3. When the ALU raises `done`, the result moves on, `runi` is cleared, and the PC advances.

### Atomics (A)

All atomic instructions use the opcode `0101111`. The operation is chosen by `funct5`, the upper five bits of `funct7`; the remaining two bits (`aq`, `rl`) order memory accesses between cores and are ignored on this single in-order core. The address is just `rs1` (the immediate is 0).

**LR/SC (Zalrsc).** `LR.W` is a load that also records a reservation: `resvalid <= 1` and `resaddr <= address`. `SC.W` is a store that only writes if the reservation is still valid for the same address, and writes 0 (success) or 1 (failure) to `rd`. Every SC clears the reservation.

```verilog
wire scok = memsc && resvalid && (resaddr == memalu);
// RAM write enable: normal stores, successful SCs, and the write cycle of an AMO
.wrtenable((memstore && (!memsc || scok)) || (memamo && amoctn == 2'd3)),
```

**AMOs (Zaamo).** An AMO reads a word, combines it with `rs2` and writes the result back, all to one address, and returns the old value in `rd`. Because RAM reads are clocked, the AMO stays in the Memory stage for four cycles, counted by `amoctn`:

1. **Read cycle** (`amoctn = 0`): the RAM reads the word. `amostall` holds the PC, Decode and Execute, keeps the AMO in Memory and sends a bubble into Load Align.
2. **Hold cycle** (`amoctn = 1`): the old word is on the RAM output (`loaddata`) and is copied into the register `amoold`.
3. **Compute cycle** (`amoctn = 2`): `amoresult` is computed from `amoold` and `rs2` (add, swap, xor, and, or, min, max, minu, maxu) and stored in a register (`amoresult` is written in an `always @(posedge clk)` block).
4. **Write cycle** (`amoctn = 3`): the registered `amoresult` is written back to the RAM.

Computing from a register instead of straight from the RAM output keeps the RAM read → compute → RAM write path out of a single cycle, and registering the result keeps the 32-bit compare of AMOMIN/AMOMAX away from the RAM's write port.

```verilog
wire amostall = memamo && (amoctn != 2'd3);
wire stall    = (runi ? !aludone : ispoly) || amostall;
```

The control unit marks an AMO like a load (`memread = 1`, write-back from RAM). A RAM lane does not update its read output in a cycle where it writes, so in Load Align the RAM output still holds the old value, and it reaches `rd` through the normal load path. The load-use stall also covers AMOs without any change. While Execute is frozen by a stall, its operands are refreshed from the forwarding network every cycle (`exA <= exfwdA`), so a value that leaves the forwarding window during the stall is not lost.

### Memory and the load-store unit

Code and data share one RAM (`datamemory.v`, 16384 × 32 bit = 64 KB) with two ports. Both reads are clocked: the address goes in on one clock edge and the data comes out on the next.

- **Port B** (read only) is used by Fetch: `addressB` is the PC.
- **Port A** (read and write) is used by the Memory stage through the **load-store unit** (`lsu.v`). The loaded word comes out in Load Align.

RISC-V addresses are byte addresses, while the RAM stores 32-bit words. The LSU splits the address: `address[15:2]` selects the word (RAM line) and `address[1:0]` the byte inside it (little-endian, byte 0 is bits `[7:0]`).

- **Loads:** the RAM returns the whole word in Load Align, where the LSU picks the byte or halfword (using `laoff` and `laf3`) and extends it to 32 bits: with the sign bit for LB/LH, with zeros for LBU/LHU.
- **Stores:** the RAM has a 4-bit byte enable (`byen`), one bit per byte. The LSU sets it from `funct3` and the address (SW `1111`, SH `0011`/`1100`, SB one bit), and copies the byte or halfword into every lane of the write data, so the enabled lane always holds the right value.

Inside, the RAM is four separate 8-bit memories, one per byte lane, made with a `generate` loop. Each lane writes its byte only when its `byen` bit is set, and reads otherwise. Each lane is a plain memory with one write enable, which every FPGA tool maps cleanly onto block RAM. Each lane is initialized from its own file (`program0.hex` … `program3.hex`) with `$readmemh`. Gowin places the whole RAM in 32 of the 46 block RAMs of the GW2AR-18. The rest is free for future hardware.

### CSRs and performance counters

All CSR work happens in `csr.v`, a separate module next to Execute. A CSR instruction reads the old value of the CSR and writes a new one in the same instruction:

| funct3 | Instruction | rd ← | CSR ← |
|--------|-------------|------|-------|
| `001` / `101` | CSRRW / CSRRWI | old CSR | rs1 / uimm |
| `010` / `110` | CSRRS / CSRRSI | old CSR | old CSR \| rs1 / uimm (set bits) |
| `011` / `111` | CSRRC / CSRRCI | old CSR | old CSR & ~rs1 / uimm (clear bits) |

CSRRS/CSRRC do not write when the rs1 field is 0, so `csrr rd, csr` (= `csrrs rd, csr, x0`) only reads. The CSR address is the low 12 bits of the I-type immediate (`exdata[11:0]`), rs1 comes through forwarding (`exfwdA`), and the 5-bit `uimm` is the rs1 field itself (`exopregA`). The old value replaces the ALU result on its way into `memalu`, so it travels down the pipeline and is forwarded like any other result.

| CSR | Address | |
|-----|---------|-|
| `mcycle` / `mcycleh` | `0xB00` / `0xB80` | 64-bit clock cycle counter |
| `minstret` / `minstreth` | `0xB02` / `0xB82` | 64-bit retired instruction counter |
| `cycle`, `cycleh`, `instret`, `instreth` | `0xC00`, `0xC80`, `0xC02`, `0xC82` | read-only copies of the counters |
| `mscratch` | `0x340` | free 32-bit register |
| `mtvec` | `0x305` | trap handler address (direct mode, low 2 bits always 0) |
| `mepc` | `0x341` | address of the instruction that trapped (low 2 bits always 0) |
| `mcause` | `0x342` | why the trap happened (11 = ECALL, 3 = EBREAK) |

An instruction counts as retired when it leaves Execute (`exvalid && !stall`). `exvalid` marks real instructions, so bubbles and flushed instructions are not counted. For now writes to the counters are ignored. `mscratch`, `mtvec`, `mepc` and `mcause` are writable. Other addresses read as 0.

**CoreMark:** **1.99 CoreMark/MHz**, about **148 CoreMark at 74 MHz** (clang `-O2`, `-march=rv32im_zba_zbb_zbs_zicsr`, simulated on the real source files, time measured with `mcycle`; CRCs match the reference). Moving the multiplier onto the DSP block took it from 1.19 to 1.85, and branch prediction to 2.04. The delayed branch redirect and the 2-cycle slow ALU path then gave back a few percent per MHz in exchange for a much faster clock (1.98 at 71.5 MHz), JALR prediction brought it back to 2.03, and the Fetch 2 stage (one more instruction thrown away on a misprediction) took it to 1.99 (the later speed-ups, precomputed load-use stall, registered AMO result, `sa`/`sb` and the one-hot result select, did not change it). The biggest remaining loss is load-use stalls (about 16% of the cycles): a load's value can only be used two cycles after it, because of the Load Align stage.

**Earlier measurement:** a C program (clang `-O2`: insertion sort of 200 numbers, CRC32, 8×8 matrix multiply) runs 89,338 instructions in 155,256 cycles: **IPC ≈ 0.58**, about **36 MIPS at 63 MHz** (the Fmax at that time). The main losses then were the 32-cycle multiplier, the 2-cycle taken-branch penalty and load-use stalls; the first two have since been fixed.

### Traps

ECALL, EBREAK and MRET are decoded in `controlunit.v` (opcode SYSTEM, funct3 = 0, told apart by bits [31:20]: `0x000`, `0x001`, `0x302`) and travel to Execute like other control signals (`execall`, `exebreak`, `exmret`). In Execute they work like a jump:

- **ECALL / EBREAK** (`extrap`): `csr.v` saves the instruction's own PC in `mepc` and the cause in `mcause` (11 or 3), and the PC jumps to `mtvec`.
- **MRET**: the PC jumps to `mepc`.

Both reuse the branch machinery: they are added to `flush` (the two younger instructions are killed) and to the `target` mux. `mepc` points at the ECALL itself, so a handler that wants to continue after it adds 4 to `mepc` before MRET:

```
handler:
    csrr t0, mepc
    addi t0, t0, 4
    csrw mepc, t0
    mret
```

There is only machine mode and no interrupts yet, so MRET simply jumps back. `mstatus` and the other privilege CSRs read as 0 and ignore writes.

### Verification (riscv-tests)

Venom32 runs the official [riscv-tests](https://github.com/riscv-software-src/riscv-tests), with the standard `p` environment of [riscv-test-env](https://github.com/riscv/riscv-test-env): each test sets up `mtvec`, starts with MRET, and reports its result with ECALL to a trap handler that writes it to `tohost`. They are linked at address 0, loaded through `program0.hex` … `program3.hex` and simulated with Icarus Verilog on the real source files.

| Suite | Result |
|-------|--------|
| rv32ui (base integer, incl. `fence_i`) | 41 / 42 ✅ |
| rv32um (multiply/divide) | 8 / 8 ✅ |
| rv32ua (atomics: `lrsc` and the nine AMOs) | 10 / 10 ✅ |
| rv32uzba (address generation) | 3 / 3 ✅ |
| rv32uzbb (basic bit manipulation) | 18 / 18 ✅ |
| rv32uzbs (single-bit) | 8 / 8 ✅ |

The only failure is `ma_data`, which tests misaligned loads and stores (for example `lw` from address `0x1001`). RISC-V allows a core to leave these out, and Venom32 does not support them yet.

The rv32 `zext_h`, `sext_b` and `sext_h` tests reuse 64-bit test values. GNU as silently cuts them to 32 bits, Clang refuses them; a three-line change to `test_macros.h` (masking the inputs with `MASK_XLEN`, as the other macros already do) makes them build with Clang too.

### Timing and size

The Gowin timing report gives an Fmax of about 74 MHz on the Tang Nano 20K (the 8-bit Venom Extended reached 95 MHz). Moving the RAM into clocked block RAM first dropped it to 53 MHz, because a load's data went from the RAM through the LSU and forwarding into the ALU in one cycle. The Load Align stage split that path and brought it back to 63 MHz. Adding traps, the B and A extensions and branch prediction slowly pulled it down to 56 MHz; shortening the critical paths (SC result no longer forwarded from Memory, delayed predictor update, 3-cycle AMO, split ALU and forwarding decisions made one cycle early) brought it to 71.5 MHz. Working toward 100 MHz, `src/venom.sdc` now asks Gowin for a 10 ns clock and a long list of failing paths, which are grouped by where they start and end; the forwarding decisions were made fully one-hot, the multi-cycle flag precomputed and the JALR check moved off the branch comparator, which brought the report to about 73.5 MHz. The longest paths are now about 13.6 ns: forwarding → ALU → `memalu` and the slow ALU path, the ALU's `done` signal into `stall`, the JALR check into the redirect, and CSR writes. Precomputing the ALU's `done` signal and adding the Fetch 2 stage then removed the stall path and all paths that started at the RAM output. Precomputing the load-use stall (`preloadstall`, a flip-flop computed one cycle early), registering the AMO result (AMOs take 4 cycles), copying the slow ALU path's operands into `sa`/`sb` first, and selecting the ALU result one-hot (`exfastsel`, decided in Decode, with the multi-cycle and CSR results in the same AND-OR) brought it to about **74 MHz** (the board runs at 69 MHz). The remaining walls toward 100 MHz are the slow ALU operations themselves (CPOP/CLZ/CTZ), the Execute stage (forwarding → ALU → result), the branch decision into the redirect, and the divider's inputs. The 32-bit adder uses the FPGA's fast carry chain (`a + b + cin`). The design uses about 5,200 logic cells (25%), about 1,590 registers, 32 of 46 block RAMs, one DSP block and one PLL of the GW2AR-18.

## Source files

| File | Module | Description |
|------|--------|-------------|
| `src/top.v` | `top` | Tang Nano 20K wrapper: PLL (69 MHz), reset button, LEDs, UART TX/RX |
| `src/gowin_rpll/` | `Gowin_rPLL` | PLL generated by Gowin's IP Core Generator (27 MHz → 69 MHz) |
| `src/uart.v` | `uarttx`, `uartrx` | UART transmitter and receiver (115200 baud, `CLKSPERBIT` parameter) |
| `src/venom.cst` | | Tang Nano 20K pin assignments |
| `src/venom.sdc` | | Clock constraints (27 MHz board clock, CPU clock target) and a timing report request |
| `src/datapath.v` | `datapath` | CPU core: connects all components, pipeline registers, forwarding, hazard detection, branch comparator and flush, LR/SC reservation, the AMO unit and the UART address decoding |
| `src/pc.v` | `pcounter` | Program counter (reset, stall, jump, PC + 4) |
| `src/bpu.v` | `bpu` | Branch predictor: 64-entry branch target buffer with 2-bit counters (branches, JAL, JALR) |
| `src/instructions.v` | `instructions` | Splits the instruction into fields and builds the immediate |
| `src/controlunit.v` | `controlunit` | Decodes opcode/funct3/funct7 into control signals and the ALU operation, detects ECALL/EBREAK/MRET, LR/SC and AMOs |
| `src/registerfile.v` | `regfile` | 32 × 32-bit register file, x0 reads as 0 |
| `src/alu.v` | `alu` | 43 operations (RV32I, M, B), `done` and `ispoly` (multi-cycle) flags |
| `src/aluopcodes.vh` | | ALU operation numbers (6-bit), included by the control unit, ALU, multiplier and divider |
| `src/adder32bit.v` | `adder32bit` | 32-bit adder (`a + b + cin`, maps to the carry chain) |
| `src/sub32bit.v` | `sub32bit` | Subtractor (two's complement) |
| `src/mul32bit.v` | `mul32bit` | 2-cycle signed/unsigned multiplier on a DSP block |
| `src/div32bit.v` | `div32bit` | Multi-cycle signed/unsigned divider |
| `src/csr.v` | `csr` | CSR file: counters, `mscratch`, `mtvec`, `mepc`, `mcause`, CSR read/modify/write, trap writes |
| `src/lsu.v` | `lsu` | Load-store unit: byte/halfword selection, sign extension, byte enables |
| `src/datamemory.v` | `datamemory` | 64 KB dual-port RAM for code and data, 4 byte lanes, clocked reads |
| `src/mux.v` | `mux` | 4-input write-back mux |
| `src/program0.hex` … `program3.hex` | | The UART bootloader split into byte lanes, loaded into RAM at startup (built from `sw/boot/boot.S`) |
| `sw/` | | C SDK: bootloader, library, linker script, build and upload tools, examples (see [`sw/README.md`](sw/README.md)) |

Left over from the 8-bit versions and not used by Venom32: `program.hex` (an old program), `instructionmemory.v`, `mul8bit.v`, `div8bit.v`, `sub8bit.v`, `adder8bit.v`, `adder4bit.v`, `adder2bit.v`, `tb.v`. `fulladder.v` and `halfadder.v` are only used by those.

## Simulation

With Icarus Verilog and a testbench that instantiates `datapath` (`top` uses the Gowin PLL primitive, which Icarus does not know; drive `datapath`'s UART inputs from the testbench, or add `uart.v`). Run it from the `src` folder, so `$readmemh` finds `program0.hex` … `program3.hex` and `` `include `` finds `aluopcodes.vh`:

```
cd src
iverilog -g2005 -o sim datapath.v pc.v instructions.v controlunit.v registerfile.v alu.v \
    adder32bit.v sub32bit.v bpu.v \
    mul32bit.v div32bit.v csr.v lsu.v datamemory.v mux.v ../testbench.v
vvp sim
```

Add `$dumpfile` / `$dumpvars` to the testbench to inspect waveforms in GTKWave.

## License

See [LICENSE](LICENSE).
