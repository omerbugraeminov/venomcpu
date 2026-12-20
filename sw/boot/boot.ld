ENTRY(_start)
SECTIONS
{
    . = 0;
    .text   : { *(.text.init) *(.text*) }
    .rodata : { *(.rodata*) *(.srodata*) }
    .data   : { *(.data*) *(.sdata*) *(.sbss*) *(.bss*) }
    ASSERT(. <= 0x1000, "the monitor must fit in 4 KB (programs start at 0x1000)")
}
