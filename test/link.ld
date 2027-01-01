/* Copyright (c) 2026 Ömer Buğra Eminov */
/* SPDX-License-Identifier: CERN-OHL-S-2.0 */
/* Source: https://github.com/omerbugraeminov/venomcpu */

OUTPUT_ARCH("riscv")
ENTRY(_start)
SECTIONS {
  . = 0x0;
  .text.init : { *(.text.init) }
  . = ALIGN(0x100);
  .tohost : { *(.tohost) }
  .text : { *(.text) }
  .data : { *(.data) }
  .bss : { *(.bss) }
  _end = .;
}
