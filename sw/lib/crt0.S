# Venom32 C programlari icin baslangic kodu (0x1000'den baslar)
    .section .text.init
    .globl _start
_start:
    li   sp, 0xFF00         # yigin, UART adreslerinin altindan asagi buyur
    la   t0, _bss_start     # sifirlanmasi gereken degiskenler
    la   t1, _bss_end
1:  bgeu t0, t1, 2f
    sw   zero, 0(t0)
    addi t0, t0, 4
    j    1b
2:  call main
    li   t0, 0              # main bitince bootloader'a don
    jr   t0
