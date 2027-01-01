// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: GPL-3.0-only
// Source: https://github.com/omerbugraeminov/venomcpu

# Start-up code for Venom32 C programs (starts at 0x1000)
    .section .text.init
    .globl _start
_start:
    li   sp, 0xFF00         # stack, grows down from just below the UART addresses
    la   t0, _bss_start     # variables that must start at zero (.bss)
    la   t1, _bss_end
1:  bgeu t0, t1, 2f
    sw   zero, 0(t0)
    addi t0, t0, 4
    j    1b
2:  la   t0, _trap          # unexpected traps print their cause instead of silently restarting
    csrw mtvec, t0
    call main
    li   t0, 0              # when main returns, go back to the bootloader
    jr   t0

# Unexpected trap (misaligned access, ecall, ebreak): print the cause and the address
# of the instruction, then wait for any key and go back to the bootloader.
    .align 2
_trap:
    la   a1, _trapmsg
    call _tputs
    csrr a0, mcause
    call _thex
    la   a1, _trapmsg2
    call _tputs
    csrr a0, mepc
    call _thex
    la   a1, _trapmsg3
    call _tputs
    li   t0, 0xFFF0
3:  lw   t1, 0(t0)
    andi t1, t1, 2
    beqz t1, 3b
    lw   t1, 4(t0)
    li   t0, 0
    jr   t0

_tputc:                         # a0 -> UART
    li   t0, 0xFFF0
4:  lw   t1, 0(t0)
    andi t1, t1, 1
    bnez t1, 4b
    sb   a0, 0(t0)
    ret
_tputs:                         # a1 = string
    mv   t3, ra
5:  lbu  a0, 0(a1)
    beqz a0, 6f
    call _tputc
    addi a1, a1, 1
    j    5b
6:  mv   ra, t3
    ret
_thex:                          # a0 = value, 8 hex digits
    mv   t3, ra
    mv   t4, a0
    li   t5, 8
7:  srli a0, t4, 28
    slli t4, t4, 4
    addi a0, a0, '0'
    li   t6, '9'
    bleu a0, t6, 8f
    addi a0, a0, 7
8:  call _tputc
    addi t5, t5, -1
    bnez t5, 7b
    mv   ra, t3
    ret

    .section .rodata
_trapmsg:  .string "\r\n*** trap: mcause="
_trapmsg2: .string " mepc="
_trapmsg3: .string "  (4/6 = misaligned load/store, 11 = ecall, 3 = ebreak). Press a key.\r\n"
