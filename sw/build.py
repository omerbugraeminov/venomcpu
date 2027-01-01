# Copyright (c) 2026 Ömer Buğra Eminov
# SPDX-License-Identifier: GPL-3.0-only
# Source: https://github.com/omerbugraeminov/venomcpu

"""Venom32 build script (Windows / Linux / Mac).

Usage:
    python sw/build.py sw/examples/echo.c    -> sw/build/echo.bin
    python sw/build.py boot                  -> monitor (boot program) + sw/build/boot_hex/program0..3.hex

Needs: LLVM (clang, ld.lld, llvm-objcopy).  Windows install:  winget install LLVM.LLVM
"""
import os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
B = os.path.join(HERE, "build")
FLAGS = ["--target=riscv32", "-march=rv32ima_zicsr_zifencei_zba_zbb_zbs",
         "-mabi=ilp32", "-mno-relax", "-nostdlib", "-static", "-fuse-ld=lld"]


def find(tool):
    p = shutil.which(tool)
    if p:
        return p
    for d in (r"C:\Program Files\LLVM\bin", r"C:\Program Files (x86)\LLVM\bin"):
        q = os.path.join(d, tool + ".exe")
        if os.path.exists(q):
            return q
    sys.exit(f"'{tool}' not found. Is LLVM installed?  (Windows: winget install LLVM.LLVM)")


def run(cmd):
    r = subprocess.run(cmd)
    if r.returncode:
        sys.exit("Build failed.")


def mkhex(binpath, outdir):
    d = open(binpath, "rb").read()
    d += b"\0" * (65536 - len(d))
    os.makedirs(outdir, exist_ok=True)
    for k in range(4):
        with open(os.path.join(outdir, f"program{k}.hex"), "w") as f:
            f.write("\n".join("%02x" % d[i + k] for i in range(0, 65536, 4)) + "\n")


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    clang, objcopy = find("clang"), find("llvm-objcopy")
    os.makedirs(B, exist_ok=True)
    if sys.argv[1] == "boot":
        elf, bin_ = os.path.join(B, "boot.elf"), os.path.join(B, "boot.bin")
        run([clang, *FLAGS, "-Oz", "-ffreestanding", "-fno-builtin", "-T", os.path.join(HERE, "boot", "boot.ld"),
             os.path.join(HERE, "boot", "start.S"), os.path.join(HERE, "boot", "monitor.c"), "-o", elf])
        run([objcopy, "-O", "binary", elf, bin_])
        mkhex(bin_, os.path.join(B, "boot_hex"))
        print(f"monitor: {os.path.getsize(bin_)} bytes -> {os.path.join(B, 'boot_hex')}  (copy program0..3.hex to src/ and rebuild in Gowin)")
        return
    src = sys.argv[1]
    name = os.path.splitext(os.path.basename(src))[0]
    lib = os.path.join(HERE, "lib")
    elf, bin_ = os.path.join(B, name + ".elf"), os.path.join(B, name + ".bin")
    libc = sorted(os.path.join(lib, f) for f in os.listdir(lib) if f.endswith(".c"))   # venom.c, gfx.c, ...
    run([clang, *FLAGS, "-O2", "-mtune=sifive-7-series", "-ffreestanding", "-fno-builtin", "-I", lib,
         "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",   # drop library code you don't use
         "-T", os.path.join(lib, "link.ld"),
         os.path.join(lib, "crt0.S"), *libc, src, "-o", elf])
    run([objcopy, "-O", "binary", elf, bin_])
    print(f"{name}: {os.path.getsize(bin_)} bytes -> {bin_}")
    print(f"To upload:  python sw/tools/venomload.py COM4 {os.path.relpath(bin_)}  (or use Venom Studio)")


if __name__ == "__main__":
    main()
