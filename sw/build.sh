#!/bin/bash
# Copyright (c) 2026 Ömer Buğra Eminov
# SPDX-License-Identifier: GPL-3.0-only
# Source: https://github.com/omerbugraeminov/venomcpu

# Usage: ./build.sh examples/echo.c     -> build/echo.bin (uploaded through the bootloader)
#        ./build.sh boot                -> monitor (boot program) + program0..3.hex for src/
set -e
cd "$(dirname "$0")"
CC="clang --target=riscv32 -march=rv32ima_zicsr_zifencei_zba_zbb_zbs -mabi=ilp32 -mno-relax"
mkdir -p build
if [ "$1" = "boot" ]; then
    $CC -Oz -ffreestanding -fno-builtin -nostdlib -static -fuse-ld=lld -T boot/boot.ld boot/start.S boot/monitor.c -o build/boot.elf
    llvm-objcopy -O binary build/boot.elf build/boot.bin
    mkdir -p build/boot_hex
    python3 tools/mkhex.py build/boot.bin build/boot_hex
    echo "monitor: $(stat -c%s build/boot.bin) bytes -> build/boot_hex/program0..3.hex"
else
    name=$(basename "$1" .c)
    $CC -O2 -mtune=sifive-7-series -ffreestanding -fno-builtin -nostdlib -static -Ilib -T lib/link.ld \
        -ffunction-sections -fdata-sections -Wl,--gc-sections \
        lib/crt0.S lib/*.c "$1" -o build/$name.elf
    llvm-objcopy -O binary build/$name.elf build/$name.bin
    echo "$name: $(stat -c%s build/$name.bin) bytes -> build/$name.bin"
fi
