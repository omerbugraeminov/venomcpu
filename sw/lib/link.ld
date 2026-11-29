ENTRY(_start)
SECTIONS
{
    . = 0x1000;
    .text   : { *(.text.init) *(.text*) }
    .rodata : { *(.rodata*) *(.srodata*) }
    .data   : { *(.data*) *(.sdata*) }
    . = ALIGN(4);
    _bss_start = .;
    .bss    : { *(.bss*) *(.sbss*) *(COMMON) }
    . = ALIGN(4);
    _bss_end = .;
}
