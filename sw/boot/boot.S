# Venom32 UART bootloader
# Bellek: 0x0000 bootloader, 0x1000.. kullanici programi, 0xFFF0/0xFFF4 UART
# Protokol: 'V' + uzunluk (4 bayt, little-endian) + veri  -> 'K' + toplam (4 bayt) -> 0x1000'e atla
#           'R' -> 0x1000'deki programi tekrar calistir

    .section .text.init
    .globl _start
_start:
    la   a1, banner
    call puts

wait:
    call getc
    li   t2, 'V'
    beq  a0, t2, upload
    li   t2, 'R'
    beq  a0, t2, run
    j    wait

upload:
    li   s1, 0              # uzunluk
    li   s2, 0              # kaydirma
    li   s6, 4
lenloop:
    call getc
    sll  a0, a0, s2
    or   s1, s1, a0
    addi s2, s2, 8
    addi s6, s6, -1
    bnez s6, lenloop

    li   t2, 0xE000         # en fazla 56 KB
    bgtu s1, t2, toobig

    li   s3, 0x1000         # yazma adresi
    li   s4, 0              # toplam
    mv   s5, s1
recv:
    beqz s5, done
    call getc
    sb   a0, 0(s3)
    add  s4, s4, a0
    addi s3, s3, 1
    addi s5, s5, -1
    j    recv

done:
    li   a0, 'K'
    call putc
    li   s6, 4
sumloop:
    andi a0, s4, 0xFF
    call putc
    srli s4, s4, 8
    addi s6, s6, -1
    bnez s6, sumloop
    fence.i

run:
    li   t0, 0x1000
    jr   t0

toobig:
    li   a0, 'E'
    call putc
    j    wait

# a0 <- UART'tan bir bayt (gelene kadar bekler)
getc:
    li   t0, 0xFFF0
1:  lw   t1, 0(t0)
    andi t1, t1, 2
    beqz t1, 1b
    lw   a0, 4(t0)
    ret

# a0 -> UART
putc:
    li   t0, 0xFFF0
1:  lw   t1, 0(t0)
    andi t1, t1, 1
    bnez t1, 1b
    sb   a0, 0(t0)
    ret

# a1 = yazi adresi (sifirla biter)
puts:
    mv   s7, ra
2:  lbu  a0, 0(a1)
    beqz a0, 3f
    call putc
    addi a1, a1, 1
    j    2b
3:  mv   ra, s7
    ret

    .section .rodata
banner:
    .string "\r\nVenom32 bootloader hazir. (V = yukle, R = calistir)\r\n"
