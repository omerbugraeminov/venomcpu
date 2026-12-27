# Venom32 architecture

Detailed notes on how Venom32 works: bare-metal programs, the instruction set and every part of the pipeline. For an overview, building and running, see the [README](../README.md).

## Writing programs

This section is about bare programs that run straight from RAM after reset, without the boot monitor (for C programs, use [`sw/`](../README.md#running-c-programs)). Programs are standard RV32IMAB_Zicsr machine code (`-march=rv32ima_zba_zbb_zbs_zicsr` for GCC or Clang; plain `-march=rv32im` code runs too). `src/program.hex` holds one 32-bit word per line, in hexadecimal. Line 0 is address `0x000`, line 1 is address `0x004`, and so on. The CPU starts executing at address 0 after reset. The same file also gives the initial contents of the data part of the RAM, since code and data share one memory.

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

- **Memory map:** RAM is 64 KB, addresses `0x0000`–`0xFFFF`. Put your code at the bottom and your data above it. Higher addresses wrap around. `0xFFF0` and `0xFFF4` are the UART, `0xFFE0`–`0xFFEF` the timer (see the [address table in the README](../README.md#the-boot-monitor)).
- **Ending a program:** there is no HALT instruction. End with a jump to itself, `jal x0, 0` (`0000006f`).
- **Output:** whatever the program writes to x1 appears on the LEDs, and bytes stored to `0xFFF0` go out over the UART.
- **Alignment:** loads and stores must be naturally aligned (halfwords on even addresses, words on multiples of 4). A misaligned access traps, see [Traps](#traps).

### Assembling with the GNU toolchain

```
riscv64-unknown-elf-as -march=rv32ima_zba_zbb_zbs_zicsr -mabi=ilp32 -o prog.o prog.s
riscv64-unknown-elf-objcopy -O binary prog.o prog.bin
python3 -c "import sys,struct; d=open('prog.bin','rb').read(); d+=bytes(-len(d)%4); [print('%08x'%w) for (w,) in struct.iter_unpack('<I',d)]" > src/program.hex
```

Then split it into the four lane files as shown above. `$readmemh` leaves the remaining RAM words uninitialized (on the FPGA they start as 0, in simulation as `x`).

### Example: LED counter

This was the shipped program before the bootloader (its hex files are kept in the project notes). x1 counts up forever. Each value is written to RAM and read back with a byte load, which checks that code and data really share the same memory, then a countdown loop keeps it on the LEDs for a while (the loop count was chosen for the slow clock of that time; at 99 MHz it would last only about a millisecond).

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
| Multiply/divide (M) | MUL, MULH, MULHSU, MULHU, DIV, DIVU, REM, REMU | MUL 3 cycles (DSP), DIV 35 cycles; division by 0 follows the RISC-V rules |
| Loads | LB, LH, LW, LBU, LHU | through the load-store unit |
| Atomics (A) | LR.W, SC.W, AMOSWAP.W, AMOADD.W, AMOXOR.W, AMOAND.W, AMOOR.W, AMOMIN.W, AMOMAX.W, AMOMINU.W, AMOMAXU.W | see [Atomics](#atomics-a); `aq`/`rl` bits are ignored (single in-order core) |
| Stores | SB, SH, SW | byte enables, only the selected bytes are written |
| Branches | BEQ, BNE, BLT, BGE, BLTU, BGEU | target = PC + imm |
| Jumps | JAL, JALR | write PC + 4 to `rd`, JALR clears bit 0 of the target |
| Upper immediate | LUI, AUIPC | AUIPC adds the immediate to its own PC |
| Address generation (Zba) | SH1ADD, SH2ADD, SH3ADD | `rd = (rs1 << n) + rs2`, array indexing in one instruction; 3 cycles (slow path) |
| Basic bit manipulation (Zbb) | ANDN, ORN, XNOR, MIN, MINU, MAX, MAXU, ROL, ROR, RORI, REV8, ORC.B, SEXT.B, SEXT.H, ZEXT.H, CLZ, CTZ, CPOP | 3 cycles, in the ALU's slow path (see [ALU](#alu)); CLZ/CTZ/CPOP are combinational `for` loops |
| Single-bit (Zbs) | BSET, BCLR, BINV, BEXT and the immediate forms BSETI, BCLRI, BINVI, BEXTI | bit number = low 5 bits of `rs2` or the immediate; 3 cycles (slow path) |
| CSR (Zicsr) | CSRRW, CSRRS, CSRRC, CSRRWI, CSRRSI, CSRRCI | 3 cycles in EX2, see [CSRs](#csrs-and-performance-counters) |
| System | ECALL, EBREAK, MRET | machine-mode traps, see [Traps](#traps) |
| Fences | FENCE, FENCE.I | executed as NOP (in-order core, one unified memory) |

## Architecture

![Venom32 architecture](architecture.svg)

### Pipeline

Each instruction goes through eight stages, and eight instructions are in flight at the same time:

```
[IF] ─if2 regs─▶ [IF2] ─id regs─▶ [ID] ─ex regs─▶ [EX1] ─ex2 regs─▶ [EX2] ─mem regs─▶ [MEM] ─la regs─▶ [LA] ─wb regs─▶ [WB]
 PC, BTB,         RAM output       split fields,   forwarding,       ALU, MUL/DIV,     address to RAM    pick byte/half/   write the
 address to       arrives,         immediate,      ALU operand       branch check,     port A, stores,   word, sign        register file,
 RAM port B       stored in        control unit,   select,           JALR target,      LR/SC, AMOs,      extension,        forward
                  idinst           registers,      alignment check   CSRs, traps       result mux        lafinal mux
                                   return stack
```

In the text below, Fetch is IF, Fetch 2 is IF2, Decode is ID, Memory is MEM, Load Align is LA and Write-back is WB. Execute is split in two: **EX1** picks the operands and **EX2** computes with them.

- **Fetch → Fetch 2:** the PC is the RAM's read address; the RAM's output register catches the instruction at the clock edge (the read is clocked). The `if2` registers carry what belongs to it: its address (`if2pc`), the prediction (`if2pred`, `if2ctr`, `if2target`) and `killif2`.
- **Fetch 2 → Decode:** `idinst` stores the instruction that came out of the RAM, and the `if2` values move into `idpc`, `idpred`, `idctr`, `idtarget` and `killid`. Decode starts from a register instead of the slow RAM output; this stage was added (Fetch used to feed Decode directly) because the RAM output → control unit path had become one of the longest in the CPU. `killid` turns the instruction into a NOP after reset or a flush.
- **Decode → EX1:** the `ex` registers hold everything the two Execute stages need: the two operand values (`exA`, `exB`), the ALU operation (`exop`, with its one-hot form `exfastsel` and the multi-cycle flag `exispoly`), the immediate (`exdata`), the destination register (`exout`), the source register numbers (`exopregA`, `exopregB`, used for forwarding), `funct3` (`exf3`, for the branch comparator, the alignment check and the LSU), the instruction's address (`expc`) and the decoded control signals (`exwen`, `exload`, `exstore`, `exalusrc`, `exbranch`, `exjal`, `exjalr`, `exauipc`, `exwbsel`).
- **EX1 → EX2:** the `ex2` registers: the ALU operands (`ex2A`, `ex2B` = `aluA`/`aluimmb`), the forwarded register values (`ex2fwdA`, `ex2fwdB`, for the branch comparator, the JALR target, CSR writes and stores), the immediate (`ex2data`), the address (`ex2pc`), the prediction (`ex2pred`, `ex2target`, `ex2ctr`), the result of the alignment check (`ex2misalload`, `ex2misalstore`), the interrupt mark (`ex2irq`, see [Interrupts](#interrupts)) and copies of the control signals (`ex2op`, `ex2fastsel`, `ex2ispoly`, `ex2f3`, `ex2branch`, `ex2jal`, `ex2jalr`, `ex2csr`, `ex2wen`, `ex2out`, `ex2wbsel`, …).
- **EX2 → Memory:** the `mem` registers: the ALU result (`memalu`, also the load/store address), the immediate (`memdata`, the LUI value), the value a store writes (`memA`), the return address (`mempc4` = PC + 4), `memf3`, the destination register (`memout`) and the control signals `memwen`, `memstore`, `memwbsel`. `memmisal` marks an instruction that trapped because of a misaligned address (see [Traps](#traps)).
- **Memory → Load Align:** the `la` registers: the non-load result (`ladata`, from the result mux), the destination register (`lareg`), `laenable`, and what the LSU needs to format a load: the byte offset (`laoff` = address[1:0]), the load type (`laf3`), `laload`, and `lauart` / `larx` (the load reads one of the two UART addresses instead of the RAM), `latimerdata` (the timer word) and `laram` (the load really reads the RAM). The RAM's port A output register holds the loaded word.
- **Load Align → Write-back:** `wbdata` (the final value, `lafinal`), `wbreg` (destination register) and `wbenable` (write or not). The register file is written from these.

### Control unit

`controlunit.v` decodes the 7-bit opcode into the control signals (`regwrite`, `alusrc`, `memread`, `memwrite`, `branch`, `jal`, `jalr`, `auipc`, `wbsel`) and, from `opcode`, `funct3` and `funct7`, the 6-bit ALU operation `aluop` (43 operations). The operation numbers are defined once in `src/aluopcodes.vh` and pulled into `controlunit.v`, `alu.v`, `mul32bit.v` and `div32bit.v` with `` `include ``, so the decoder and the ALU can never disagree.

For register instructions the decoder looks at `funct7` first (it names the group: base, M, Zba, the Zbs groups, MIN/MAX, rotates, ZEXT.H) and then at `funct3`. For immediate instructions it looks at `funct3` first and checks `funct7` only for `001` and `101` (shifts, Zbs immediates, RORI, REV8, ORC.B), because in all other I-type instructions those bits belong to the immediate. The one-operand Zbb instructions (CLZ, CTZ, CPOP, SEXT.B, SEXT.H) share one `funct7` and are told apart by the whole upper 12 bits (`funct12`).

The ALU's second operand is either `rs2` or the immediate (`alusrc`). Its first operand is `rs1`, or the instruction's own PC for AUIPC.

The result is chosen by a 4-input mux (`wbsel`). For loads the value comes from Load Align instead (`lafinal`: `loaddata`, the UART status / received byte at `0xFFF0` / `0xFFF4`, or a timer word at `0xFFE0`–`0xFFEF`; `ladata` for everything else). The slowest of these, `loaddata`, is picked first by one registered bit, `laram`:

- `00`: ALU result (arithmetic/logic instructions, AUIPC)
- `01`: data from the load-store unit (loads)
- `10`: the immediate (LUI)
- `11`: PC + 4 (JAL, JALR)

### ALU

The ALU is split in two so that its final result mux stays short:

- **Fast path (1 cycle):** ADD, SUB, XOR, AND, OR, SLL, SRL, SRA, SLT, SLTU. These are about 90% of the ALU operations in real programs (measured on Embench).
- **Slow path (3 cycles):** the other 25 B-extension operations (SH1ADD … CPOP). In the first cycle their operands are copied into `sa` and `sb`; in the second cycle `slowres` is computed from them and stored in `slowreg`; in the third cycle `slowreg` is the result.

The result is chosen one-hot, the same way as the forwarding inputs. Which fast result to take is decided two stages early, in Decode: `exfastsel <= (!csr && aluop < 10) ? (10'd1 << aluop) : 10'd0`, so exactly one of its 10 bits is set for a fast operation; it travels with the instruction and is used in EX2 as `ex2fastsel`. The multi-cycle results (multiplier, divider, slow path: `polyres`) are picked by the registered `ex2ispoly`, and a CSR read by `ex2csr`. Exactly one select is 1, so the whole choice is a single AND-OR instead of a chain of muxes:

```verilog
fastres = ({32{fastsel[ALUADD]}} & addresult) | ({32{fastsel[ALUSUB]}} & diff) | ... ;
result  = fastres | ({32{poly}} & polyres);                    // alu.v
memalu <= ({32{ex2csr}} & csrdatar) | aluresult;                // datapath.v
```

A slow operation reuses the multi-cycle mechanism of MUL/DIV (`ispoly`, `runi`, see [Multiplier and divider](#multiplier-and-divider)): in the first cycle the pipeline stalls and the two operands are copied into `sa` and `sb`; in the second cycle `slowres` is computed from `sa`/`sb` and written into `slowreg`; in the third cycle `slowdone` raises `done` and the instruction moves on. The MIN/MAX comparison is registered in the same first cycle (`isasmallb`, `isasmallbs`). Copying the operands first keeps the heavy slow operations (CPOP, CLZ, rotates) in a cycle of their own. On CoreMark splitting the ALU cost 1.8% more cycles; the shorter mux, together with the precomputed forwarding below, raised Fmax from 59 to 71.5 MHz (measured when it was added, in an earlier version of the pipeline). The third cycle (`slowreg`, `slowdone`) came later: `slowres` and the final choice in one cycle had become one of the longest paths. It costs another 1.9% of CoreMark's cycles.

A CSR read takes the same three cycles (`exispoly` is also set for CSR instructions), so its value can wait in a register, `csrdatar`, before the final choice. On CoreMark this costs nothing.

### Branches and jumps

Branches are resolved in EX2. A small comparator, separate from the ALU, checks the condition given by `funct3` on the forwarded operands (`ex2fwdA`, `ex2fwdB`):

| funct3 | Branch | Taken if |
|--------|--------|----------|
| `000` | BEQ | rs1 == rs2 |
| `001` | BNE | rs1 != rs2 |
| `100` | BLT | rs1 < rs2 (signed) |
| `101` | BGE | rs1 >= rs2 (signed) |
| `110` | BLTU | rs1 < rs2 (unsigned) |
| `111` | BGEU | rs1 >= rs2 (unsigned) |

```verilog
assign jalrtarget  = (ex2data + ex2fwdA) & ~32'd1;
assign actualtaken = (ex2branch && istkn) || ex2jal || ex2jalr;         // what really happened
assign mispred     = (actualtaken != ex2pred) ||                        // wrong direction, or
                     (ex2jalr && jalrtarget != {16'd0, ex2target});     // JALR went somewhere else
wire   flushnow    = (mispred || ex2trap || ex2mret) && !amostall && !redir;
assign target = ex2trap ? mtvecout : ex2mret ? mepcout :
                ex2jalr ? jalrtarget :
                ex2pred ? ex2pc + 4 : ex2pc + ex2data;                  // the opposite of the prediction
```

When a misprediction is found in EX2, `flushnow` is registered first (`redir`, `redirpc`) and acts one cycle later: the PC jumps to `redirpc`, `killif2` and `killid` turn the instructions in Fetch 2 and Decode into NOPs (`addi x0, x0, 0`) and the control signals of the `ex` and `ex2` registers are cleared, so the wrong instructions behind the branch are thrown away. Delaying the redirect by one cycle takes the branch comparator off the PC's path; meanwhile the first wrong-path instruction has reached EX2, where `!flush` blocks it from writing anything (registers, memory, CSRs, the predictor). A misprediction costs five cycles; a correct prediction costs nothing. The redirect address does not depend on the branch outcome: `target` is only used when the prediction was wrong, so for a branch or JAL the right address is simply the opposite of the prediction (PC + 4 if it was predicted taken, PC + imm if not). A JALR's target comes from a register, so besides the direction its predicted target (`ex2target`, carried down from Fetch) is compared with the real one. The JALR target has its own adder and wire (`jalrtarget`), so this check runs side by side with the branch comparator instead of after it: when it went through the `target` mux, which then depended on the branch outcome, the two long paths were in series and Fmax fell from 68 to 65 MHz; with its own wire it rose to 73.5 MHz (measured before Execute was split). JAL and JALR write their return address (`mempc4`) through the write-back mux.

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

The prediction travels down the pipeline with its instruction (`idpred` → `expred` → `ex2pred`, together with the counter value and the predicted target `idtarget` → `extarget` → `ex2target`). In EX2 the real outcome is compared with it, and the table entry is written: valid, tag, target and the counter moved one step toward taken or not taken (it saturates at `11` and `00`, so one odd outcome in a loop does not flip the prediction). Carrying the counter down the pipeline means the table needs only one read port. The table write happens one cycle after EX2 (the update signals are registered first), which takes the predictor off the longest path at no cost in cycles. Branches, JAL and JALR are predicted. For JALR the table stores the target it jumped to last time (`.updtarget(ex2jalr ? target : ex2pc + ex2data)`), which is right most of the time for switch tables and function pointers that keep going to the same place.

These measurements were made when the predictor was built, on shorter versions of the pipeline (a misprediction cost fewer cycles than now). On CoreMark, conditional branches are predicted in the right direction 92.5% of the time. Until JALR was predicted, every one of CoreMark's 7,962 JALRs flushed the pipeline; now 4,168 of them are predicted correctly, which cut the run from 504,779 to 492,458 cycles (−2.4%). A trace of all 75,545 CoreMark branches and jumps, replayed through models of other predictors, showed that a gshare predictor (global history) would add only half a percentage point here, and a return-address stack little (on CoreMark most JALRs are switch-table jumps, not returns), so the table itself stays simple. Returns are handled by the [return-address stack](#return-address-stack) in Decode. Simulated table sizes (before JALR prediction): 16 entries 489,716 cycles, 64 entries 482,734, 256 entries 482,268, 1024 entries 481,874, so 64 is where it stops paying off.

### Return-address stack

`ras.v` is a 16-entry stack of return addresses. In Decode, a JAL/JALR whose `rd` is a link register (x1 or x5) is a call and pushes its PC + 4; a JALR whose `rs1` is a link register and whose `rd` is not is a return and pops (the hint convention of the RISC-V spec). Push and pop happen only when Decode really moves on (`idmove`: no stall, use stall or flush), so an instruction waiting in Decode does not push twice.

When the branch table's prediction for a return differs from the top of the stack, Decode redirects the PC to the stack's address (`rasredir`) and turns the two younger instructions in Fetch and Fetch 2 into NOPs, so a mispredicted return costs 2 cycles instead of 5. The stack's address is also carried to EX2 as the predicted target, so EX2 checks the return against it. The pointer simply wraps when more than 16 calls are nested, and a call on a wrong path can leave a stale entry; both only cost a misprediction, which EX2 corrects.

Measured on the 7-stage version, where it was added: on CoreMark the gain is small (0.18% fewer cycles), because most of its JALRs are switch-table jumps, not returns. On Embench-IoT programs with more calls it is up to 1.3% (0.4% on average). It did not lower Fmax and cost about 200 logic cells.

### Forwarding (data hazards)

An instruction may need a register that an earlier instruction has not written yet. The value is forwarded from the stage that holds it. The decision *where* the value comes from is made one cycle early, while the instruction is still in Decode, and stored in 1-bit registers, so EX1 only has a mux and no comparisons at the start of its cycle:

```verilog
// Decode: an older instruction is being written back right now
assign fwdA   = (wbenable && (wbreg == opregA) && (wbreg != 0)) ? wbdata : reddataA;
// next cycle: who will be in EX1, Memory and Load Align
assign pipemove   = !stall;
assign nextexregA = pipemove ? opregA: exopregA;        // instruction stalled in EX1 stays
assign nextmemwen = pipemove ? ex2wen: (amostall && memwen);
assign nextmemreg = pipemove ? ex2out: memout;
assign nextlawen  = memwen && !amostall && (memwbsel != 2'b01);
assign nextmemwbsel = pipemove ? ex2wbsel: memwbsel;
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
// EX1: a flat AND-OR mux, no priority chain
assign exfwdA = ({32{fwdmemaluA}}  & memalu)  |
                ({32{fwdmemdataA}} & memdata) |
                ({32{fwdmempc4A}}  & mempc4)  |
                ({32{fwdlaA}}      & ladata)  |
                ({32{fwdwbA}}      & wbdata)  |
                ({32{fwdnoneA}}    & exA);
```

(and the same for B). The newest value wins: Memory first, then Load Align, then Write-back. Each comparison looks one stage back, because one cycle later every instruction will have moved one stage on: the instruction that will be in Memory is the one in EX2 now. A result that is still in EX2 cannot be forwarded, so an instruction that needs the result of the one directly in front of it waits one cycle (see [Use stall](#use-stall)). When EX2 is stalled (MUL, DIV, a slow ALU operation, an AMO), the instructions in EX1 and EX2 stay, Memory gets a bubble (or keeps the AMO), and the decisions are recomputed for that situation. When this was added it took 3 ns off the start of the three longest paths of that time (ALU result, slow path, branch redirect). A load is never forwarded from Load Align: its value comes out of the RAM and the LSU in that stage, and sending it on to the ALU in the same cycle made the longest path of the whole CPU. It is forwarded one cycle later from Write-back, out of a register. An SC result is not forwarded from Memory either (the reservation check is a 32-bit compare); the use stall treats SC like a load, so its result also comes from Write-back. Which value of the Memory stage to take (ALU result, LUI immediate or JAL/JALR return address) is also decided one cycle early, so `memwbsel` is no longer on the path into the ALU; and because the decisions are one-hot (the priority is already in them), `exfwdA` is a flat AND-OR of six values instead of a chain of muxes. `{32{x}}` repeats the bit `x` 32 times, so each term is either the value or zero. x0 is never forwarded, so writes to x0 are ignored as RISC-V requires. EX1 ends by choosing the ALU operands (`aluA` = `exfwdA` or the PC, `aluimmb` = `exfwdB` or the immediate) and registering them as `ex2A` and `ex2B`. The forwarded values themselves go to EX2 as `ex2fwdA` and `ex2fwdB`: they feed the branch comparator, `ex2fwdB` is also the value a store carries into Memory, and `ex2fwdA` is the base of the JALR target and the value a CSR instruction writes.

### Use stall

Forwarding starts from Memory, so a result is too late for the instruction directly behind it, and a load's value is ready to forward only in Write-back. An instruction that reads such a register waits in Decode:

| Distance to the instruction that writes the register | ALU, LUI, JAL/JALR, CSR | Load, AMO, SC |
|---|---|---|
| 1 (the very next instruction) | 1 cycle | 3 cycles |
| 2 | 0 | 2 cycles |
| 3 | 0 | 1 cycle |
| 4 or more | 0 | 0 |

So Decode must hold when the instruction in EX1 writes a register it reads (whatever kind of instruction that is), or when a load in EX2 or Memory does.

Checking this in Decode itself put a long chain in one cycle (Decode's instruction → its source registers → compare → `stall` → PC → predictor). So the decision is made one cycle early and kept in a flip-flop, `preloadstall`, and `loadstall` simply reads it:

- **Normal cycle:** everyone moves one step, so next cycle's Decode instruction is the one now coming out of the RAM in Fetch 2 (its `rs1`/`rs2` are always at bits [19:15]/[24:20], no decoding needed). It is compared with today's Decode (`nextexhit`, any instruction that writes a register), today's EX1 (`nextmemhit`, loads and SC) and today's EX2 (`nextex2hit`, loads and SC). If the Fetch 2 instruction will be killed (`killif2`), there is no reason to wait.
- **`stall` cycle** (MUL/DIV/slow ALU operation/AMO): Decode, EX1 and EX2 hold, so the instruction in Decode is compared with EX1 (any writer), EX2 (loads and SC, `ex2loadhit`) and, while an AMO waits there, Memory.
- **`loadstall` cycle:** Decode holds, a bubble goes into EX1, today's EX1 moves to EX2 and today's EX2 to Memory. Only a load or SC in one of those two keeps Decode waiting.
- **Flush:** the instruction in Decode is thrown away, so the flip-flop is cleared.

```verilog
assign loadstall = preloadstall;
// normal cycle:
preloadstall <= !killif2 && (nextexhit || nextmemhit || nextex2hit);   // compares against outinsmem[19:15] / [24:20]
```

When `loadstall` is 1, the PC, Fetch 2 and Decode hold, and a bubble goes into EX1. When the early decision was introduced (7-stage version), `preloadstall` was checked in simulation against the old, directly computed `loadstall` on every cycle of the riscv-tests and CoreMark before switching over.

### Multiplier and divider

**Multiplier (`mul32bit.v`).** `a * b` maps onto one of the FPGA's DSP blocks (one MULT36X36). Both operands are extended to 33 bits and multiplied as signed numbers: a signed operand gets its own sign bit on top, an unsigned one gets a 0, so a single signed multiplier serves MUL, MULH, MULHSU and MULHU.

```verilog
assign aext = {signa & a[31], a};
assign bext = {signb & b[31], b};
// cycle 1: ra <= aext; rb <= bext;   cycle 2: prod <= ra * rb; done <= 1;
```

The operands are registered first and multiplied in the next cycle, so the multiplier does not become the longest path. A multiply takes 3 cycles in EX2 (start, multiply, result), measured in the 8-stage version. MULH/MULHSU/MULHU return the upper 32 bits of the 64-bit product.

**Divider (`div32bit.v`).** Restoring long division, one quotient bit per cycle: 32 cycles plus start and finish, 35 cycles in total (measured). The sign logic lives inside the module: it works on absolute values and negates the result when needed. Division by zero returns all ones for the quotient and the dividend for the remainder, and the signed overflow case (−2³¹ / −1) follows the RISC-V rules.

When a MUL, DIV, slow ALU or CSR instruction reaches EX2 (the same mechanism for all of them):

1. A one-cycle `start` pulse (`polystart`) is sent to the ALU and the `runi` flag is set. Whether an instruction is multi-cycle is decided in Decode and kept in a register that travels with it (`exispoly`, then `ex2ispoly`), so `stall` does not have to decode `ex2op` at the start of the cycle; when this was added it took about 2 ns off the CSR and forwarding paths.
2. The `stall` signal holds the PC, Fetch 2, Decode and the `ex` and `ex2` registers, and sends bubbles into Memory.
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

1. **Read cycle** (`amoctn = 0`): the RAM reads the word. `amostall` holds the PC, Decode, EX1 and EX2, keeps the AMO in Memory and sends a bubble into Load Align.
2. **Hold cycle** (`amoctn = 1`): the old word is on the RAM output (`loaddata`) and is copied into the register `amoold`.
3. **Compute cycle** (`amoctn = 2`): `amoresult` is computed from `amoold` and `rs2` (add, swap, xor, and, or, min, max, minu, maxu) and stored in a register (`amoresult` is written in an `always @(posedge clk)` block).
4. **Write cycle** (`amoctn = 3`): the registered `amoresult` is written back to the RAM.

Computing from a register instead of straight from the RAM output keeps the RAM read → compute → RAM write path out of a single cycle, and registering the result keeps the 32-bit compare of AMOMIN/AMOMAX away from the RAM's write port.

```verilog
wire amostall = memamo && (amoctn != 2'd3);
wire stall    = (runi ? !aludone : (ex2ispoly && !flush)) || amostall;
```

The control unit marks an AMO like a load (`memread = 1`, write-back from RAM). A RAM lane does not update its read output in a cycle where it writes, so in Load Align the RAM output still holds the old value, and it reaches `rd` through the normal load path. The use stall treats an AMO like any other load. While EX1 is frozen by a stall, its operands are refreshed from the forwarding network every cycle (`exA <= exfwdA`), so a value that leaves the forwarding window during the stall is not lost.

### Memory and the load-store unit

Code and data share one RAM (`datamemory.v`, 16384 × 32 bit = 64 KB) with two ports. Both reads are clocked: the address goes in on one clock edge and the data comes out on the next.

- **Port B** (read only) is used by Fetch: `addressB` is the PC.
- **Port A** (read and write) is used by the Memory stage through the **load-store unit** (`lsu.v`). The loaded word comes out in Load Align.

RISC-V addresses are byte addresses, while the RAM stores 32-bit words. The LSU splits the address: `address[15:2]` selects the word (RAM line) and `address[1:0]` the byte inside it (little-endian, byte 0 is bits `[7:0]`).

- **Loads:** the RAM returns the whole word in Load Align, where the LSU picks the byte or halfword (using `laoff` and `laf3`) and extends it to 32 bits: with the sign bit for LB/LH, with zeros for LBU/LHU.
- **Stores:** the RAM has a 4-bit byte enable (`byen`), one bit per byte. The LSU sets it from `funct3` and the address (SW `1111`, SH `0011`/`1100`, SB one bit), and copies the byte or halfword into every lane of the write data, so the enabled lane always holds the right value.

Inside, the RAM is four separate 8-bit memories, one per byte lane, made with a `generate` loop. Each lane writes its byte only when its `byen` bit is set, and reads otherwise. Each lane is a plain memory with one write enable, which every FPGA tool maps cleanly onto block RAM. Each lane is initialized from its own file (`program0.hex` … `program3.hex`) with `$readmemh`. Gowin places the whole RAM in 32 of the 46 block RAMs of the GW2AR-18. The rest is free for future hardware.

### CSRs and performance counters

All CSR work happens in `csr.v`, a separate module next to EX2. A CSR instruction reads the old value of the CSR and writes a new one in the same instruction:

| funct3 | Instruction | rd ← | CSR ← |
|--------|-------------|------|-------|
| `001` / `101` | CSRRW / CSRRWI | old CSR | rs1 / uimm |
| `010` / `110` | CSRRS / CSRRSI | old CSR | old CSR \| rs1 / uimm (set bits) |
| `011` / `111` | CSRRC / CSRRCI | old CSR | old CSR & ~rs1 / uimm (clear bits) |

CSRRS/CSRRC do not write when the rs1 field is 0, so `csrr rd, csr` (= `csrrs rd, csr, x0`) only reads. The CSR address is the low 12 bits of the I-type immediate (`ex2data[11:0]`), rs1 comes through forwarding (`ex2fwdA`), and the 5-bit `uimm` is the rs1 field itself (`ex2opregA`). The old value is registered first (`csrdatar`, see [ALU](#alu)) and then replaces the ALU result on its way into `memalu`, so it travels down the pipeline and is forwarded like any other result.

| CSR | Address | |
|-----|---------|-|
| `mcycle` / `mcycleh` | `0xB00` / `0xB80` | 64-bit clock cycle counter |
| `minstret` / `minstreth` | `0xB02` / `0xB82` | 64-bit retired instruction counter |
| `cycle`, `cycleh`, `instret`, `instreth` | `0xC00`, `0xC80`, `0xC02`, `0xC82` | read-only copies of the counters |
| `mstatus` | `0x300` | bit 3 MIE: interrupts allowed, bit 7 MPIE: its value before the trap; MPP always reads 3 (machine mode) |
| `mie` | `0x304` | bit 7: timer interrupt allowed |
| `mip` | `0x344` | bit 7: timer interrupt waiting (read-only) |
| `mscratch` | `0x340` | free 32-bit register |
| `mtvec` | `0x305` | trap handler address (direct mode, low 2 bits always 0) |
| `mepc` | `0x341` | address of the instruction that trapped (low 2 bits always 0) |
| `mcause` | `0x342` | why the trap happened (11 = ECALL, 3 = EBREAK, 4 = misaligned load / LR, 6 = misaligned store / SC / AMO, 0x80000007 = timer interrupt) |
| `mtval` | `0x343` | the address of the misaligned access; 0 after ECALL, EBREAK and interrupts |

An instruction counts as retired when it leaves EX2 (`ex2valid && !stall && !flush && !ex2irq`). `ex2valid` marks real instructions, so bubbles and flushed instructions are not counted. For now writes to the counters are ignored. `mstatus`, `mie`, `mscratch`, `mtvec`, `mepc`, `mcause` and `mtval` are writable. Other addresses read as 0.

**CoreMark:** **1.56 CoreMark/MHz** in this version (about 154 CoreMark at the board's 99 MHz; 1.73 CoreMark/MHz, about 172 CoreMark, when compiled with `-mtune=sifive-7-series`, which schedules instructions around the use stalls); the 7-stage version before it had **2.00 CoreMark/MHz**, about **152 CoreMark at 76 MHz** (clang `-O2`, `-march=rv32im_zba_zbb_zbs_zicsr`, simulated on the real source files, time measured with `mcycle`; CRCs match the reference). Moving the multiplier onto the DSP block took it from 1.19 to 1.85, and branch prediction to 2.04. The delayed branch redirect and the 2-cycle slow ALU path then gave back a few percent per MHz in exchange for a much faster clock (1.98 at 71.5 MHz), JALR prediction brought it back to 2.03, and the Fetch 2 stage (one more instruction thrown away on a misprediction) took it to 1.99 (the later speed-ups, precomputed load-use stall, registered AMO result, `sa`/`sb` and the one-hot result select, did not change it); the return-address stack then took it to 2.00. The biggest loss of the 7-stage version was load-use stalls (about 16% of the cycles), because of the Load Align stage; splitting Execute made these waits one cycle longer, added a one-cycle wait after every other result that is used right away, and made a misprediction cost five cycles instead of four, which is why CoreMark/MHz dropped from 2.00 to 1.58 while the clock went up. The third slow-path cycle (`slowreg`) then took it to 1.56.

**Earlier measurement:** a C program (clang `-O2`: insertion sort of 200 numbers, CRC32, 8×8 matrix multiply) runs 89,338 instructions in 155,256 cycles: **IPC ≈ 0.58**, about **36 MIPS at 63 MHz** (the Fmax at that time). The main losses then were the 32-cycle multiplier, the 2-cycle taken-branch penalty and load-use stalls; the first two have since been fixed.

### Traps

ECALL, EBREAK and MRET are decoded in `controlunit.v` (opcode SYSTEM, funct3 = 0, told apart by bits [31:20]: `0x000`, `0x001`, `0x302`) and travel to EX2 like other control signals (`ex2ecall`, `ex2ebreak`, `ex2mret`). In EX2 they work like a jump:

- **ECALL / EBREAK** (`ex2trap`): `csr.v` saves the instruction's own PC in `mepc` and the cause in `mcause` (11 or 3), sets `mtval` to 0, and the PC jumps to `mtvec`.
- **Misaligned load / store / AMO**: EX1 adds only the low two address bits (`exaddrlow = exfwdA[1:0] + exdata[1:0]`) and checks them against the access size (`exf3[1:0]`: word needs `00`, half needs bit 0 clear); the result is registered as `ex2misalload` (loads, LR) and `ex2misalstore` (stores, SC, AMOs). In EX2 `ex2misal` joins `ex2trap` (mcause 4 or 6) and clears the instruction's Memory-stage enables (`memwen`, `memstore`, `memlr`, `memsc`, `memamo`), because the flush arrives one cycle late and the trapping instruction itself still moves into Memory. The address goes into `mtval` one cycle later, see below.
- **MRET**: the PC jumps to `mepc`, and MIE gets back its value from MPIE.

All of them reuse the branch machinery: they are added to `flushnow` (the five younger instructions are killed, so a trap or MRET costs five cycles like a misprediction) and to the `target` mux.

**`mtval`** holds the address of the misaligned access, so a handler can see which address was wrong without decoding the instruction. That address is the ALU's result, and writing it into `mtval` in the same cycle as `mepc` and `mcause` made ALU → `mtval` the longest path of the CPU: Fmax fell from 100.1 to 83.4 MHz. So it is written one cycle later. By then the address is already in the register `memalu`, where every load and store puts it, and a flip-flop (`memmisal`) remembers that the instruction now in Memory trapped because of its address:

```verilog
memmisal <= ex2misal && !stall && !flush;     // datapath.v, with the mem registers
// csr.v
if(trap) begin mepc <= trappc; mcause <= cause; mtval <= 0; end
else if(memmisal) mtval <= mtvaladdr;         // mtvaladdr = memalu
```

With this Gowin reported 100.06 MHz again. No program can see the late write: the first instruction of the handler reaches EX2, where CSRs are read, several cycles after it.

`mepc` points at the ECALL itself, so a handler that wants to continue after it adds 4 to `mepc` before MRET:

```
handler:
    csrr t0, mepc
    addi t0, t0, 4
    csrw mepc, t0
    mret
```

Every trap also copies MIE into MPIE and clears MIE, so a handler is not interrupted again until its MRET. There is only machine mode; the other privilege CSRs read as 0 and ignore writes.

### Interrupts

Venom32 has one interrupt, the machine timer. The timer is part of `datapath.v`: `mtime` is a 64-bit register that counts clock cycles, `mtimegoal` is the time to interrupt at (`mtimecmp` in the RISC-V specification; all ones after reset).

| Address | | |
|---|---|---|
| `0xFFE0` / `0xFFE4` | `mtime` low / high | read only |
| `0xFFE8` / `0xFFEC` | `mtimegoal` low / high | read and write (whole words) |

```verilog
mip         <= (mtime >= mtimegoal);                              // datapath.v
intrrequest  = mstatusmie && mietimer && mip;                     // csr.v
ex2irq      <= exvalid && intrrequest && !exispoly && !ex2csr;    // datapath.v, with the ex2 registers
```

An interrupt does not belong to any instruction, so one is chosen: when a request is waiting, the instruction moving from EX1 to EX2 is marked with `ex2irq`. In EX2 the mark works like ECALL: it joins `ex2trap`, `mepc` gets the instruction's PC and `mcause` gets `0x80000007`. The marked instruction must not do anything, so its Memory-stage enables are cleared and it is not counted as retired; after MRET it runs from the start.

- `exvalid`: a bubble has no useful PC to return to.
- `!exispoly`: a multi-cycle instruction (MUL, DIV, slow ALU, CSR) holds EX2, and the redirect does not wait for `stall`. The interrupt waits for the next instruction instead.
- `!ex2csr`: the CSR instruction just ahead may be turning interrupts off.

If the marked instruction is flushed, nothing is lost: the request is a level and stays until `mtimegoal` is moved forward. That is also how a handler ends the request. The two halves are written separately, so write all ones to the high half first, then the low half, then the real high half; otherwise a half-written goal could be in the past. To read `mtime`, read high, low, high again and repeat if the high half changed. `sw/examples/timer.c` does both.

The handler needs to save every register it uses (in C: `__attribute__((interrupt("machine")))`). The default handler in `sw/lib/crt0.S` only prints the cause.

### Verification (riscv-tests)

Venom32 runs the official [riscv-tests](https://github.com/riscv-software-src/riscv-tests), with the standard `p` environment of [riscv-test-env](https://github.com/riscv/riscv-test-env): each test sets up `mtvec`, starts with MRET, and reports its result with ECALL to a trap handler that writes it to `tohost`. They are linked at address 0, loaded through `program0.hex` … `program3.hex` and simulated with Icarus Verilog on the real source files.

| Suite | Result |
|-------|--------|
| rv32ui (base integer, incl. `fence_i`) | 42 / 43 ✅ |
| rv32um (multiply/divide) | 8 / 8 ✅ |
| rv32ua (atomics: `lrsc` and the nine AMOs) | 10 / 10 ✅ |
| rv32uzba (address generation) | 3 / 3 ✅ |
| rv32uzbb (basic bit manipulation) | 18 / 18 ✅ |
| rv32uzbs (single-bit) | 8 / 8 ✅ |

These six suites are the 89 / 90 in the README. The only failure is `ma_data`, which expects misaligned loads and stores (for example `lw` from address `0x1001`) to be done in hardware. Venom32 traps on them instead, which RISC-V allows.

The machine-mode suite, rv32mi, is counted separately: 9 / 16 pass (`csr`, `lh-`, `lw-`, `sh-`, `sw-misaligned`, `ma_addr`, `sbreak`, `scall`, `zicntr`), which makes 98 / 106 with the six suites above. `lh-`, `lw-`, `sh-`, `sw-misaligned` and `ma_addr` accept a trap; `ma_addr` also compares `mtval` with the misaligned address. The other seven need parts of machine mode that Venom32 does not have (`illegal`, `instret_overflow`, `ma_fetch`, `mcsr`, `pmpaddr`, `shamt`) or do not build here (`breakpoint`).

The rv32 `zext_h`, `sext_b` and `sext_h` tests reuse 64-bit test values. GNU as silently cuts them to 32 bits, Clang refuses them; a three-line change to `test_macros.h` (masking the inputs with `MASK_XLEN`, as the other macros already do) makes them build with Clang too.

### Timing and size

The Gowin timing report gives an Fmax of **100.11 MHz** for the current version on the Tang Nano 20K (constraint 100 MHz, no failing paths), and the board runs at 99 MHz. The number depends on placement: small changes have moved it between about 87 and 100 MHz (Place Option 2, Route Option 1). The longest paths are now the divider's `done` through `stall` into the forwarding decisions, the branch predictor's lookup into the next PC, and the AMO result. The 32-bit adder uses the FPGA's fast carry chain (`a + b + cin`). The design uses about 5,800 logic cells (28%), about 2,150 registers, 33 of 46 block RAMs, two DSP blocks (one MULT36X36) and one PLL of the GW2AR-18.

How the clock got here (the 8-bit Venom Extended reached 95 MHz):

- **5 stages to 6.** Moving the RAM into clocked block RAM first dropped Fmax to 53 MHz, because a load's data went from the RAM through the LSU and forwarding into the ALU in one cycle. The Load Align stage split that path and brought it back to 63 MHz.
- **56 → 71.5 MHz.** Adding traps, the B and A extensions and branch prediction slowly pulled it down to 56 MHz; shortening the critical paths (SC result no longer forwarded from Memory, delayed predictor update, 3-cycle AMO, split ALU and forwarding decisions made one cycle early) brought it to 71.5 MHz.
- **73.5 MHz.** Working toward 100 MHz, `src/venom.sdc` now asks Gowin for a 10 ns clock and a long list of paths, which are grouped by where they start and end; the forwarding decisions were made fully one-hot, the multi-cycle flag precomputed and the JALR check moved off the branch comparator.
- **7 stages, 76 MHz.** Precomputing the ALU's `done` signal and adding the Fetch 2 stage removed the stall path and all paths that started at the RAM output. Precomputing the load-use stall (`preloadstall`), registering the AMO result (AMOs take 4 cycles), copying the slow ALU path's operands into `sa`/`sb` first, and selecting the ALU result one-hot (`exfastsel`) brought it to about 74 MHz; with the return-address stack the report showed about 76 MHz (the board ran at 69 MHz).
- **8 stages, 82 → 88 MHz.** Splitting Execute into EX1 and EX2 gave 82 MHz, and registering the MIN/MAX comparison at the start of the slow path (two comparators instead of four) 88 MHz.
- **88–100 MHz.** Taking the branch outcome off the redirect address and registering the divider's sign correction (`qout`, `rout`, in the last division cycle) gave about 88–97 MHz depending on placement (the board ran at 93 MHz). The version with the misaligned-access trap reached 100.1 MHz, and the board went to 99 MHz.
- **`mtval`.** Writing the address in the trap cycle dropped it to 83.4 MHz; writing it one cycle later from `memalu` (see [Traps](#traps)) brought it back to 100.06 MHz.
- **Timer interrupt.** The timer's read data made the load path longer (95.4 MHz); picking RAM data with one registered bit (`laram`) took that path off the list. With the faster UART (`CLKSPERBIT` 111) one placement reported 100.1 MHz, but on the board it computed wrong results at 99 MHz and right ones at 90 MHz: its ALU → `memalu` paths had only about 0.1 ns to spare. Registering the CSR value (`csrdatar`) and the slow ALU result (`slowreg`) took those paths off the top of the report. The result is 100.11 MHz again, and this version works on the board at 99 MHz.
