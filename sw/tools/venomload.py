# Copyright (c) 2026 Ömer Buğra Eminov
# SPDX-License-Identifier: GPL-3.0-only
# Source: https://github.com/omerbugraeminov/venomcpu

"""Venom32 command-line loader: sends a .bin program to Venom32 over UART, then acts as a terminal.
(For a window with build + upload + terminal, use Venom Studio: sw/VenomStudio.bat)

Setup (once):    pip install pyserial
Usage:           python venomload.py COM4 build/echo.bin
Terminal only:   python venomload.py COM4
Quit:            Ctrl+C

Note: close PuTTY first; two programs cannot use the same COM port at once.
"""
import sys, time, threading

try:
    import serial
except ImportError:
    sys.exit("pyserial is missing. Run this first:  pip install pyserial")

BAUD = 891892


def upload(port, data):
    print(f"Sending {len(data)} bytes...")
    port.reset_input_buffer()
    port.write(b"V" + len(data).to_bytes(4, "little"))
    for i in range(0, len(data), 256):
        port.write(data[i:i + 256])
    port.flush()

    deadline = time.time() + 5
    while time.time() < deadline:
        b = port.read(1)
        if b == b"K":
            got = int.from_bytes(port.read(4), "little")
            want = sum(data) & 0xFFFFFFFF
            if got == want:
                print("Upload done, program is running.\n")
                return True
            print(f"ERROR: checksum mismatch (got {got}, expected {want})")
            return False
        if b == b"E":
            print("ERROR: program too large (56 KB max)")
            return False
    print("ERROR: no answer from Venom. Press reset (S1) on the board and try again.")
    return False


def terminal(port):
    stop = False

    def reader():
        while not stop:
            d = port.read(port.in_waiting or 1)
            if d:
                sys.stdout.write(d.decode("latin-1"))
                sys.stdout.flush()

    threading.Thread(target=reader, daemon=True).start()
    try:
        if sys.platform == "win32":
            import msvcrt
            while True:
                c = msvcrt.getwch()
                port.write(c.encode("latin-1", "replace"))
        else:
            import tty, termios
            fd = sys.stdin.fileno()
            old = termios.tcgetattr(fd)
            try:
                tty.setraw(fd)
                while True:
                    c = sys.stdin.read(1)
                    if c == "\x03":
                        break
                    port.write(c.encode("latin-1", "replace"))
            finally:
                termios.tcsetattr(fd, termios.TCSADRAIN, old)
    except KeyboardInterrupt:
        pass
    stop = True
    print("\nBye.")


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    port = serial.Serial(sys.argv[1], BAUD, timeout=0.1)
    if len(sys.argv) > 2:
        data = open(sys.argv[2], "rb").read()
        if not upload(port, data):
            return
    else:
        print("Terminal mode (Ctrl+C to quit).")
    terminal(port)


if __name__ == "__main__":
    main()
