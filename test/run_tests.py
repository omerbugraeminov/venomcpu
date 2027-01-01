# Copyright (c) 2026 Ömer Buğra Eminov
# SPDX-License-Identifier: CERN-OHL-S-2.0
# Source: https://github.com/omerbugraeminov/venomcpu

"""Runs riscv-tests on Venom32 in Icarus Verilog.

usage: python test/run_tests.py PATH_TO_RISCV_TESTS

Exit code 0: every test passed, except the ones in KNOWN_FAILURES.
Needs iverilog, clang, lld and llvm (objcopy, nm) in PATH.
"""
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parent / "src"

SUITES = ["rv32ui", "rv32um", "rv32ua", "rv32uzba", "rv32uzbb", "rv32uzbs"]

# misaligned accesses trap on Venom32 instead of being done in hardware
KNOWN_FAILURES = {"rv32ui/ma_data"}

SOURCES = """datapath.v pc.v bpu.v ras.v instructions.v controlunit.v registerfile.v
alu.v adder32bit.v sub32bit.v mul32bit.v div32bit.v csr.v lsu.v datamemory.v mux.v""".split()

RAM_BYTES = 65536


def run(command, **kwargs):
    return subprocess.run([str(c) for c in command], capture_output=True, text=True, **kwargs)


def build_simulator(folder):
    sim = folder / "sim.vvp"
    result = run(["iverilog", "-g2012", "-I", SRC, "-s", "tb", "-o", sim, HERE / "tb.v"]
                 + [SRC / name for name in SOURCES])
    if result.returncode != 0:
        print(result.stdout + result.stderr)
        sys.exit("Verilog did not compile")
    return sim


def run_test(sim, riscv_tests, name, folder):
    """Returns (passed, message)."""
    work = folder / name.replace("/", "_")
    work.mkdir()
    elf, binary = work / "test.elf", work / "test.bin"
    isa = riscv_tests / "isa"

    result = run(["clang", "--target=riscv32", "-march=rv32ima_zicsr_zifencei_zba_zbb_zbs",
                  "-mabi=ilp32", "-nostdlib", "-static", "-mno-relax", "-fuse-ld=lld",
                  "-I", riscv_tests / "env" / "p", "-I", isa / "macros" / "scalar",
                  "-T", HERE / "link.ld", isa / (name + ".S"), "-o", elf])
    if result.returncode != 0:
        return False, "COMPILE ERROR\n" + result.stderr
    result = run(["llvm-objcopy", "-O", "binary", elf, binary])
    if result.returncode != 0:
        return False, "OBJCOPY ERROR\n" + result.stderr
    symbols = run(["llvm-nm", elf]).stdout
    match = re.search(r"^([0-9a-f]+) \w tohost$", symbols, re.M)
    if not match:
        return False, "no tohost symbol"

    data = binary.read_bytes()
    if len(data) > RAM_BYTES:
        return False, "program does not fit in RAM"
    data = data.ljust(RAM_BYTES, b"\0")
    for lane in range(4):  # the RAM has one hex file per byte lane
        (work / f"program{lane}.hex").write_text(
            "\n".join(f"{byte:02x}" for byte in data[lane::4]) + "\n")

    try:
        output = run(["vvp", "-n", sim, "+TOHOST=" + match.group(1)], cwd=work, timeout=300).stdout
    except subprocess.TimeoutExpired:
        return False, "TIMEOUT (simulator)"
    lines = [l for l in output.splitlines() if re.match(r"PASS|FAIL|TIMEOUT", l)]
    message = lines[0] if lines else "no result\n" + output
    return message.startswith("PASS"), message


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    riscv_tests = Path(sys.argv[1]).resolve()

    names = []
    for suite in SUITES:
        found = sorted((riscv_tests / "isa" / suite).glob("*.S"))
        if not found:
            sys.exit(f"no tests found for {suite} in {riscv_tests}")
        names += [f"{suite}/{path.stem}" for path in found]

    with tempfile.TemporaryDirectory() as temp:
        folder = Path(temp)
        sim = build_simulator(folder)
        with ThreadPoolExecutor(os.cpu_count()) as pool:
            results = list(pool.map(lambda n: run_test(sim, riscv_tests, n, folder), names))

    passed, broken, fixed = 0, [], []
    for name, (ok, message) in zip(names, results):
        known = name in KNOWN_FAILURES
        passed += ok
        if not ok and not known:
            broken.append(name)
        if ok and known:
            fixed.append(name)
        print(f"{name:24} {message}{' (known)' if known and not ok else ''}")

    print(f"\n{passed} / {len(names)} passed")
    if fixed:
        print("now passing, remove from KNOWN_FAILURES:", ", ".join(fixed))
    if broken:
        print("BROKEN:", ", ".join(broken))
        sys.exit(1)


if __name__ == "__main__":
    main()
