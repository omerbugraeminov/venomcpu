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
2:  call main
    li   t0, 0              # when main returns, go back to the bootloader
    jr   t0
