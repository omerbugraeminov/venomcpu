// Copyright (c) 2026 Ömer Buğra Eminov
// SPDX-License-Identifier: GPL-3.0-only
// Source: https://github.com/omerbugraeminov/venomcpu

# Venom32 monitor start-up (address 0, runs after reset)
    .section .text.init
    .globl _start
_start:
    li   sp, 0xFF00         # stack below the UART addresses (a loaded program sets its own)
    csrw mtvec, zero        # a program that traps without its own handler comes back here
    call main
    j    _start
